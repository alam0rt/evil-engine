/* =============================================================================
 * check_map.c  --  can a map be played, and could a PlayStation play it?
 * =============================================================================
 * Where he can get to on foot is what reach.h finds, with jumps, falls and bounces that the game itself has done (lab.h).
 * Not all is known (switches, special weapons), so an exit that is out of reach is only worth a look, not wrong.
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
#include "reach.h"
#include "stage.h"

typedef unsigned char U8;

enum { PIT = 0x5B, WALL = 0x65, EXIT = 42, EXIT_LAST = 44, NEAR = 480, EASY = 85 };     /* EASY: with so much of each jump, in percent, nobody has to try twice */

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
    const Lab *lab = lab_of(s);
    ReachAll all;
    Reach *soft = NULL;
    int treats = 0, by[REACH_LEVELS] = { 0 }, how, missX = -1, missY = -1;
    if (stage_kind_at(s, x, y) == WALL || stage_kind_at(s, x, y - 1) == WALL) say(MAP_WRONG, x, y, "THE START IS INSIDE A WALL");
    if (floor_under(s, x, y) < 0) say(MAP_WRONG, x, y, "THERE IS NO FLOOR BELOW THE START");
    else if (floor_under(s, x, y) - y < 4) say(MAP_ODD, x, y, "THE START IS TOO LOW: HE DROPS IN, 6 TILES ABOVE THE FLOOR ARE BEST");
    if (reach_all(&all, s, lab, x * 16 + 8, y * 16 + 15, 100)) soft = reach_from(s, lab, x * 16 + 8, y * 16 + 15, EASY, 0);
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
            exits += o->type == EXIT;
            if (lab && o->type == EXIT) {
                how = reach_exit(&all, s, lab, i);
                if (how && (!near || how < near)) near = how;
                easy |= reach_leaves(soft, s, lab, i);
            }
        }
        if (lab && (how = reach_thing(&all, s, lab, i)) >= 0) {
            treats++;
            by[how]++;
            if (!how) { missX = ox; missY = oy; }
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
    else if (!lab) say(MAP_PC_ONLY, -1, -1, "NOT KNOWN IF THE EXIT CAN BE REACHED: HIS JUMPS COULD NOT BE MEASURED");
    else if (!near) say(MAP_ODD, -1, -1, MAP_LOST " FROM THE START");
    else {
        if (!easy) say(MAP_ODD, -1, -1, MAP_HARD);
        snprintf(text, sizeof(text), MAP_WITH "%s", reach_word(near));
        say(MAP_FINE, -1, -1, text);
    }
    if (lost) { snprintf(text, sizeof(text), "%d OF THE MONKEYS HAVE NO FLOOR BELOW THEM", lost); say(MAP_ODD, x, y, text); }
    if (away) { snprintf(text, sizeof(text), "%d OF THE THINGS LEAVE THE MAP ON THEIR WAY", away); say(MAP_ODD, awayX, awayY, text); }
    if (treats) {
        if (by[0]) { snprintf(text, sizeof(text), "%d OF THE %d PICKUPS CANNOT BE REACHED", by[0], treats); say(MAP_ODD, missX, missY, text); }
        snprintf(text, sizeof(text), "PICKUPS: %d WALKING, %d MORE JUMPING, %d RUNNING, %d BOUNCING", by[1], by[2], by[3], by[4]);
        say(MAP_FINE, -1, -1, text);
    }
    reach_all_free(&all);
    reach_free(soft);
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
            MapRecipe r = { "", 0, 180, 0, 0, 0, 0, 0, 0, 0, "", 0 };
            char path[1200], why[200] = "";
            MapIssue issues[20];
            Stage *map, *again;
            int count, q, wrong = 0, differ = 0, look = c == 2 && most == 3;
            strcpy(r.base, levels[i].id);
            r.part = k; r.closed = c; r.height = c ? 60 : 40; r.width = c ? 80 : 180; r.seed = i * 100 + k; r.rough = k % 4; r.enemies = 2; r.treats = 2; r.sparse = (k + i) % 4;
            if (most > 3) { r.closed = c & 1; r.rough = c % 4; r.width = 60 + c * 37; r.height = 16 + c * c % 7 * 13; r.enemies = c / 3; r.seed = c * 991 + 1; }
            if (getenv("PORT_TEST_PLAY")) {     /* maps of a mode */
                const PlayMode *m = play_mode_named(getenv("PORT_TEST_PLAY"));
                if (!m || (m->base && strcmp(m->base, levels[i].id))) break;
                strcpy(r.play, m->word);
                r.width = m->width; r.height = m->height + c * 8; r.closed = 0;
            }
            if (getenv("PORT_TEST_SEED")) { r.seed += atoi(getenv("PORT_TEST_SEED")); r.rough = r.seed % 4; r.sparse = r.seed / 4 % 4; }
            r.secrets = 2;
            r.movers = r.tricks = getenv("PORT_TEST_MOVERS") ? atoi(getenv("PORT_TEST_MOVERS")) & 3 : 2;
            if (getenv("PORT_TEST_SPARSE")) r.sparse = atoi(getenv("PORT_TEST_SPARSE"));
            if (most == 3 && !c) {              /* each part another way, in the size that suits it */
                static const short k_size[FLOWS][2] = { { 180, 40 }, { 80, 160 }, { 80, 140 }, { 240, 80 } };
                r.flow = getenv("PORT_TEST_FLOW") ? atoi(getenv("PORT_TEST_FLOW")) & 3 : (k + i + (getenv("PORT_TEST_SEED") ? atoi(getenv("PORT_TEST_SEED")) : 0)) % FLOWS;
                if (!r.play[0]) { r.width = k_size[r.flow][0]; r.height = k_size[r.flow][1]; }
            }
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
            for (q = 0; q < count; q++) wrong |= issues[q].how > 0 && !strstr(issues[q].text, MAP_CUT);
            for (q = 0; q < count; q++) if (issues[q].how > 0 && (wrong || getenv("PORT_TEST_CUTS"))) port_log("maps: %s: %s", path + strlen(folder) + 1, issues[q].text);
            if (again && !look) {
                MapCut some[1];
                int cuts = map_cuts(again, 0, some, 1);
                sliced += cuts;
                if (getenv("PORT_TEST_CUTS")) {     /* =pictures: and each map as one */
                    int carried = 0, flags = 0;
                    for (q = 0; q < again->objectCount; q++) { carried += (again->objects[q].layer & 15) == 3 && path_of(again, &again->objects[q]); flags += (again->objects[q].layer & 15) == 2 && again->objects[q].type == 10; }
                    for (q = 0; q < count; q++) if (issues[q].how == MAP_FINE) port_log("maps: %s: %d platforms that go, %d flags, %s", path + strlen(folder) + 1, carried, flags, issues[q].text);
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

/* For tools/check_reach.py, in the folder that PORT_TEST_REACH names: where he can be (a PGM, one pixel for REACH_CELL) ... */
static void picture_of(const Reach *r, const Stage *s, const Lab *lab, const char *id, int number, int part) {
    char name[1200];
    FILE *f;
    int i;
    snprintf(name, sizeof(name), "%s/%s-%d.pgm", getenv("PORT_TEST_REACH"), id, part);
    if (!(f = fopen(name, "wb"))) return;
    fprintf(f, "P5\n# level %d\n%d %d\n255\n", number, r->w, r->h);
    for (i = 0; i < r->w * r->h; i++) {
        int kind = stage_kind_at(s, i % r->w * REACH_CELL / 16, i / r->w * REACH_CELL / 16);
        fputc(r->at[i] ? 255 : kind > 0 && lab->deadly[kind] ? 128 : 0, f);     /* where it is deadly he can be too, for a moment */
    }
    fclose(f);
}
/* ... and maps with one gap, which is as wide as he can jump, or a tile more; up: so much higher is the other side. */
static Stage *gap_map(const char *id, int gap, int up) {
    enum { ROW = 24, EDGE = 60 };
    Stage *s = map_new(id, 1, 120, 40);
    int x;
    if (!s) return NULL;
    s->header.startX = 6;
    s->header.startY = ROW - 6;
    for (x = 2; x < EDGE; x++) stage_set_kind(s, x, ROW, WALL);
    for (x = EDGE + gap; x < 118; x++) stage_set_kind(s, x, ROW - up, WALL);
    for (x = 0; x < 120; x++) stage_set_kind(s, x, 38, PIT);
    return s;
}
static void gap_save(Stage *s, const char *id, const char *what, int up, int gap, int more) {
    char name[1200];
    snprintf(name, sizeof(name), "%s/%s %s %d %d %d.smm", getenv("PORT_TEST_REACH"), id, what, up, gap, more);
    if (!map_save(s, name)) port_log("reach: %s cannot be written", name);
}
static void gap_maps(const char *id, const Lab *lab) {
    int up, more, i;
    for (up = -3; up <= 3; up += 3) for (more = 0; more < 2; more++) {
        int gap = reach_gap(lab, up, 100);
        Stage *s = gap > 0 ? gap_map(id, gap + more, up) : NULL;
        if (s) gap_save(s, id, "gap", up, gap, more);
        stage_close(s);
    }
    /* Too wide to jump, with something to bounce off, as "Make" does it. */
    for (i = 0; i < lab->thingCount; i++) {
        const LabThing *t = &lab->thing[i];
        StageObject o;
        Stage *s;
        int wide;
        memset(&o, 0, sizeof(o));
        o.layer = (unsigned char)t->layer; o.type = (unsigned short)t->type;
        if (t->layer != 1 || t->how != LAB_BOUNCES_HIM || !object_kind(&o)) continue;
        o.group = object_kind(&o)->group;
        if (path_kind(&o) != PATH_FLIES || !(s = gap_map(id, 0, 0))) continue;
        wide = map_bounce_gap(s, lab, t, 60, 24, 85, 1);
        if (wide) {
            for (up = 60; up < 60 + wide; up++) stage_set_kind(s, up, 24, 0);
            gap_save(s, id, "bounce", 0, wide, 0);
        }
        stage_close(s);
    }
}
/* Every stage of the disc can be finished, so there should be a way in all of them. */
void map_reach_test(void) {
    const char *only = getenv("PORT_TEST_ONLY");
    StageLevel levels[32];
    int i, k, q, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) for (k = 1; map_base_can(levels[i].id) && map_play_of(levels[i].id) == MAP_FOOT && (!only || strstr(only, levels[i].id)) && k <= levels[i].stages; k++) {
        Stage *s = map_base(levels[i].id, k);
        const Lab *lab;
        ReachAll all;
        clock_t from;
        int best = 0, there = 0, treats = 0, by[REACH_LEVELS] = { 0 }, how;
        char missed[400] = "";
        if (s->header.flags & 4) { port_log("reach: %s %d: he flies here", levels[i].id, k); stage_close(s); continue; }
        s->map.on = 1;                      /* as a map of its own; only its things are asked about */
        strcpy(s->map.base, levels[i].id);
        s->map.part = k;
        lab = lab_of(s);
        from = clock();
        if (!lab) { port_log("reach: %s %d: not measured", levels[i].id, k); stage_close(s); continue; }
        reach_all(&all, s, lab, s->header.startX * 16 + 8, s->header.startY * 16 + 15, 100);
        for (q = 0; q < s->objectCount; q++) {
            const StageObject *o = &s->objects[q];
            if ((o->layer & 15) == 2 && o->type == EXIT) {
                there++;
                how = reach_exit(&all, s, lab, q);
                if (how && (!best || how < best)) best = how;
            }
            how = reach_thing(&all, s, lab, q);
            if (how < 0) continue;
            treats++;
            by[how]++;
            if (!how && strlen(missed) < 300) sprintf(missed + strlen(missed), " %d@%d,%d", o->type, o->x / 16, o->y / 16);
        }
        port_log("reach: %s %d: %s; %d tiles up, %d across; pickups %d walking %d jumping %d running %d bouncing %d not of %d; %.0f ms;%s", levels[i].id, k,
                 best ? reach_word(best) : there ? "LOST" : "no exit", reach_rise(lab, 100), reach_gap(lab, 0, 100), by[1], by[2], by[3], by[4], by[0], treats, (double)(clock() - from) * 1000 / CLOCKS_PER_SEC, missed);
        if (!best) for (q = 0; q < s->objectCount; q++) {
            const StageObject *o = &s->objects[q];
            const LabThing *t = lab_thing(lab, o->layer, o->type);
            if (o->layer > 0 && (o->type == 21 || o->type == 22 || o->type == 11 || o->type == EXIT || (o->layer & 15) != 2)) port_log("reach:   thing %d/%d at %d,%d is %d", o->layer, o->type, o->x / 16, o->y / 16, t ? t->how : -1);
        }
        if (all.by[REACH_BOUNCES]) picture_of(all.by[REACH_BOUNCES], s, lab, levels[i].id, i, k);
        if (k == 1) gap_maps(levels[i].id, lab);
        reach_all_free(&all);
        stage_close(s);
    }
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
