/* maps.c  --  maps of one's own. See maps.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "crc32.h"
#include "disc_assets.h"
#include "editor.h"
#include "evil.h"
#include "game_ptr.h"
#include "host_options.h"
#include "maps.h"
#include "play_mode.h"
#include "own_stage.h"
#include "port_files.h"
#include "port_runtime.h"
#include "stage.h"
#include "title.h"

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;

enum { WHOLE = 0x10000, SCREEN_W = 320, SCREEN_H = 240, FORMAT = 1, FORMAT_PLAY = 2 };       /* 2: it has a mode. All others stay as versions before can read them */
/* LevelData::Flags: what he can do stays that of the base, but not how a stage begins or ends. */
enum { FLAGS_KEPT = 0x08 | 0x20 | 0x80 | 0x800 | 0x4000 | 0x8000, FROM_ABOVE = 4 };

int map_base_can(const char *id) {
    static const char k_can[][5] = { "PHRO", "SCIE", "TMPL", "BOIL", "SNOW", "FOOD", "BRG1", "GLID", "CAVE", "WEED", "EGGS", "CLOU", "CRYS", "CSTL", "MOSS", "EVIL", "FINN" };
    unsigned i;
    for (i = 0; i < sizeof(k_can) / sizeof(k_can[0]); i++) if (!strcmp(k_can[i], id)) return 1;
    return 0;
}
int map_play_of(const char *base) { return !strcmp(base, "FINN") ? MAP_WATER : MAP_FOOT; }
static Stage *open_any(const char *id, int part) {
    StageLevel levels[32];
    int i, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, id)) return stage_open(i, part);
    return NULL;
}
static Stage *open_base(const char *id, int part) { return map_base_can(id) ? open_any(id, part) : NULL; }
Stage *map_base(const char *id, int part) { return open_base(id, part); }
static int slot(void) {
    StageLevel levels[32];
    int i, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) if (levels[i].number == MAP_LEVEL) return i;
    return 0;
}
static int with_map(const StageLayer *l) { return l->scrollX == WHOLE && l->scrollY == WHOLE && !l->fromRight && !l->fromBottom; }
static size_t cells_of(const StageLayer *l) { return (size_t)l->r * (size_t)l->b; }

/* All that is drawn is as on the disc: also what stands before everything, and what moves. */
static int all_layers(const Stage *s) { return s->map.copy && !s->map.look[0]; }

/* The base becomes an empty map of that size. */
static void empty(Stage *s, int width, int height) {
    int i, n = 0, still = s->header.bigTiles + s->header.smallTiles;
    strcpy(s->id, "MAPS");
    strcpy(s->name, "Map");
    s->level = slot();
    s->stage = 1;
    s->header.width = (short)width;
    s->header.height = (short)height;
    s->header.startX = 4;
    s->header.startY = (short)(height / 2);
    s->header.flags = (U16)((s->header.flags & FLAGS_KEPT) | (canal_map(s) ? FROM_ABOVE : 0));
    if (!all_layers(s)) s->header.movingTiles = 0;
    s->header.paths = s->header.bonusTarget = s->header.secrets = 0;
    s->objectCount = s->zoneCount = s->needCount = 0;
    free(s->kinds);
    s->kinds = NULL;
    s->kindsX = s->kindsY = s->kindsW = s->kindsH = 0;
    for (i = 0; all_layers(s) && i < s->layerCount; i++) {
        StageLayer *l = &s->layers[i];
        s->map.layerOf[i] = (signed char)i;
        s->map.ground[i] = with_map(l) && !l->repeatX && !l->repeatY && !l->stretchX && l->kind != 3 && !l->skip && l->z < 1300;
        if (!s->map.ground[i]) continue;
        l->l = l->t = 0;
        l->r = l->w = (short)width;
        l->b = l->h = (short)height;
        free(s->cells[i]);
        s->cells[i] = calloc(cells_of(l) + 1, 2);
    }
    for (i = 0; !all_layers(s) && i < s->layerCount; i++) {
        StageLayer *l = &s->layers[i];
        int ground = with_map(l) && !l->repeatX && !l->repeatY && !l->stretchX;
        size_t k;
        /* Weather and clouds that fill the picture stay. What else stands before everything belongs to the ground that is gone. */
        int weather = l->kind == 1 && !ground && l->z >= 1250 && (l->repeatX || l->repeatY || !l->scrollX || l->w <= 21);
        if (l->kind == 3 || l->skip || (ground && l->z >= 1300) || (!ground && !weather && (l->z >= 1000 || l->scrollX >= WHOLE))) { free(s->cells[i]); continue; }
        if (ground) {
            l->l = l->t = 0;
            l->r = l->w = (short)width;
            l->b = l->h = (short)height;
            free(s->cells[i]);
            s->cells[i] = calloc(cells_of(l) + 1, 2);
        }
        for (k = 0; k < cells_of(l); k++) if ((s->cells[i][k] & 0xFFF) > still) s->cells[i][k] = 0;     /* moving ones */
        s->map.layerOf[n] = (signed char)i;
        s->map.ground[n] = (U8)ground;
        s->layers[n] = *l;
        s->cells[n++] = s->cells[i];
    }
    if (!all_layers(s)) s->layerCount = n;
}

void map_parallax(Stage *s) {
    Stage *base = all_layers(s) ? NULL : s->map.look[0] ? open_base(s->map.look, s->map.lookPart) : open_base(s->map.base, s->map.part);
    int i;
    for (i = 0; base && i < s->layerCount; i++) {
        StageLayer *l = &s->layers[i];
        const StageLayer *was = &base->layers[s->map.layerOf[i]];
        double wide = s->header.width * 16 - SCREEN_W, high = s->header.height * 16 - SCREEN_H, x, y;
        if (s->map.ground[i]) continue;
        x = wide > 0 ? (l->w * 16 - SCREEN_W) / wide * WHOLE : WHOLE;
        y = high > 0 ? (l->h * 16 - SCREEN_H) / high * WHOLE : WHOLE;
        l->scrollX = l->repeatY || was->scrollX < x ? was->scrollX : x > 0 ? (int)x : 0;
        l->scrollY = l->repeatX || l->stretchX || was->scrollY < y ? was->scrollY : y > 0 ? (int)y : 0;
    }
    stage_close(base);
}

static void new_key(char *key) {
    static unsigned salt;
    struct { time_t now; clock_t ran; unsigned salt; const void *where; } seed;
    memset(&seed, 0, sizeof(seed));
    seed.now = time(0); seed.ran = clock(); seed.salt = ++salt; seed.where = &seed;
    snprintf(key, 17, "%08x%08x", crc32_more(0, (const U8 *)&seed, sizeof(seed)), crc32_more(0x534D4D31, (const U8 *)&seed, sizeof(seed)));
}

/* What is drawn is that of another stage from now on. */
static int put_look(Stage *s, const char *look, int part) {
    Stage *from = map_play_of(look) == MAP_FOOT && map_play_of(s->map.base) == MAP_FOOT ? open_base(look, part) : NULL;
    unsigned char *file, stop[4] = { 0 };
    int i;
    if (!from) return 0;
    file = s->tileFile; s->tileFile = from->tileFile; from->tileFile = file;
    memcpy(s->header.back, from->header.back, sizeof(s->header.back));
    memcpy(s->header.second, from->header.second, sizeof(s->header.second));
    s->header.bigTiles = from->header.bigTiles;
    s->header.smallTiles = from->header.smallTiles;
    for (i = 0; i < STAGE_LAYERS; i++) {
        U16 *cells = s->cells[i];
        s->cells[i] = from->cells[i];
        from->cells[i] = cells;
    }
    i = s->layerCount; s->layerCount = from->layerCount; from->layerCount = i;
    /* Where the camera stops is said by the layers, and what appears depends on the camera: that stays the stage's. */
    for (i = 0; i < from->layerCount; i++) {
        stop[0] |= s->layers[i].limitTop; stop[1] |= s->layers[i].limitBottom;
        stop[2] |= s->layers[i].limitLeft; stop[3] |= s->layers[i].limitRight;
    }
    memcpy(s->layers, from->layers, sizeof(s->layers));
    for (i = 0; i < s->layerCount; i++) {
        s->layers[i].limitTop = stop[0]; s->layers[i].limitBottom = stop[1];
        s->layers[i].limitLeft = stop[2]; s->layers[i].limitRight = stop[3];
    }
    stage_close(from);
    snprintf(s->map.look, sizeof(s->map.look), "%s", look);
    s->map.lookPart = part;
    return 1;
}
static Stage *make_new(const char *id, int part, const char *look, int lookPart, int width, int height, int copy, int any) {
    Stage *s;
    if (width < MAP_NARROW || height < MAP_LOW || width > MAP_WIDE || height > MAP_HIGH || width * height > MAP_CELLS) return NULL;
    s = any ? open_any(id, part) : open_base(id, part);
    if (!s) return NULL;
    memset(&s->map, 0, sizeof(s->map));
    s->map.on = 1;
    s->map.part = part;
    s->map.copy = copy && width == s->header.width && height == s->header.height;
    snprintf(s->map.base, sizeof(s->map.base), "%s", id);
    if (look && look[0] && !put_look(s, look, lookPart)) { stage_close(s); return NULL; }
    strcpy(s->map.title, "NEW MAP");
    map_air_new(&s->map.air);
    new_key(s->map.key);
    empty(s, width, height);
    map_parallax(s);
    return s;
}
Stage *map_new_look(const char *id, int part, const char *look, int lookPart, int width, int height) { return make_new(id, part, look, lookPart, width, height, 0, 0); }
Stage *map_new(const char *id, int part, int width, int height) { return make_new(id, part, NULL, 0, width, height, 0, 0); }
Stage *map_new_far(const char *id, int part, int width, int height) { return make_new(id, part, NULL, 0, width, height, 0, 1); }
Stage *map_new_copy(const char *id, int part, const char *look, int lookPart, int width, int height) { return make_new(id, part, look, lookPart, width, height, 1, 0); }
Stage *map_blank(const Stage *map) {
    Stage *s = make_new(map->map.base, map->map.part, map->map.look, map->map.lookPart, map->header.width, map->header.height, map->map.copy, 0);
    if (s) s->map = map->map;
    return s;
}

/* With another size it is no copy any more: what belongs to the places of the stage goes. */
static void no_copy(Stage *s) {
    Stage *plain;
    int i, k, layers;
    if (!all_layers(s)) { s->map.copy = 0; return; }
    plain = map_new(s->map.base, s->map.part, s->header.width, s->header.height);
    if (!plain) return;
    for (i = 0; i < plain->layerCount; i++) {
        size_t c;
        k = plain->map.layerOf[i];
        if (!plain->map.ground[i]) continue;
        for (c = 0; c < cells_of(&plain->layers[i]); c++) if ((s->cells[k][c] & 0xFFF) <= s->header.bigTiles + s->header.smallTiles) plain->cells[i][c] = s->cells[k][c];
    }
    for (i = 0; i < STAGE_LAYERS; i++) {
        U16 *cells = s->cells[i];
        s->cells[i] = plain->cells[i];
        plain->cells[i] = cells;
    }
    layers = s->layerCount; s->layerCount = plain->layerCount; plain->layerCount = layers;
    memcpy(s->layers, plain->layers, sizeof(s->layers));
    memcpy(s->map.layerOf, plain->map.layerOf, sizeof(s->map.layerOf));
    memcpy(s->map.ground, plain->map.ground, sizeof(s->map.ground));
    s->header.movingTiles = 0;
    s->map.copy = 0;
    stage_close(plain);
}

int map_size(Stage *s, int width, int height, int dx, int dy) {
    int i, x, y, k;
    Stage *old;
    if (width < MAP_NARROW || height < MAP_LOW || width > MAP_WIDE || height > MAP_HIGH || width * height > MAP_CELLS) return 0;
    if (canal_map(s)) { dx -= dx % CANAL; dy -= dy % CANAL; }
    if (width != s->header.width || height != s->header.height || dx || dy) no_copy(s);
    old = stage_copy(s);
    s->header.width = (short)width;
    s->header.height = (short)height;
    for (i = 0; i < s->layerCount; i++) if (s->map.ground[i]) {
        StageLayer *l = &s->layers[i];
        const StageLayer *o = &old->layers[i];
        free(s->cells[i]);
        l->l = l->t = 0;
        l->r = l->w = (short)width;
        l->b = l->h = (short)height;
        s->cells[i] = calloc(cells_of(l) + 1, 2);
        for (y = 0; y < o->b; y++) for (x = 0; x < o->r; x++) {
            int nx = x + dx, ny = y + dy;
            if (nx >= 0 && ny >= 0 && nx < width && ny < height) s->cells[i][ny * width + nx] = old->cells[i][y * o->r + x];
        }
    }
    free(s->kinds);
    s->kinds = NULL;
    for (y = 0; y < old->header.height; y++) for (x = 0; x < old->header.width; x++) {
        if ((k = stage_kind_at(old, x, y))) stage_set_kind(s, x + dx, y + dy, k);
    }
    for (i = k = 0; i < old->objectCount; i++) {
        StageObject o = old->objects[i];
        o.x = (short)(o.x + dx * 16); o.l = (short)(o.l + dx * 16); o.r = (short)(o.r + dx * 16);
        o.y = (short)(o.y + dy * 16); o.t = (short)(o.t + dy * 16); o.b = (short)(o.b + dy * 16);
        if (o.x < 0 || o.y < 0 || o.x >= width * 16 || o.y >= height * 16) continue;
        s->from[k] = old->from[i];
        s->objects[k++] = o;
    }
    s->objectCount = k;
    for (i = 0; i < s->zoneCount; i++) {
        StageZone *z = &s->zones[i];
        z->l = (short)(z->l + dx * 16); z->r = (short)(z->r + dx * 16);
        z->t = (short)(z->t + dy * 16); z->b = (short)(z->b + dy * 16);
    }
    for (i = 0; i < s->map.platformCount; i++) {
        s->map.platforms[i].x = (short)(s->map.platforms[i].x + dx);
        s->map.platforms[i].y = (short)(s->map.platforms[i].y + dy);
    }
    x = s->header.startX + dx;
    y = s->header.startY + dy;
    s->header.startX = (short)(x < 0 ? 0 : x >= width ? width - 1 : x);
    s->header.startY = (short)(y < 0 ? 0 : y >= height ? height - 1 : y);
    if (canal_map(s)) {
        memset(s->map.canal, 0, sizeof(s->map.canal));
        for (y = 0; y < old->header.height / CANAL; y++) for (x = 0; x < old->header.width / CANAL; x++) {
            if (canal_water(old, x, y)) canal_set(s, x + dx / CANAL, y + dy / CANAL, 1);
        }
        canal_lay_all(s);
    }
    stage_free_copy(old);
    map_parallax(s);
    return 1;
}

/* ---- the air ---------------------------------------------------------------- */

static const char *const k_air[AIR_NUMBERS] = { "own", "fog", "high", "red", "green", "blue", "size", "speed", "wind", "up", "gusts", "gust", "every", "sway", "swirl",
                                                "stir", "grains", "count", "large", "sky", "thick", "skysize", "skyspeed", "skyred", "skygreen", "skyblue", "birds", "flock" };
static const short k_airLimits[AIR_NUMBERS][3] = AIR_LIMITS;
void map_air_limit(EvilAir *a) {
    short *v = &a->own;
    int i;
    for (i = 0; i < AIR_NUMBERS; i++) v[i] = v[i] < k_airLimits[i][0] ? k_airLimits[i][0] : v[i] > k_airLimits[i][1] ? k_airLimits[i][1] : v[i];
}
void map_air_new(EvilAir *a) {
    int i;
    for (i = 0; i < AIR_NUMBERS; i++) (&a->own)[i] = k_airLimits[i][2];
}
static void air_line(FILE *f, const EvilAir *a) {
    const short *v = &a->own;
    int i;
    fprintf(f, "map air own %d", a->own);
    for (i = 1; i < AIR_NUMBERS && !a->own; i++) fprintf(f, " %s %d", k_air[i], v[i]);
    fputc('\n', f);
}
void map_air_read(const char *at, EvilAir *a) {
    char name[16];
    int value, n, i;
    map_air_new(a);
    for (; sscanf(at, " %15s %d%n", name, &value, &n) == 2; at += n) {
        if (value < -3000 || value > 3000) value = 0;
        for (i = 0; i < AIR_NUMBERS; i++) if (!strcmp(name, k_air[i])) (&a->own)[i] = (short)value;
    }
    map_air_limit(a);
}

/* ---- the file --------------------------------------------------------------- */

void map_top(void *file, const Stage *s) {
    FILE *f = file;
    int i;
    fprintf(f, "map format %d\nmap key %s\nmap title %s\n", s->map.play[0] ? FORMAT_PLAY : FORMAT, s->map.key, s->map.title);
    if (s->map.play[0]) fprintf(f, "map play %s\n", s->map.play);
    if (s->map.author[0]) fprintf(f, "map author %s\n", s->map.author);
    fprintf(f, "map base %s %d\nmap size %d %d\nmap back %d %d %d\n", s->map.base, s->map.part, s->header.width, s->header.height,
            s->header.back[0], s->header.back[1], s->header.back[2]);
    if (s->map.look[0]) fprintf(f, "map look %s %d\n", s->map.look, s->map.lookPart);
    if (s->map.copy) fprintf(f, "map copy 1\n");
    air_line(f, &s->map.air);
    /* Which layer of the base each is, how far away, and how fast it goes with the camera (65536 = as it does). */
    for (i = 0; i < s->layerCount; i++) {
        const StageLayer *l = &s->layers[i];
        fprintf(f, "map layer %d from %d : %d %d %d %d %d\n", i, s->map.layerOf[i], l->z, l->scrollX, l->scrollY, l->speedX, l->speedY);
    }
    /* Only for the editor, the tiles are below: where its floor begins, how wide it was asked for and is, which of many. */
    for (i = 0; i < s->map.platformCount; i++) {
        const struct MapPlatform *p = &s->map.platforms[i];
        fprintf(f, "map platform %d %d %d %d %d\n", p->x, p->y, p->width, p->got, p->look);
    }
    /* Seen from above: which cells of 4 x 4 tiles are water, a row in each line, the first in the lowest bit. */
    for (i = 0; canal_map(s) && i < s->header.height / CANAL; i++) {
        int x, some = 0, bits = 0, wide = s->header.width / CANAL;
        for (x = 0; x < wide; x++) some |= canal_water(s, x, i);
        if (!some) continue;
        fprintf(f, "map canal %d ", i);
        for (x = 0; x < wide; x++) {
            bits |= canal_water(s, x, i) << x % 4;
            if (x % 4 == 3 || x == wide - 1) { fprintf(f, "%x", bits); bits = 0; }
        }
        fputc('\n', f);
    }
    /* Shape, width, height, half pixels in a step; then what was drawn. A thing's group is 1001 for the first. */
    for (i = 0; i < s->map.pathCount; i++) {
        const MapPath *p = &s->map.paths[i];
        int k;
        fprintf(f, "map path %d %d %d %d", p->shape, p->w, p->h, p->speed);
        for (k = 0; k < p->nodes; k++) fprintf(f, " %d,%d", p->node[k][0], p->node[k][1]);
        fputc('\n', f);
    }
}
int map_save(const Stage *map, const char *path) {
    Stage *blank = map_blank(map), *all = blank ? stage_copy(map) : NULL;
    int i, ok;
    if (!blank) return 0;
    path_tidy(all);
    for (i = 0; i < all->objectCount; i++) all->from[i] = -1;
    for (i = 0; i < all->zoneCount; i++) all->zoneFrom[i] = -1;
    ok = stage_save(all, blank, path);
    stage_free_copy(all);
    stage_close(blank);
    return ok;
}

/* Letters that the game can show, and nothing that a terminal or a file name could be fooled with. */
static void clean(char *to, const char *from, size_t size) {
    size_t n = 0;
    while (*from == ' ') from++;
    for (; *from && *from != '\n' && *from != '\r' && n + 1 < size; from++) {
        if ((*from >= 'a' && *from <= 'z') || (*from >= 'A' && *from <= 'Z') || (*from >= '0' && *from <= '9') || strchr(" -_.,!?'()&+", *from)) to[n++] = *from;
    }
    while (n && to[n - 1] == ' ') n--;
    to[n] = 0;
}
int map_zone_ok(const Stage *s, StageZone *z) {
    U32 k = z->kind;
    if (z->r <= z->l || z->b <= z->t) return 0;
    if (canal_map(s) && k == 0) { z->arg = 99; return 1; }                          /* the way out of it */
    if (k == 42 || k == 43 || k == 44 || k == 46 || (k >= 50 && k < 60)) return 1;     /* a slide, where bombers drop, dark, red, "a secret area!" */
    if ((k >= 61 && k <= 65) || (k >= 2 && k <= 7) || (k >= 21 && k <= 40)) return z->arg >= 0 && z->arg < 256;
    return (k == 81 || k == 82 || k == 101 || k == 102 || k == 121 || k == 122) && z->arg >= 0 && z->arg < 256;
}
int map_thing_ok(const Stage *s, StageObject *o) {
    const ObjectKind *k = object_kind(o);
    if (!k || o->x < 0 || o->y < 0 || o->x >= s->header.width * 16 || o->y >= s->header.height * 16) return 0;
    if (o->layer != k->layer || o->group < 0 || o->group > 4095) return 0;
    if (o->layer == 3 && o->type >= PLAY_THING) { if (!play_kind_mine(s, o->layer, o->type)) return 0; }
    else if (canal_map(s) && !canal_thing(o)) return 0;
    if (o->layer == 1 && o->type >= 141 && o->type <= 145) return 0;                /* a boss ends his own level */
    if (path_kind(o) && o->group > path_most(s) && (o->group < PATH_OWN || o->group >= PATH_OWN + s->map.pathCount)) o->group = 0;
    if (o->layer == 2 && o->type >= 27 && o->type <= 31 && !o->group) return 0;     /* it is the shape itself */
    return o->l < o->r && o->t < o->b && o->r - o->l <= 8000 && o->b - o->t <= 8000;
}

/* An exit's group is where it leads: out of the map, whatever a file says. */
void map_exits(Stage *s) {
    int i;
    for (i = 0; i < s->objectCount; i++) if ((s->objects[i].layer & 15) == 2 && s->objects[i].type >= 42 && s->objects[i].type <= 44) s->objects[i].group = 99;
}

Stage *map_load(const char *path, char *why, size_t size) {
    static char line[8192];
    char base[8] = "", look[8] = "", play[PLAY_WORD] = "", key[32] = "", title[41] = "", author[41] = "";
    int format = 0, part = 0, lookPart = 0, copy = 0, w = 0, h = 0, back[3] = { -1, -1, -1 }, a, b, v[5], i, n, bad = 0, gone = 0;
    long bytes = 0;
    Stage *s;
    FILE *f = fopen(path, "r");
    why[0] = 0;
    if (!f) { snprintf(why, size, "cannot be opened"); return NULL; }
    /* What it is made of; the rest is for stage_load. */
    while (fgets(line, sizeof(line), f)) {
        bytes += (long)strlen(line);
        if (bytes > MAP_BYTES) { fclose(f); snprintf(why, size, "is larger than %d MB", MAP_BYTES >> 20); return NULL; }
        if (strncmp(line, "map ", 4)) continue;
        sscanf(line, "map format %d", &format);
        sscanf(line, "map key %16[0-9a-f]", key);
        if (!strncmp(line, "map title ", 10)) clean(title, line + 10, sizeof(title));
        if (!strncmp(line, "map author ", 11)) clean(author, line + 11, sizeof(author));
        sscanf(line, "map base %4s %d", base, &part);
        sscanf(line, "map look %4s %d", look, &lookPart);
        sscanf(line, "map play %11[a-z0-9-]", play);
        sscanf(line, "map copy %d", &copy);
        sscanf(line, "map size %d %d", &w, &h);
        sscanf(line, "map back %d %d %d", &back[0], &back[1], &back[2]);
    }
    if (format < 1) { fclose(f); snprintf(why, size, "is not a map"); return NULL; }
    if (format > FORMAT_PLAY) { fclose(f); snprintf(why, size, "was made with a newer version of this program"); return NULL; }
    if (play[0] && !play_mode_named(play)) { fclose(f); snprintf(why, size, "is played in a way that this version does not have: %s", play); return NULL; }
    if (format == FORMAT_PLAY && !play[0]) { fclose(f); snprintf(why, size, "does not say how it is played"); return NULL; }
    if (play[0] && play_mode_named(play)->base && strcmp(play_mode_named(play)->base, base)) { fclose(f); snprintf(why, size, "cannot be played as %s with these tiles", play); return NULL; }
    if (!map_base_can(base)) { fclose(f); snprintf(why, size, "is made of a level that cannot be used"); return NULL; }
    if (w < MAP_NARROW || h < MAP_LOW || w > MAP_WIDE || h > MAP_HIGH || w * h > MAP_CELLS) { fclose(f); snprintf(why, size, "has a size that is not possible"); return NULL; }
    s = make_new(base, part, look, lookPart, w, h, copy == 1, 0);
    if (!s) { fclose(f); snprintf(why, size, "needs a stage that is not on your disc: %s %d %s", base, part, look); return NULL; }
    if (strlen(key) == 16) strcpy(s->map.key, key);
    strcpy(s->map.play, play);
    strcpy(s->map.title, title[0] ? title : "MAP");
    strcpy(s->map.author, author);
    for (i = 0; i < 3; i++) if (back[i] >= 0 && back[i] < 256) s->header.back[i] = (U8)back[i];
    rewind(f);
    while (fgets(line, sizeof(line), f)) {
        StageLayer *l;
        if (!strncmp(line, "map air ", 8)) { map_air_read(line + 8, &s->map.air); continue; }
        if (!strncmp(line, "map path ", 9)) {
            MapPath p = { 0 };
            const char *at = line + 9;
            if (s->map.pathCount == STAGE_PATHS || sscanf(at, "%d %d %d %d%n", &v[0], &v[1], &v[2], &v[3], &n) != 4) { bad++; continue; }
            for (i = 0; i < 4; i++) if (abs(v[i]) > 4000) v[i] = 0;
            p.shape = (short)v[0]; p.w = (short)v[1]; p.h = (short)v[2]; p.speed = (short)v[3];
            for (at += n; p.nodes < PATH_NODES && sscanf(at, " %d,%d%n", &v[0], &v[1], &n) == 2; at += n, p.nodes++) {
                if (abs(v[0]) > 4000 || abs(v[1]) > 4000) v[0] = v[1] = 0;
                p.node[p.nodes][0] = (short)v[0];
                p.node[p.nodes][1] = (short)v[1];
            }
            path_limit(&p);
            s->map.paths[s->map.pathCount++] = p;
            continue;
        }
        if (!strncmp(line, "map canal ", 10)) { bad += !canal_line(s, line); continue; }
        if (sscanf(line, "map platform %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4]) == 5) {
            if (s->map.platformCount == STAGE_PLATFORMS || v[0] < -300 || v[0] > w || v[1] < -30 || v[1] > h || v[2] < 1 || v[2] > 200 || v[3] < 1 || v[3] > 300) { bad++; continue; }
            s->map.platforms[s->map.platformCount++] = (struct MapPlatform){ (short)v[0], (short)v[1], (short)v[2], (short)v[3], v[4] };
            continue;
        }
        if (sscanf(line, "map layer %d from %d : %d %d %d %d %d", &a, &b, &v[0], &v[1], &v[2], &v[3], &v[4]) != 7) continue;
        if (a < 0 || a >= s->layerCount || s->map.layerOf[a] != b) { bad++; continue; }
        l = &s->layers[a];
        if (v[0] < 0 || v[0] > 3000 || abs(v[3]) > 512 || abs(v[4]) > 512) { bad++; continue; }
        l->z = (short)v[0];
        l->speedX = (short)v[3];
        l->speedY = (short)v[4];
        if (s->map.ground[a]) continue;
        /* No faster than map_parallax found: beyond that its end would be seen. */
        if (v[1] >= 0 && v[1] <= l->scrollX) l->scrollX = v[1];
        if (v[2] >= 0 && v[2] <= l->scrollY) l->scrollY = v[2];
    }
    fclose(f);
    bad += stage_load(s, path);
    for (i = n = 0; i < s->objectCount; i++) {
        if (n >= MAP_THINGS || !map_thing_ok(s, &s->objects[i])) { gone++; continue; }
        s->objects[n] = s->objects[i];
        s->from[n++] = -1;
    }
    s->objectCount = n;
    map_exits(s);
    for (i = n = 0; i < s->zoneCount; i++) {
        if (!map_zone_ok(s, &s->zones[i])) { gone++; continue; }
        s->zones[n] = s->zones[i];
        s->zoneFrom[n++] = -1;
    }
    s->zoneCount = n;
    if (bad || gone) {
        snprintf(why, size, "%d lines were not understood or name tiles that this disc lacks, %d things were left out", bad, gone);
        port_log("map: %s: %s", path, why);
    }
    return s;
}

/* ---- for the game ------------------------------------------------------------ */

static Stage *s_used;
static unsigned s_usedSum;
static StageView s_view;
static OwnData s_data;

/* Of a file from the disc. */
static U8 *file_copy(const U8 *from) {
    U32 n, i, e[3], end = 0;
    U8 *to;
    memcpy(&n, from, 4);
    for (i = 0; i < n && i < 64; i++) {
        memcpy(e, from + 4 + i * 12, 12);
        if (e[1] + e[2] > end) end = e[1] + e[2];
    }
    to = port_lend(end + 2048);
    memcpy(to, from, end);
    return to;
}
Stage *stage_whole(const Stage *map) {
    Stage *s = stage_copy(map);
    int i;
    s->tileFile = file_copy(map->tileFile);
    s->mapFile = file_copy(map->mapFile);
    s->levelFile = file_copy(map->levelFile);
    for (i = 0; i < s->objectCount; i++) s->from[i] = (short)i;
    for (i = 0; i < s->zoneCount; i++) s->zoneFrom[i] = (short)i;
    return s;
}

static unsigned content_sum(const Stage *s) {
    unsigned c = crc32_more(0, (const U8 *)&s->header, sizeof(s->header));
    int i;
    for (i = 0; i < s->layerCount; i++) c = crc32_more(c, (const U8 *)s->cells[i], cells_of(&s->layers[i]) * 2);
    for (i = 0; i < s->header.width * s->header.height; i++) {
        U8 k = (U8)stage_kind_at(s, i % s->header.width, i / s->header.width);
        c = crc32_more(c, &k, 1);
    }
    c = crc32_more(c, (const U8 *)s->objects, sizeof(s->objects[0]) * (size_t)s->objectCount);
    c = crc32_more(c, (const U8 *)s->map.paths, sizeof(s->map.paths[0]) * (size_t)s->map.pathCount);
    c = crc32_more(c, (const U8 *)s->zones, sizeof(s->zones[0]) * (size_t)s->zoneCount);
    if (s->map.play[0]) c = crc32_more(c, (const U8 *)s->map.play, (U32)strlen(s->map.play));
    return c ? c : 1;
}
static const OwnData *map_data(void) { return s_used ? &s_data : NULL; }
static Stage *map_open(void) { return s_used ? stage_whole(s_used) : NULL; }
static OwnStage s_own = { MAP_LEVEL, 2, "MAPS", "Own map", 2, 1, map_data, map_open, NULL };
__attribute__((constructor)) static void known(void) { own_stage_add(&s_own); }

static char s_usedPath[1200], s_name[41];
static int s_lookLevel;                     /* whose backdrops it has: what the air of a level goes by */
const char *map_used_path(void) { return s_usedPath; }
void map_use(const Stage *map, const char *path) {
    Stage *n = stage_whole(map);
    StageLevel levels[32];
    int i, count = stage_levels(levels, 32);
    stage_close(s_used);
    stage_view_free(&s_view);
    s_used = n;
    if (path != s_usedPath) snprintf(s_usedPath, sizeof(s_usedPath), "%s", path);
    n->level = slot();
    map_exits(n);
    for (i = 0; i < count; i++) if (!strcmp(levels[i].id, map->map.base)) {
        s_own.host = s_own.songLevel = (U8)levels[i].number;
        s_own.songStage = (U8)map->map.part;
    }
    s_lookLevel = s_own.host;
    for (i = 0; i < count; i++) if (!strcmp(levels[i].id, map->map.look)) s_lookLevel = levels[i].number;
    stage_view_make(n, &s_view);
    for (i = 0; map->map.title[i]; i++) s_name[i] = map->map.title[i] >= 'a' && map->map.title[i] <= 'z' ? (char)(map->map.title[i] - 32) : map->map.title[i];
    s_name[i] = 0;
    g_titleMapName = s_name;
    s_usedSum = content_sum(n);
    #define FROM(file, number) (void *)stage_asset(n->file, number, 0)
    s_data = (OwnData){ s_view.header, s_view.tilemaps, s_view.layers, s_view.kinds, s_view.objects, s_view.zones,
                        FROM(tileFile, 300), FROM(tileFile, 301), FROM(tileFile, 302), FROM(tileFile, 400), FROM(tileFile, 401), FROM(mapFile, 600), s_view.paths, s_view.walls };
    #undef FROM
}
int map_air(int level, int stage, EvilAirMap *out) {
    (void)stage;
    if (level != MAP_LEVEL || !s_used) return 0;
    out->air = &s_used->map.air;
    out->part = s_used->map.look[0] ? s_used->map.lookPart : s_used->map.part;
    out->level = s_lookLevel;
    out->from = s_used->map.layerOf;
    out->layers = s_used->layerCount;
    return 1;
}
const Stage *map_used(void) { return s_used; }
unsigned map_used_sum(void) { return s_usedSum; }

const char *map_folder(void) {
    static char dir[1100];
    const char *env = getenv("PORT_MAPS");
    if (env && *env) { snprintf(dir, sizeof(dir), "%s/", env); return dir; }
    if (host_options_scripted() || evil_checking()) return NULL;
    snprintf(dir, sizeof(dir), "%smaps/", host_options_dir());
    return dir;
}

/* ---- the player's own ---------------------------------------------------------- */

int map_peek(const char *path, MapEntry *e) {
    static char line[8192];
    int format = 0, i;
    FILE *f = fopen(path, "r");
    memset(e, 0, sizeof(*e));
    if (!f) return 0;
    snprintf(e->path, sizeof(e->path), "%s", path);
    for (i = 0; i < 40 && fgets(line, sizeof(line), f); i++) {
        if (!strncmp(line, "map title ", 10)) clean(e->title, line + 10, sizeof(e->title));
        if (!strncmp(line, "map author ", 11)) clean(e->author, line + 11, sizeof(e->author));
        sscanf(line, "map format %d", &format);
        sscanf(line, "map key %16[0-9a-f]", e->key);
        sscanf(line, "map base %4s %d", e->base, &e->part);
        sscanf(line, "map play %11[a-z0-9-]", e->play);
        sscanf(line, "map size %d %d", &e->width, &e->height);
    }
    fclose(f);
    if (!e->title[0]) strcpy(e->title, "MAP");
    return format > 0;
}
static int is_map(const char *name) {
    size_t n = strlen(name);
    return n > 4 && name[0] != '.' && !strcmp(name + n - 4, ".smm");
}
static int by_title(const void *a, const void *b) { return strcmp(((const MapEntry *)a)->title, ((const MapEntry *)b)->title); }
int map_list(MapEntry *out, int most) {
    const char *dir = map_folder(), *name;
    Folder *d = dir ? folder_open(dir) : NULL;
    char path[1200];
    int n = 0;
    while (d && n < most && (name = folder_next(d))) {
        if (!is_map(name) || (size_t)snprintf(path, sizeof(path), "%s%s", dir, name) >= sizeof(path)) continue;
        n += map_peek(path, &out[n]);
    }
    folder_close(d);
    qsort(out, (size_t)n, sizeof(*out), by_title);
    return n;
}

/* A name that no other map has: its title in small letters, and a number if it needs one. */
static int free_name(const Stage *map, char *path, size_t size) {
    const char *dir = map_folder(), *t;
    char name[48];
    int n = 0, i;
    if (!dir) return 0;
    for (t = map->map.title; *t; t++) {
        char c = *t >= 'A' && *t <= 'Z' ? (char)(*t + 32) : *t;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) name[n++] = c;
        else if (n && name[n - 1] != '-') name[n++] = '-';
    }
    while (n && name[n - 1] == '-') n--;
    name[n] = 0;
    if (!n) strcpy(name, "map");
    for (i = 1; i < 1000; i++) {
        if ((size_t)(i == 1 ? snprintf(path, size, "%s%s.smm", dir, name) : snprintf(path, size, "%s%s-%d.smm", dir, name, i)) >= size) return 0;
        if (file_look(path, 0) == FILE_NONE) return 1;
    }
    return 0;
}
int map_save_own(const Stage *map, char *path, size_t size) {
    char at[1200];
    if (path[0]) return map_save(map, path);
    if (!free_name(map, at, sizeof(at)) || strlen(at) >= size || !map_save(map, at)) return 0;
    strcpy(path, at);
    return 1;
}

int map_import(const char *from, char *path, size_t size, char *why, size_t whySize) {
    const char *dir = map_folder();
    Stage *map;
    int ok;
    if (!dir) { snprintf(why, whySize, "there is no folder for maps"); return 0; }
    if (!strncmp(from, dir, strlen(dir))) {             /* it is there already */
        snprintf(path, size, "%s", from);
        why[0] = 0;
        return 1;
    }
    map = map_load(from, why, whySize);
    if (!map) return 0;
    path[0] = 0;
    ok = map_save_own(map, path, size);
    if (!ok) snprintf(why, whySize, "could not be written to %s", dir);
    stage_close(map);
    return ok;
}
