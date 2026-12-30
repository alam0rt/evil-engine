/* =============================================================================
 * check_map.c  --  can a map be played, and could a PlayStation play it?
 * =============================================================================
 * Where he can get to is found from the start: along floors, with jumps of at most 6 tiles
 * up and 11 across, and falls, where no wall is in the way. A platform that moves counts as a floor
 * anywhere on its way. Not all is known (switches, what throws him up), so an exit that is out of reach
 * is only worth a look, not wrong.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "disc_assets.h"
#include "editor.h"
#include "joiner.h"
#include "maps.h"
#include "play_mode.h"
#include "port_runtime.h"
#include "stage.h"

typedef unsigned char U8;

enum { PIT = 0x5B, WALL = 0x65, UP = 6, ACROSS = 11, EXIT = 42, EXIT_LAST = 44, NEAR = 480 };

static int stands(const Stage *s, int x, int y) {           /* on that tile */
    int k = stage_kind_at(s, x, y), a = stage_kind_at(s, x, y - 1);
    return (k == WALL || k == 0x7D || k == 0x53 || (k && k < 0x3C)) && (!a || a == 0x7D || a >= 0x66);
}
static int floor_under(const Stage *s, int x, int y) {      /* -1 = a pit, or nothing */
    for (; y < s->header.height; y++) {
        if (stage_kind_at(s, x, y) == PIT) return -1;
        if (stands(s, x, y)) return y;
    }
    return -1;
}
/* Room for him with his feet in that tile: he is three high. */
static int fits(const Stage *s, int x, int y) {
    int i;
    for (i = 0; i < 3; i++) if (y - i >= 0 && stage_kind_at(s, x, y - i) == WALL) return 0;
    return 1;
}
/* What carries him: everywhere in the box of that thing, and along its path, 1. */
static U8 *carried(const Stage *s) {
    static short way[300][2];
    U8 *ride = calloc((size_t)s->header.width * (size_t)s->header.height, 1);
    int i, k, n, x, y;
    for (i = 0; i < s->objectCount; i++) {
        const StageObject *o = &s->objects[i];
        const ObjectKind *kind = object_kind(o);
        if (!kind || !strstr(kind->name, "latform") || strstr(kind->name, "Harmful")) continue;
        for (n = path_seen(s, o, way, 300), k = -1; k < n; k++) {
            int dx = k < 0 ? 0 : way[k][0], dy = k < 0 ? 0 : way[k][1];
            int l = k < 0 ? o->l : o->x + dx - 32, r = k < 0 ? o->r : o->x + dx + 32, t = k < 0 ? o->t : o->y + dy - 16, b = k < 0 ? o->b : o->y + dy + 16;
            for (y = t < 0 ? 0 : t / 16; y <= b / 16 && y < s->header.height; y++)
                for (x = l < 0 ? 0 : l / 16; x <= r / 16 && x < s->header.width; x++) ride[y * s->header.width + x] = 1;
        }
    }
    return ride;
}
/* From each floor he gets to, all ways through the air: first up and aside, then down and aside, and never back again.
 * easy: only jumps that nobody has to try twice. */
static U8 *reach(const Stage *s, const U8 *ride, int x, int y, int easy) {
    enum { WIDE = 2 * ACROSS + 1 };
    int w = s->header.width, h = s->header.height, left = 0, i;
    U8 *been = calloc((size_t)w * (size_t)h, 1), *air = malloc((size_t)(WIDE * (h + 1) * 2));
    int *todo = malloc(sizeof(int) * (size_t)w * (size_t)h), *fly = malloc(sizeof(int) * (size_t)(WIDE * (h + 1) * 2));
    y = floor_under(s, x, y);
    if (y >= 0) { been[y * w + x] = 1; todo[left++] = y * w + x; }
    while (left) {
        int at = todo[--left], x0 = at % w, y0 = at / w - 1, n = 0;     /* y0: where his feet are */
        memset(air, 0, (size_t)(WIDE * (h + 1) * 2));
        fly[n++] = (y0 * WIDE + ACROSS) * 2;
        air[fly[0]] = 1;
        while (n) {
            static const signed char k_way[4][3] = { { 0, -1, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 1 } };
            int now = fly[--n], falls = now & 1, dx = now / 2 % WIDE - ACROSS, fy = now / 2 / WIDE;
            if ((stands(s, x0 + dx, fy + 1) || ride[(fy + 1) * w + x0 + dx]) && !been[(fy + 1) * w + x0 + dx]) { been[(fy + 1) * w + x0 + dx] = 1; todo[left++] = (fy + 1) * w + x0 + dx; }
            for (i = falls; i < 4; i++) {
                int to = dx + k_way[i][0], ty = fy + k_way[i][1], next, side = abs(to);
                if (side < abs(dx) || side > (easy ? 8 : ACROSS) || x0 + to < 0 || x0 + to >= w || ty < 1 || ty >= h - 1) continue;
                if (y0 - ty > (side > 8 ? 2 : side > 5 ? 4 : UP) - easy) continue;
                if (stage_kind_at(s, x0 + to, ty) == PIT || !fits(s, x0 + to, ty)) continue;
                next = (ty * WIDE + to + ACROSS) * 2 + (falls || k_way[i][2]);
                if (!air[next]) { air[next] = 1; fly[n++] = next; }
            }
        }
    }
    free(todo); free(fly); free(air);
    return been;
}

void map_load_of(const Stage *s, MapLoad *out) {
    int i, k;
    static short xs[STAGE_OBJECTS];
    memset(out, 0, sizeof(*out));
    /* The most that a stage of the disc has: Ynt Runn 2, Cave 4, Sno 4 and Soar Head 2. */
    out->thingsMost = 399; out->tilesMost = 14169; out->areaMost = 48000; out->nearMost = 141;
    out->things = s->objectCount;
    out->area = s->header.width * s->header.height;
    for (i = 0; i < s->layerCount; i++) for (k = 0; k < s->layers[i].r * s->layers[i].b; k++) out->tiles += s->cells[i][k] != 0;
    for (i = 0; i < s->objectCount; i++) {
        for (k = i; k > 0 && xs[k - 1] > s->objects[i].x; k--) xs[k] = xs[k - 1];
        xs[k] = s->objects[i].x;
    }
    for (i = k = 0; i < s->objectCount; i++) {
        while (xs[i] - xs[k] >= NEAR) k++;
        if (i - k + 1 > out->near) out->near = i - k + 1;
    }
}

static MapIssue *s_out;
static int s_count, s_most;
static void say(int how, int x, int y, const char *text) {
    int i;
    if (s_count == s_most) return;
    for (i = s_count++; i > 0 && s_out[i - 1].how < how; i--) s_out[i] = s_out[i - 1];
    s_out[i].how = how;
    s_out[i].x = x;
    s_out[i].y = y;
    snprintf(s_out[i].text, sizeof(s_out[i].text), "%s", text);
}

/* From above there are no floors: all tiles that he can swim to from there. Walls are three deep, so none is behind them. */
static U8 *swim(const Stage *s, int x, int y) {
    int w = s->header.width, h = s->header.height, left = 0, i;
    static const signed char k_to[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    U8 *been = calloc((size_t)w * (size_t)h, 1);
    int *todo = malloc(sizeof(int) * (size_t)w * (size_t)h);
    if (!stage_kind_at(s, x, y)) { been[y * w + x] = 1; todo[left++] = y * w + x; }
    while (left) {
        int at = todo[--left];
        for (i = 0; i < 4; i++) {
            int nx = at % w + k_to[i][0], ny = at / w + k_to[i][1], k;
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || been[ny * w + nx]) continue;
            k = stage_kind_at(s, nx, ny);
            if (k && k != 0xB5 && k != 0xB7 && k != 0xDD && k != 0xDF) continue;     /* half of a slope is water */
            been[ny * w + nx] = 1;
            if (!k) todo[left++] = ny * w + nx;
        }
    }
    free(todo);
    return been;
}
static void check_canal(const Stage *s, int x, int y) {
    int i, tx, ty, exits = 0, near = 0, dry = 0, right;
    U8 *been = swim(s, x, y);
    char text[100];
    if (stage_kind_at(s, x, y) || !canal_water(s, x / CANAL, y / CANAL)) say(MAP_WRONG, x, y, "THE START IS NOT IN THE WATER");
    else {
        for (right = 0; right < 8 && !stage_kind_at(s, x + right, y); right++) { }
        if (right < 8) say(MAP_ODD, x, y, "HE COMES IN SWIMMING TO THE RIGHT, AND THERE IS NO ROOM");
    }
    for (i = 0; i < s->zoneCount; i++) {
        const StageZone *z = &s->zones[i];
        if (z->kind) continue;
        exits++;
        for (ty = z->t / 16; ty < z->b / 16; ty++) for (tx = z->l / 16; tx < z->r / 16; tx++) {
            if (tx >= 0 && ty >= 0 && tx < s->header.width && ty < s->header.height) near |= been[ty * s->header.width + tx];
        }
    }
    if (!exits) say(MAP_WRONG, -1, -1, "THERE IS NO EXIT: THE CANALS TOOL HAS ONE");
    else if (!near) say(MAP_WRONG, s->header.startX, s->header.startY, "NO WATER LEADS FROM THE START TO THE EXIT");
    for (i = 0; i < s->objectCount; i++) {
        int ox = s->objects[i].x / 16, oy = s->objects[i].y / 16;
        if (ox < 0 || oy < 0 || ox >= s->header.width || oy >= s->header.height) { say(MAP_WRONG, -1, -1, "A THING IS OUTSIDE OF THE MAP"); continue; }
        if (!canal_thing(&s->objects[i])) { say(MAP_WRONG, ox, oy, "THIS THING ONLY WORKS WHERE HE IS ON FOOT"); continue; }
        if (!been[oy * s->header.width + ox] && s->objects[i].type < 201) { dry++; x = ox; y = oy; }
    }
    if (dry) { snprintf(text, sizeof(text), "%d OF THE THINGS CANNOT BE REACHED", dry); say(MAP_ODD, x, y, text); }
    free(been);
}

static void check_foot(const Stage *s, int x, int y) {
    int i, k, exits = 0, near = 0, easy = 0, lost = 0, away = 0, awayX = 0, awayY = 0;
    static short way[300][2];
    char text[100];
    U8 *been, *soft, *ride;
    if (stage_kind_at(s, x, y) == WALL || stage_kind_at(s, x, y - 1) == WALL) say(MAP_WRONG, x, y, "THE START IS INSIDE A WALL");
    if (floor_under(s, x, y) < 0) say(MAP_WRONG, x, y, "THERE IS NO FLOOR BELOW THE START");
    else if (floor_under(s, x, y) - y < 4) say(MAP_ODD, x, y, "THE START IS TOO LOW: HE DROPS IN, 6 TILES ABOVE THE FLOOR ARE BEST");
    ride = carried(s);
    been = reach(s, ride, x, y, 0);
    soft = reach(s, ride, x, y, 1);
    for (i = 0; i < s->objectCount; i++) {
        const StageObject *o = &s->objects[i];
        const ObjectKind *kind = object_kind(o);
        int ox = o->x / 16, oy = o->y / 16;
        if (ox < 0 || oy < 0 || ox >= s->header.width || oy >= s->header.height) { say(MAP_WRONG, -1, -1, "A THING IS OUTSIDE OF THE MAP"); continue; }
        if (!kind) { say(MAP_WRONG, ox, oy, "A THING OF AN UNKNOWN KIND"); continue; }
        if (kind->sprite && !stage_sprite(s, kind->sprite) && !evil_find_sprite(kind->sprite, 0)) {
            snprintf(text, sizeof(text), "NO DISC IN YOUR LIBRARY HAS THE PICTURES OF: %s", kind->name);
            say(MAP_WRONG, ox, oy, text);
        }
        if ((o->layer & 15) == 2 && o->type >= EXIT && o->type <= EXIT_LAST) {
            int dx, dy;
            exits += o->type == EXIT;
            for (dx = -3; dx <= 3; dx++) for (dy = 0; dy <= 9; dy++) {
                if (ox + dx >= 0 && ox + dx < s->header.width && oy + dy < s->header.height) {
                near |= been[(oy + dy) * s->header.width + ox + dx];
                easy |= soft[(oy + dy) * s->header.width + ox + dx];
            }
            }
        }
        if (path_kind(o) && o->group) {
            int n = path_seen(s, o, way, 300);
            for (k = 0; k < n; k++) if (o->x + way[k][0] < 0 || o->y + way[k][1] < 0 || o->x + way[k][0] >= s->header.width * 16 || o->y + way[k][1] >= s->header.height * 16) break;
            if (k < n) away++, awayX = ox, awayY = oy;
        }
        /* Who walks needs a floor. */
        if ((o->layer & 15) == 1 && strstr(kind->name, "monkey") && !strstr(kind->name, "Flying") && !strstr(kind->name, "Poke") && floor_under(s, ox, oy) < 0) lost++, x = ox, y = oy;
    }
    if (!exits) say(MAP_WRONG, -1, -1, "THERE IS NO EXIT: ADD A TELEPORTER");
    else if (!near) say(MAP_ODD, -1, -1, MAP_LOST " FROM THE START");
    else if (!easy) say(MAP_ODD, -1, -1, MAP_HARD);
    if (lost) { snprintf(text, sizeof(text), "%d OF THE MONKEYS HAVE NO FLOOR BELOW THEM", lost); say(MAP_ODD, x, y, text); }
    if (away) { snprintf(text, sizeof(text), "%d OF THE THINGS LEAVE THE MAP ON THEIR WAY", away); say(MAP_ODD, awayX, awayY, text); }
    free(been);
    free(soft);
    free(ride);
}

/* The longest few; the first says how many there are. */
static void check_cuts(const Stage *s) {
    MapCut cuts[4];
    int n = map_cuts(s, 0, cuts, 4), i, x, y;
    for (i = 0; i < n && i < 4; i++) {
        char text[100], all[24] = "";
        if (!i && n > 4) snprintf(all, sizeof(all), " (AND %d MORE)", n - 1);
        snprintf(text, sizeof(text), MAP_CUT " %s: %d TILES IN LAYER %d%s", map_cut_side(cuts[i].side), cuts[i].tiles, cuts[i].layer, all);
        map_cut_place(s, &cuts[i], &x, &y);
        say(MAP_ODD, x, y, text);
    }
}

int map_check(const Stage *s, MapIssue *out, int most) {
    int x = s->header.startX, y = s->header.startY;
    char text[100];
    MapLoad load;
    s_out = out;
    s_count = 0;
    s_most = most;
    if (x < 0 || y < 0 || x >= s->header.width || y >= s->header.height) { say(MAP_WRONG, -1, -1, "THE START IS OUTSIDE OF THE MAP"); return s_count; }
    if (play_mode_of(s) && play_mode_of(s)->check) play_mode_of(s)->check(s, say);
    else if (canal_map(s)) check_canal(s, x, y);
    else check_foot(s, x, y);
    check_cuts(s);
    map_load_of(s, &load);
    if (load.things > load.thingsMost) { snprintf(text, sizeof(text), "PC ONLY: %d THINGS, THE ORIGINAL HAS %d AT MOST", load.things, load.thingsMost); say(MAP_PC_ONLY, -1, -1, text); }
    if (load.near > load.nearMost) { snprintf(text, sizeof(text), "PC ONLY: %d THINGS NEAR EACH OTHER, THE ORIGINAL HAS %d AT MOST", load.near, load.nearMost); say(MAP_PC_ONLY, -1, -1, text); }
    if (load.tiles > load.tilesMost) { snprintf(text, sizeof(text), "PC ONLY: %d TILES, THE ORIGINAL HAS %d AT MOST", load.tiles, load.tilesMost); say(MAP_PC_ONLY, -1, -1, text); }
    if (load.area > load.areaMost) { snprintf(text, sizeof(text), "PC ONLY: LARGER THAN ANY STAGE OF THE ORIGINAL"); say(MAP_PC_ONLY, -1, -1, text); }
    return s_count;
}

/* Two maps of every stage that can be a base: saved, read again, the same, and legal? */
void map_test(const char *folder) {
    const char *only = getenv("PORT_TEST_ONLY");       /* these levels, */
    const char *part = getenv("PORT_TEST_PART");       /* and of them this part */
    StageLevel levels[32];
    clock_t spent = 0;
    int i, k, c, n = stage_levels(levels, 32), made = 0, bad = 0, sliced = 0, most;
    for (i = 0; i < n; i++) for (k = 1; map_base_can(levels[i].id) && (!only || strstr(only, levels[i].id)) && k <= levels[i].stages; k++) {
        if (part && k != atoi(part)) continue;
        Stage *base = stage_open(i, k);
        Joiner *j = base ? joiner_new(base) : NULL;
        most = map_play_of(levels[i].id) == MAP_WATER ? 12 : 3;       /* the third: as it is, in the look of another level */
        for (c = 0; c < most; c++) {
            MapRecipe r = { "", 0, 180, 0, 0, 0, 0, 0, 0, 0 };
            char path[1200], why[200] = "";
            MapIssue issues[20];
            Stage *map, *again;
            int count, q, wrong = 0, differ = 0, look = c == 2 && most == 3;
            strcpy(r.base, levels[i].id);
            r.part = k; r.closed = c; r.height = c ? 60 : 40; r.width = c ? 80 : 180; r.seed = i * 100 + k; r.rough = k % 4; r.enemies = 2; r.treats = 2;
            if (most > 3) { r.closed = c & 1; r.rough = c % 4; r.width = 60 + c * 37; r.height = 16 + c * c % 7 * 13; r.enemies = c / 3; r.seed = c * 991 + 1; }
            if (getenv("PORT_TEST_PLAY")) {     /* maps of a mode */
                const PlayMode *m = play_mode_named(getenv("PORT_TEST_PLAY"));
                if (!m || (m->base && strcmp(m->base, levels[i].id))) break;
                strcpy(r.play, m->word);
                r.width = m->width; r.height = m->height + c * 8; r.closed = 0;
            }
            if (getenv("PORT_TEST_SEED")) { r.seed += atoi(getenv("PORT_TEST_SEED")); r.rough = r.seed % 4; }
            if (look) {
                for (q = 1; map_play_of(levels[(i + k + q) % n].id) != MAP_FOOT || !map_base_can(levels[(i + k + q) % n].id); q++) { }
                map = map_from_stage(r.base, k, levels[(i + k + q) % n].id, 1);
            } else {
                clock_t from = clock();
                map = map_generate(&r, j);
                spent += clock() - from;
            }
            if (!map) { port_log("maps: %s %d has no floor to build with", r.base, k); if (look) bad++; continue; }
            made++;
            snprintf(map->map.title, sizeof(map->map.title), "%s %d %s", r.base, k, look ? "LOOK" : c ? "FLOORS" : "OPEN");
            snprintf(path, sizeof(path), "%s/%s-%d-%s%s%.0d.smm", folder, r.base, k, look ? "look" : c & 1 ? "closed" : "open", c > 1 ? "-" : "", c > 1 ? c : 0);
            if (!map_save(map, path)) { port_log("maps: %s cannot be written", path); bad++; }
            again = map_load(path, why, sizeof(why));
            if (!again) differ = 1;
            else {
                for (q = 0; q < map->layerCount; q++) differ |= memcmp(map->cells[q], again->cells[q], (size_t)(map->layers[q].r * map->layers[q].b * 2)) != 0;
                for (q = 0; q < map->header.width * map->header.height; q++) {
                    int x = q % map->header.width, y = q / map->header.width, kind = stage_kind_at(again, x, y);
                    differ |= stage_kind_at(map, x, y) != kind || (look && base && stage_kind_at(base, x, y) != kind);
                }
                differ |= memcmp(&map->header, &again->header, sizeof(map->header)) != 0 || memcmp(map->layers, again->layers, sizeof(map->layers[0]) * (size_t)map->layerCount) != 0;
                differ |= map->objectCount != again->objectCount || memcmp(map->objects, again->objects, sizeof(map->objects[0]) * (size_t)map->objectCount) != 0;
                differ |= map->map.pathCount != again->map.pathCount || memcmp(map->map.paths, again->map.paths, sizeof(map->map.paths[0]) * (size_t)map->map.pathCount) != 0;
                differ |= strcmp(map->map.key, again->map.key) || strcmp(map->map.title, again->map.title);
            }
            if (again && most == 3 && !getenv("PORT_TEST_CUTS")) {       /* another tileset and back again, with the map and without what it was like */
                const char *there = levels[(i + k + c) % n].id, *own = map->map.look[0] ? map->map.look : map->map.base;
                int ownPart = map->map.look[0] ? map->map.lookPart : map->map.part, step;
                Stage *other = map_base_can(there) && map_play_of(there) == MAP_FOOT ? map_switched(map, there, 1, NULL) : NULL;
                for (step = 0; other && step < 2; step++) {
                    Stage *back = map_switched(other, own, ownPart, step ? NULL : map);
                    int odd = !back || back->layerCount != map->layerCount;
                    for (q = 0; !odd && !step && q < map->layerCount; q++) odd |= memcmp(map->cells[q], back->cells[q], (size_t)(map->layers[q].r * map->layers[q].b * 2)) != 0;
                    for (q = 0; !odd && q < map->header.width * map->header.height; q++) odd |= stage_kind_at(map, q % map->header.width, q / map->header.width) != stage_kind_at(back, q % map->header.width, q / map->header.width);
                    odd = odd || memcmp(&map->header, &back->header, sizeof(map->header)) || memcmp(map->layers, back->layers, sizeof(map->layers[0]) * (size_t)map->layerCount)
                        || map->objectCount != back->objectCount || memcmp(map->objects, back->objects, sizeof(map->objects[0]) * (size_t)map->objectCount) || map->zoneCount != back->zoneCount;
                    odd = odd || (!step && (map->map.platformCount != back->map.platformCount || memcmp(map->map.platforms, back->map.platforms, sizeof(map->map.platforms[0]) * (size_t)map->map.platformCount)));
                    while (!odd && step && back->map.platformCount) platform_remove(back, j, 0);     /* those are fitted: does it end well? */
                    if (odd) { port_log("maps: %s: not the same after the tileset of %s and back, %d", path + strlen(folder) + 1, there, step); differ = 1; }
                    stage_close(back);
                }
                stage_close(other);
            }
            count = again && !look ? map_check(again, issues, 20) : 0;
            for (q = 0; q < count; q++) wrong |= issues[q].how && !strstr(issues[q].text, MAP_CUT);
            for (q = 0; q < count; q++) if (issues[q].how && (wrong || getenv("PORT_TEST_CUTS"))) port_log("maps: %s: %s", path + strlen(folder) + 1, issues[q].text);
            if (again && !look) {
                MapCut some[1];
                int cuts = map_cuts(again, 0, some, 1);
                sliced += cuts;
                if (getenv("PORT_TEST_CUTS")) {     /* =pictures: and each map as one */
                    port_log("maps: %s: %d cuts", path + strlen(folder) + 1, cuts);
                    if (!strcmp(getenv("PORT_TEST_CUTS"), "pictures")) { char to[1300]; snprintf(to, sizeof(to), "%s.ppm", path); map_picture(again, to); }
                }
            }
            if (differ || why[0]) port_log("maps: %s: read again it differs. %s", path + strlen(folder) + 1, why);
            bad += differ || why[0] || wrong;
            stage_close(again);
            stage_close(map);
        }
        joiner_free(j);
        stage_close(base);
    }
    port_log("maps: %d made, %d bad, %d cuts, %.1f s to think of them", made, bad, sliced, (double)spent / CLOCKS_PER_SEC);
}

/* For tools/make_par.py: what each stage of the disc is to walk on, and what is where, as text. */
void map_ground(const char *path) {
    StageLevel levels[32];
    int i, k, q, n = stage_levels(levels, 32);
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (i = 0; i < n; i++) for (k = 1; k <= levels[i].stages; k++) {
        Stage *s = stage_open(i, k);
        if (!s) continue;
        fprintf(f, "stage %d %d %s %d %d %d %d %d\n", levels[i].number, k, levels[i].id, s->header.width, s->header.height, s->header.startX, s->header.startY, s->header.flags);
        for (q = 0; q < s->zoneCount; q++) if (!s->zones[q].kind) fprintf(f, "zone %d %d %d %d\n", s->zones[q].l, s->zones[q].t, s->zones[q].r, s->zones[q].b);
        for (q = 0; q < s->objectCount; q++) fprintf(f, "thing %d %d %d %d %d\n", s->objects[q].type, s->objects[q].layer & 15, s->objects[q].x, s->objects[q].y, s->objects[q].group);
        for (q = 0; q < s->header.width * s->header.height; q++) {
            if (q % s->header.width == 0) fputs("row ", f);
            fprintf(f, "%02x%s", stage_kind_at(s, q % s->header.width, q / s->header.width) & 255, (q + 1) % s->header.width ? "" : "\n");
        }
        stage_close(s);
    }
    fclose(f);
}
