/* =============================================================================
 * check_look.c  --  is something cut off?
 * =============================================================================
 * A piece that was cut out of its level, or put where its other half is missing, ends in a straight line along the
 * edges of tiles. So this looks for such lines, more than 20 pixels long: on one side solid and light enough to be
 * seen, on the other nothing, in this layer or another that moves with it. An end that the disc itself has, of the
 * same tile on the same side, is meant to be, also where another thing of quite another colour touches it there. So is what lies at the end of the map or outside of what the camera shows.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "maps.h"
#include "port_runtime.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;

enum { TILES = 4096, LONG = 21, SOME = 5, JOINT = 8, LIGHT = 28, OTHER = 12, ONE = 0x10000 };
enum { ABOVE, BELOW, LEFT, RIGHT };
static const signed char k_to[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
static const char *const k_side[4] = { "TOP", "BOTTOM", "LEFT", "RIGHT" };

typedef struct Look { const Stage *s; const U8 *px, *palettes, *flags, *list; } Look;

static int open_look(Look *k, const Stage *s) {
    k->s = s;
    if (!s->tileFile) return 0;
    k->px = stage_asset(s->tileFile, 300, NULL);
    k->palettes = stage_asset(s->tileFile, 301, NULL);
    k->flags = stage_asset(s->tileFile, 302, NULL);
    k->list = stage_asset(s->tileFile, 400, NULL);
    return k->px && k->palettes && k->flags && k->list;
}
/* The colour there, 0 = one sees through it. */
static int pixel(const Look *k, int tile, int x, int y) {
    int big = k->s->header.bigTiles, i;
    unsigned at;
    U16 c;
    if (tile < 1 || tile > big + k->s->header.smallTiles) return 0;
    if (tile <= big) i = k->px[(tile - 1) * 256 + y * 16 + x];
    else i = k->px[big * 256 + (tile - 1 - big) * 128 + y * 8 + x / 2] >> (x & 1) * 4 & 15;
    memcpy(&at, k->list + 4 + k->palettes[tile - 1] * 12 + 8, 4);
    memcpy(&c, k->list + at + i * 2, 2);
    return c;
}
static void edge(int side, int i, int inside, int *x, int *y) {
    int far = (side == BELOW || side == RIGHT) == inside ? 15 : 0;
    *x = side < LEFT ? i : far;
    *y = side < LEFT ? far : i;
}
static int cell(const Stage *s, int layer, int x, int y) {
    const StageLayer *l = &s->layers[layer];
    x -= l->l; y -= l->t;
    if (l->repeatX && l->r > 0) x = (x % l->r + l->r) % l->r;
    return x < 0 || y < 0 || x >= l->r || y >= l->b ? 0 : s->cells[layer][y * l->r + x];
}
static int together(const StageLayer *a, const StageLayer *b) {
    return a->scrollX == b->scrollX && a->scrollY == b->scrollY && a->speedX == b->speedX && a->speedY == b->speedY
        && a->fromRight == b->fromRight && a->fromBottom == b->fromBottom;
}
static int looked_at(const StageLayer *l) {
    return !l->skip && l->kind != 3 && l->kind != 1 && l->r > 0 && l->b > 0 && !l->stretchX && !(l->repeatX && l->repeatY & 255 && l->repeatY != 257);
}
static int unlike(int a, int b) { return abs((a & 31) - (b & 31)) + abs((a >> 5 & 31) - (b >> 5 & 31)) + abs((a >> 10 & 31) - (b >> 10 & 31)) > OTHER; }
/* How many of the 16 pixels of that side end there and are seen to. learn: also those where something else begins. */
static int ends(const Look *k, int layer, int x, int y, int side, int learn) {
    const Stage *s = k->s;
    const StageLayer *l = &s->layers[layer];
    int own = cell(s, layer, x, y), n = 0, i, j;
    const U8 *tint = l->colours[own >> 12];
    if (!(own & 0xFFF) || (k->flags[(own & 0xFFF) - 1] & 2)) return 0;
    for (i = 0; i < 16; i++) {
        int px, py, c, there = 0;
        edge(side, i, 1, &px, &py);
        c = pixel(k, own & 0xFFF, px, py);
        /* A tint of 64 is as it is; 31 * 8 is the lightest. */
        if (!c || ((c & 31) * tint[0] * 3 + (c >> 5 & 31) * tint[1] * 6 + (c >> 10 & 31) * tint[2]) * 8 / 640 < LIGHT) continue;
        for (j = 0; !there && j < s->layerCount; j++) {
            const StageLayer *o = &s->layers[j];
            int in, ix, iy, deep;
            if (j != layer && (!together(l, o) || o->skip || o->kind == 3 || o->kind == 1)) continue;
            /* The other side of the line, or a little further: between two stones is a joint. And what is before it, right on the line. */
            edge(side, i, 0, &ix, &iy);
            in = cell(s, j, x + k_to[side][0], y + k_to[side][1]) & 0xFFF;
            for (deep = 0; in && !there && deep < JOINT; deep++) {
                int p = pixel(k, in, ix + k_to[side][0] * deep, iy + k_to[side][1] * deep);
                there = p && !(learn && unlike(p, c));
                if (p) break;
            }
            if (!there && j != layer && o->z > l->z) { in = cell(s, j, x, y) & 0xFFF; there = in && pixel(k, in, px, py); }
        }
        n += !there;
    }
    return n;
}

/* ---- what the disc means to be: which sides of a tile are seen to end somewhere there. By what is on it, as a map has other numbers. */
enum { KNOWN = 1 << 17 };
typedef struct Known { unsigned sum; U8 sides[4]; } Known;      /* how many pixels of each */
static unsigned sum_of(const Look *k, int tile) {
    unsigned v = 2166136261u;
    int i;
    for (i = 0; i < 256; i++) {
        int c = pixel(k, tile, i & 15, i >> 4);
        if ((c & 31) + (c >> 5 & 31) + (c >> 10 & 31) < 14) c = 0;      /* a map may have left out the shadow beside it */
        v = (v ^ (unsigned)c) * 16777619u;
    }
    return v ? v : 1;
}
static Known *known(Known *all, unsigned sum) {
    unsigned at = sum % KNOWN, n = 0;
    while (all[at].sum && all[at].sum != sum && ++n < KNOWN) at = (at + 1) % KNOWN;
    return &all[at];
}
static void learn(Known *all, int level, int part) {
    Stage *disc = stage_open(level, part);
    static U8 has[TILES][4];
    Look k;
    int i, x, y, side;
    if (!disc) return;
    memset(has, 0, sizeof(has));
    if (open_look(&k, disc)) {
        for (i = 0; i < disc->layerCount; i++) for (y = 0; y < disc->layers[i].b; y++) for (x = 0; x < disc->layers[i].r; x++) {
            int tile = disc->cells[i][y * disc->layers[i].r + x] & 0xFFF;
            for (side = 0; tile && side < 4; side++) if (has[tile][side] < 16) {
                int now = ends(&k, i, disc->layers[i].l + x, disc->layers[i].t + y, side, 1);
                if (now > has[tile][side]) has[tile][side] = (U8)now;
            }
        }
        for (i = 1; i < TILES; i++) if (has[i][0] | has[i][1] | has[i][2] | has[i][3]) {
            unsigned sum = sum_of(&k, i);
            Known *n = known(all, sum);
            if (!n->sum) n->sum = sum;
            for (side = 0; n->sum == sum && side < 4; side++) if (has[i][side] > n->sides[side]) n->sides[side] = has[i][side];
        }
    }
    stage_close(disc);
}
/* Of the stage that a map is made of; a map that is not on the disc has pieces of any. */
static Known *meant(const Stage *s, int own) {
    static Known *all, *one;
    static int level = -1, part;
    int i, k;
    if (own) {
        StageLevel levels[32];
        int n = stage_levels(levels, 32);
        if (all) return all;
        all = calloc(KNOWN, sizeof(Known));
        for (i = 0; all && i < n; i++) for (k = 1; levels[i].number < 26 && k <= levels[i].stages; k++) learn(all, i, k);
        return all;
    }
    if (s->level < 0) return NULL;
    if (one && level == s->level && part == s->stage) return one;
    if (!one) one = calloc(KNOWN, sizeof(Known));
    if (!one) return NULL;
    memset(one, 0, KNOWN * sizeof(Known));
    learn(one, level = s->level, part = s->stage);
    return one;
}

/* The top of what one stands on is flat, whatever was behind it. */
static int is_floor(const Stage *s, int x, int y) { return stage_kind_at(s, x, y) && !stage_kind_at(s, x, y - 1); }

/* Is that line ever in the picture? In tiles of the layer. */
static int seen(const Stage *s, const StageLayer *l, int x, int y, int side) {
    int px = (x + (side == RIGHT)) * 16, py = (y + (side == BELOW)) * 16;
    long long w = s->header.width * 16 - 320, h = s->header.height * 16 - 240;
    int right = 320 + (int)((w > 0 ? w : 0) * l->scrollX / ONE), low = 240 + (int)((h > 0 ? h : 0) * l->scrollY / ONE);
    if (l->fromRight || l->fromBottom || l->speedX || l->speedY) return 1;
    if (side < LEFT) return py > 0 && py < low && px < right && px + 16 > 0;
    return px > 0 && px < right && py < low && py + 16 > 0;
}

static int cuts(const Stage *s, Known *fine, MapCut *out, int most) {
    Look k;
    int i, side, a, b, count = 0;
    if (!open_look(&k, s)) return 0;
    for (i = 0; i < s->layerCount; i++) {
        const StageLayer *l = &s->layers[i];
        if (!looked_at(l) || (canal_map(s) && l->scrollX == ONE)) continue;     /* from above, a wall ends like that */
        for (side = 0; side < 4; side++) {
            int across = side < LEFT, lines = across ? l->b : l->r, along = across ? l->r : l->b;
            for (a = 0; a < lines; a++) {
                int run = 0, length = 0;
                for (b = 0; b <= along; b++) {
                    int x = l->l + (across ? b : a), y = l->t + (across ? a : b), hit = 0;
                    if (b < along) {
                        int tile = cell(s, i, x, y) & 0xFFF;
                        if (tile && seen(s, l, x, y, side) && !(side == ABOVE && l->scrollX == ONE && l->scrollY == ONE && is_floor(s, x, y))) hit = ends(&k, i, x, y, side, 0);
                        if (hit < SOME || (fine && known(fine, sum_of(&k, tile))->sides[side] >= hit)) hit = 0;
                    }
                    if (hit) { run++; length += hit; continue; }
                    if (length >= LONG) {
                        MapCut c;
                        int at = count < most ? count : most, q;
                        c.layer = i; c.side = side; c.tiles = run;
                        c.x = across ? x - run : x; c.y = across ? y : y - run;
                        for (q = at; q > 0 && out[q - 1].tiles < run; q--) if (q < most) out[q] = out[q - 1];
                        if (q < most) out[q] = c;
                        count++;
                    }
                    run = length = 0;
                }
            }
        }
    }
    return count;
}
/* own: a map that is not of one stage of the disc. Returns how many lines, the longest first. */
int map_cuts(const Stage *s, int own, MapCut *out, int most) {
    return cuts(s, meant(s, own), out, most);
}
const char *map_cut_side(int side) { return k_side[side & 3]; }
/* Where in the map the camera has it in the middle. */
void map_cut_place(const Stage *s, const MapCut *c, int *x, int *y) {
    const StageLayer *l = &s->layers[c->layer];
    int px = c->x * 16 + (c->side < LEFT ? c->tiles * 8 : 0), py = c->y * 16 + (c->side < LEFT ? 0 : c->tiles * 8);
    if (l->scrollX > 0) px = (int)((long long)(px - 160) * ONE / l->scrollX) + 160;
    if (l->scrollY > 0) py = (int)((long long)(py - 120) * ONE / l->scrollY) + 120;
    *x = px < 0 ? 0 : px / 16 >= s->header.width ? s->header.width - 1 : px / 16;
    *y = py < 0 ? 0 : py / 16 >= s->header.height ? s->header.height - 1 : py / 16;
}

/* For tests: all that moves with the ground, half as large, and the cuts in red. */
void map_picture(const Stage *s, const char *path) {
    int w = s->header.width * 8, h = s->header.height * 8, i, q, x, y, n, order[STAGE_LAYERS];
    U8 *to = malloc((size_t)(w * h * 3));
    MapCut *list = malloc(sizeof(*list) * 400);
    FILE *f = fopen(path, "wb");
    Look k;
    if (f && open_look(&k, s)) {
        for (i = 0; i < w * h; i++) { to[i * 3] = 60; to[i * 3 + 1] = 70; to[i * 3 + 2] = 100; }
        for (i = 0; i < s->layerCount; i++) { for (n = i; n > 0 && s->layers[order[n - 1]].z > s->layers[i].z; n--) order[n] = order[n - 1]; order[n] = i; }
        for (i = 0; i < s->layerCount; i++) {
            const StageLayer *l = &s->layers[order[i]];
            if (l->scrollX != ONE || l->scrollY != ONE || l->skip || l->kind == 3) continue;
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                int own = cell(s, order[i], x / 8, y / 8), c = pixel(&k, own & 0xFFF, x % 8 * 2, y % 8 * 2);
                if (c) for (q = 0; q < 3; q++) { int v = (c >> q * 5 & 31) * l->colours[own >> 12][q] / 8; to[(y * w + x) * 3 + q] = (U8)(v > 255 ? 255 : v); }
            }
        }
        n = map_cuts(s, 0, list, 400);
        for (i = 0; i < n && i < 400; i++) if (s->layers[list[i].layer].scrollX == ONE) {
            int across = list[i].side < LEFT;
            for (q = 0; q < list[i].tiles * 8; q++) {
                x = list[i].x * 8 + (across ? q : list[i].side == RIGHT ? 7 : 0);
                y = list[i].y * 8 + (across ? (list[i].side == BELOW ? 7 : 0) : q);
                if (x >= 0 && y >= 0 && x < w && y < h) { U8 *p = to + (y * w + x) * 3; p[0] = 255; p[1] = 0; p[2] = 0; }
            }
        }
        for (y = i = 0; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {      /* walls that are not seen, in light blue */
            int there = 0, a, b;
            if (stage_kind_at(s, x, y) != 0x65) continue;
            for (q = 0; q < s->layerCount; q++) if (s->layers[q].scrollX == ONE && s->layers[q].scrollY == ONE && !s->layers[q].skip) there |= cell(s, q, x, y) & 0xFFF;
            if (there) continue;
            i++;
            for (a = 0; a < 8; a++) for (b = 0; b < 8; b++) { U8 *p = to + ((y * 8 + a) * w + x * 8 + b) * 3; p[0] = 90; p[1] = 220; p[2] = 255; }
        }
        if (i) port_log("maps: %d walls that nobody sees in %s", i, path);
        for (q = 0; q < s->objectCount; q++) {          /* where platforms go, in yellow; the exits in pink */
            static short way[600][2];
            const StageObject *o = &s->objects[q];
            int layer = o->layer & 15, out = layer == 2 && o->type == 42, c = out ? 1 : layer == 3 ? path_seen(s, o, way, 600) : 0;
            if (!c && layer == 3) c = 1;    /* hangs still */
            if (out || (layer == 3 && c == 1)) way[0][0] = way[0][1] = 0;
            for (i = 0; i < c; i++) for (y = -1; y <= 1; y++) for (x = out ? -3 : -8; x <= (out ? 3 : 8); x++) {
                int px = (o->x + way[i][0]) / 2 + x, py = (o->y + way[i][1]) / 2 + y;
                if (px >= 0 && py >= 0 && px < w && py < h) { U8 *p = to + (py * w + px) * 3; p[0] = 240; p[1] = out ? 60 : 210; p[2] = out ? 240 : 0; }
            }
        }
        fprintf(f, "P6\n%d %d\n255\n", w, h);
        fwrite(to, 3, (size_t)(w * h), f);
    }
    if (f) fclose(f);
    free(list);
    free(to);
}

/* PORT_TEST_SCENERY=folder: the layers behind the ground of all stages, half as large, and what ends in a line in red. */
void map_scenery_all(const char *folder) {
    StageLevel levels[32];
    int i, k, q, v, x, y, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) for (k = 1; levels[i].number < 26 && k <= levels[i].stages; k++) {
        Stage *s = getenv("PORT_TEST_MADE") ? map_new(levels[i].id, k, 240, 80) : stage_open(i, k);
        Look at;
        static MapCut list[4000];
        int count;
        if (s && getenv("PORT_TEST_MADE")) map_scenery(s);
        count = s ? cuts(s, NULL, list, 4000) : 0;
        if (s && open_look(&at, s)) for (q = 0; q < s->layerCount; q++) {
            const StageLayer *l = &s->layers[q];
            int w = l->r * 8, h = l->b * 8, cut = 0;
            char path[300];
            U8 *to;
            FILE *f;
            if (l->skip || l->kind == 3 || l->kind == 1 || l->scrollX >= ONE || l->z >= 1000 || !w || !h || !(to = malloc((size_t)(w * h * 3)))) continue;
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                int own = s->cells[q][y / 8 * l->r + x / 8], c = pixel(&at, own & 0xFFF, x % 8 * 2, y % 8 * 2);
                for (v = 0; v < 3; v++) { int b = c ? (c >> v * 5 & 31) * l->colours[own >> 12][v] / 8 : 70 + v * 20; to[(y * w + x) * 3 + v] = (U8)(b > 255 ? 255 : b); }
            }
            for (v = 0; v < count && v < 4000; v++) if (list[v].layer == q) {
                int across = list[v].side < LEFT, o;
                cut++;
                for (o = 0; o < list[v].tiles * 8; o++) {
                    x = (list[v].x - l->l) * 8 + (across ? o : list[v].side == RIGHT ? 7 : 0);
                    y = (list[v].y - l->t) * 8 + (across ? (list[v].side == BELOW ? 7 : 0) : o);
                    if (x >= 0 && y >= 0 && x < w && y < h) { U8 *p = to + (y * w + x) * 3; p[0] = 255; p[1] = p[2] = 0; }
                }
            }
            port_log("scenery: %s %d layer %d z %d scroll %.2f %.2f at %d,%d size %dx%d repeat %d %d stretch %d: %d lines", levels[i].id, k, q, l->z, l->scrollX / 65536.0, l->scrollY / 65536.0, l->l, l->t, l->r, l->b, l->repeatX, l->repeatY, l->stretchX, cut);
            snprintf(path, sizeof(path), "%s/%s-%d-L%d.ppm", folder, levels[i].id, k, q);
            if ((f = fopen(path, "wb"))) { fprintf(f, "P6\n%d %d\n255\n", w, h); fwrite(to, 3, (size_t)(w * h), f); fclose(f); }
            free(to);
        }
        stage_close(s);
    }
}

/* PORT_CUTS=1: of all stages, for tests. PORT_CUTS=raw: also what the disc means to be. */
void map_cuts_all(void) {
    StageLevel levels[32];
    int i, k, q, n = stage_levels(levels, 32), raw = !strcmp(getenv("PORT_CUTS"), "raw");
    for (i = 0; i < n; i++) for (k = 1; k <= levels[i].stages; k++) {
        MapCut list[40];
        Stage *s = levels[i].number == MAP_LEVEL ? NULL : stage_open(i, k);
        int count = s ? cuts(s, raw ? NULL : meant(s, levels[i].number >= 26), list, 40) : 0;
        if (s) port_log("cuts: %s %d: %d", levels[i].id, k, count);
        for (q = 0; q < count && q < 40; q++) {
            int x, y;
            map_cut_place(s, &list[q], &x, &y);
            port_log("cut: %s %d: layer %d, %d,%d: %s, %d tiles; seen at %d,%d", levels[i].id, k, list[q].layer, list[q].x, list[q].y, k_side[list[q].side], list[q].tiles, x, y);
        }
        stage_close(s);
    }
}
