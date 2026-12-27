/* =============================================================================
 * canal.c  --  maps in which he swims with Finn, seen from above
 * =============================================================================
 * The banks of the level FINN are blocks of 4 x 4 tiles: whole ones, and halves for the
 * four directions of a slope. They are found by their pictures, so that no tile numbers are
 * needed here. What stops the craft are kinds of tiles that say to which side they push:
 * one row that it bounces off, and behind it two that it is only put out of (Glide::Move).
 * ========================================================================== */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "game_ptr.h"
#include "maps.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;

enum { WATER, LAND, TL, TR, BL, BR, SHAPES };   /* the last four: land in that corner, up to the other two */
enum { SHOWN = 5, LEAVE = 0, OUT = 99 };        /* how far from the water land is drawn; the zone that leads out */

int canal_map(const Stage *s) { return s->map.on && map_play_of(s->map.base) == MAP_WATER; }
static int cells_wide(const Stage *s) { return s->header.width / CANAL; }
static int cells_high(const Stage *s) { return s->header.height / CANAL; }
static int inside(const Stage *s, int x, int y) { return x > 0 && y > 0 && x < cells_wide(s) - 1 && y < cells_high(s) - 1; }

int canal_water(const Stage *s, int x, int y) {
    int at = y * cells_wide(s) + x;
    return inside(s, x, y) && at < STAGE_CANAL * 8 && s->map.canal[at / 8] >> at % 8 & 1;
}
void canal_set(Stage *s, int x, int y, int water) {
    int at = y * cells_wide(s) + x;
    if (!inside(s, x, y) || at >= STAGE_CANAL * 8) return;
    if (water) s->map.canal[at / 8] |= (U8)(1 << at % 8);
    else s->map.canal[at / 8] &= (U8)~(1 << at % 8);
}

/* ---- what the level has ----------------------------------------------------- */

enum { MOST = 160 };
typedef struct Block { U16 cell[CANAL * CANAL]; short x; } Block;       /* x: where it is on the disc */
static struct Art { char base[5]; int layer, count[SHAPES]; Block blocks[SHAPES][MOST]; } s_art;    /* layer: of the base */

/* How many of its dots are there, in the half that belongs to the land and in the other. */
static void dots(const Stage *s, const U8 *px, U32 size, int cell, int shape, int *land, int *water) {
    U32 many = 0, colours = 0, item[3];
    const U8 *which = stage_asset(s->tileFile, 301, &many), *palettes = stage_asset(s->tileFile, 400, &colours);
    int n = (cell & 0xFFF) - 1, small = n >= s->header.bigTiles, i, all = s->header.bigTiles + s->header.smallTiles;
    U32 at = small ? (U32)s->header.bigTiles * 256 + (U32)(n - s->header.bigTiles) * 128 : (U32)n * 256;
    *land = *water = 0;
    if (n < 0 || n >= all || at + (small ? 128 : 256) > size || !which || (U32)n >= many || !palettes || 16 + which[n] * 12u > colours) return;
    memcpy(item, palettes + 4 + which[n] * 12, 12);
    for (i = 0; i < 256; i++) {
        int x = i % 16, y = i / 16, v = small ? px[at + (U32)i / 2] >> (i & 1) * 4 & 15 : px[at + (U32)i], d = 0;
        /* The slopes of the disc are up to three dots beside the line. */
        if (shape == TL) d = 15 - x - y;
        else if (shape == BR) d = x + y - 15;
        else if (shape == TR) d = x - y;
        else if (shape == BL) d = y - x;
        if (item[2] + (U32)v * 2 + 2 > colours || !(palettes[item[2] + (U32)v * 2] | palettes[item[2] + (U32)v * 2 + 1])) continue;     /* nothing there */
        if (d > 3) ++*land;
        if (d < -3) ++*water;
    }
}
/* Where a tile of a cell is: 1 = on the land, 0 = on the edge, -1 = in the water. */
static int side(int shape, int x, int y) {
    int d = shape == TL ? 3 - x - y : shape == BR ? x + y - 3 : shape == TR ? x - y : shape == BL ? y - x : shape == LAND ? 1 : -1;
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}
static int is_shape(const Stage *s, const U8 *whole, const U8 *px, U32 size, const U16 *c, int shape) {
    int i;
    for (i = 0; i < CANAL * CANAL; i++) {
        int where = side(shape, i % CANAL, i / CANAL), land, water;
        if (where > 0 && !whole[c[i] & 0xFFF]) return 0;
        if (where < 0 && whole[c[i] & 0xFFF]) return 0;
        if (where) continue;
        dots(s, px, size, c[i], shape, &land, &water);
        if (land < 72 || water > 4) return 0;
    }
    return 1;
}
static const struct Art *art(const Stage *s) {
    StageLevel levels[32];
    static U8 whole[4096];
    Stage *base = NULL;
    const U8 *px;
    U32 size = 0;
    int i, k, x, y, n = stage_levels(levels, 32), most = 0;
    if (!strcmp(s_art.base, s->map.base)) return &s_art;
    memset(&s_art, 0, sizeof(s_art));
    strcpy(s_art.base, s->map.base);
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, s->map.base)) base = stage_open(i, 1);
    if (!base || !(px = stage_asset(base->tileFile, 300, &size))) { stage_close(base); return &s_art; }
    for (i = 0; i < 4096; i++) {
        int land, water;
        dots(base, px, size, i, TL, &land, &water);
        whole[i] = land >= 77 && water >= 77;                   /* of 78 each */
    }
    for (i = 0; i < base->layerCount; i++) {                    /* the banks are the one with the most in it */
        const StageLayer *l = &base->layers[i];
        for (k = n = 0; k < l->r * l->b; k++) n += base->cells[i][k] != 0;
        if (n > most && l->scrollX == 0x10000) { most = n; s_art.layer = i; }
    }
    for (y = 0; y + CANAL <= base->layers[s_art.layer].b; y++) for (x = 0; x + CANAL <= base->layers[s_art.layer].r; x++) {
        const StageLayer *l = &base->layers[s_art.layer];
        Block b;
        for (i = 0; i < CANAL * CANAL; i++) b.cell[i] = base->cells[s_art.layer][(y + i / CANAL) * l->r + x + i % CANAL];
        b.x = (short)(x + l->l);
        for (k = LAND; k < SHAPES; k++) {
            if (k == LAND && ((x + l->l) % CANAL || (y + l->t) % CANAL != 1)) continue;    /* where its blocks begin */
            if (s_art.count[k] == MOST || !is_shape(base, whole, px, size, b.cell, k)) continue;
            for (i = 0; k != LAND && i < CANAL * CANAL; i++) if (side(k, i % CANAL, i / CANAL) < 0) b.cell[i] = 0;
            for (i = 0; i < s_art.count[k] && memcmp(s_art.blocks[k][i].cell, b.cell, sizeof(b.cell)); i++) { }
            if (i == s_art.count[k]) s_art.blocks[k][s_art.count[k]++] = b;
        }
    }
    stage_close(base);
    return &s_art;
}

/* ---- from the grid to tiles ------------------------------------------------- */

/* A corner of land that stands out is cut off, and one of the water that goes in is filled. */
static int cut(const Stage *s, int x, int y) {
    int l = canal_water(s, x - 1, y), r = canal_water(s, x + 1, y), t = canal_water(s, x, y - 1), b = canal_water(s, x, y + 1);
    if (r && b && !l && !t) return TL;
    if (l && b && !r && !t) return TR;
    if (r && t && !l && !b) return BL;
    if (l && t && !r && !b) return BR;
    return LAND;
}
static int shape_of(const Stage *s, int x, int y) {
    int l, r, t, b;
    if (!canal_water(s, x, y)) return cut(s, x, y);
    #define WHOLE(x, y) (!canal_water(s, x, y) && cut(s, x, y) == LAND)
    l = WHOLE(x - 1, y); r = WHOLE(x + 1, y); t = WHOLE(x, y - 1); b = WHOLE(x, y + 1);
    #undef WHOLE
    if (l && t && canal_water(s, x + 1, y) && canal_water(s, x, y + 1)) return TL;
    if (r && t && canal_water(s, x - 1, y) && canal_water(s, x, y + 1)) return TR;
    if (l && b && canal_water(s, x + 1, y) && canal_water(s, x, y - 1)) return BL;
    if (r && b && canal_water(s, x - 1, y) && canal_water(s, x, y - 1)) return BR;
    return WATER;
}
/* As side(), and which slope it is on. */
static int tile_side(const Stage *s, int x, int y, int *shape) {
    if (x < 0 || y < 0) { *shape = LAND; return 1; }
    *shape = shape_of(s, x / CANAL, y / CANAL);
    return side(*shape, x % CANAL, y % CANAL);
}

/* The kinds, by where the water is from there, each way -1, 0 or 1: the one it bounces off, and those behind it. */
static const U8 k_edge[3][3] = { { 0xDF, 0xDE, 0xDD }, { 0xCB, 0, 0xC9 }, { 0xB7, 0xB6, 0xB5 } },
                k_behind[3][3] = { { 0xB8, 0xB9, 0xBA }, { 0xCC, 0, 0xCE }, { 0xE0, 0xE1, 0xE2 } };
static const signed char k_way[SHAPES][2] = { { 0, 0 }, { 0, 0 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
enum { DEEP = 3 };
static int kind_of(const Stage *s, int x, int y) {
    int shape, dx, dy, best = 1000, wx = 0, wy = 0, near = tile_side(s, x, y, &shape);
    if (near < 0) return 0;
    if (!near) return k_edge[k_way[shape][1] + 1][k_way[shape][0] + 1];
    for (dy = -DEEP; dy <= DEEP; dy++) for (dx = -DEEP; dx <= DEEP; dx++) {
        int d = (dx * dx + dy * dy) * 2, there;
        if (d - 1 >= best || (there = tile_side(s, x + dx, y + dy, &shape)) > 0) continue;
        if (!there) { d--; wx = k_way[shape][0]; wy = k_way[shape][1]; }      /* a slope counts before what is as near */
        else { wx = abs(dx) < abs(dy) ? 0 : dx < 0 ? -1 : 1; wy = abs(dy) < abs(dx) ? 0 : dy < 0 ? -1 : 1; }
        best = d;
    }
    if (best == 1000) return 0;
    return (best == 2 ? k_edge : k_behind)[wy + 1][wx + 1];
}

static U32 mix(U32 v) { v ^= v >> 15; v *= 0x2C1B3C6Du; v ^= v >> 12; v *= 0x297A2D39u; return v ^ v >> 15; }
/* Blocks beside each other come from the same part of the level, which changes along the map. */
static const Block *block_for(const Stage *s, const struct Art *a, int shape, int x, int y) {
    U32 at = mix((U32)(x * 7919 + y * 104729 + s->map.key[15] * 31 + s->map.key[14]));
    int n = a->count[shape], from, to, want = 24 + (int)(mix((U32)(x / 7 * 131 + y / 9 * 17 + s->map.key[13])) % 160), wide;
    const Block *b = a->blocks[shape];
    if (!n) return NULL;
    if (shape != LAND) return &b[at % (U32)n];
    for (wide = 12; wide < 400; wide *= 2) {
        int pick;
        for (from = to = 0; from < n; from++) to += abs(b[from].x - want) < wide;
        if (to < 4 && wide < 200) continue;
        for (pick = to ? (int)(at % (U32)to) : 0, from = 0; from < n; from++) if (abs(b[from].x - want) < wide && !pick--) return &b[from];
    }
    return &b[at % (U32)n];
}

void canal_lay(Stage *s, int x0, int y0, int x1, int y1) {
    const struct Art *a = art(s);
    int wide = cells_wide(s), high = cells_high(s), x, y, i, layer = -1;
    for (i = 0; i < s->layerCount; i++) if (s->map.ground[i] && s->map.layerOf[i] == a->layer) layer = i;
    x0 -= SHOWN + 1; y0 -= SHOWN + 1; x1 += SHOWN + 1; y1 += SHOWN + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= wide) x1 = wide - 1;
    if (y1 >= high) y1 = high - 1;
    for (y = y0; y <= y1 && layer >= 0; y++) for (x = x0; x <= x1; x++) {
        int shape = shape_of(s, x, y), near = shape != LAND, dx, dy;
        const Block *b;
        for (dy = -SHOWN; dy <= SHOWN && !near; dy++) for (dx = -SHOWN; dx <= SHOWN && !near; dx++) near = canal_water(s, x + dx, y + dy);
        b = near && shape ? block_for(s, a, shape, x, y) : NULL;
        for (i = 0; i < CANAL * CANAL; i++) {
            int tx = x * CANAL + i % CANAL, ty = y * CANAL + i / CANAL;
            s->cells[layer][ty * s->layers[layer].r + tx] = b ? b->cell[i] : 0;
            stage_set_kind(s, tx, ty, near ? kind_of(s, tx, ty) : 0);
        }
    }
}
void canal_lay_all(Stage *s) { canal_lay(s, 0, 0, cells_wide(s), cells_high(s)); }

/* ---- the walls -------------------------------------------------------------- */

/* Across, down, up to the right and down to the right; one and two cells long. First as near as the banks, then half
 * as large, at the bottom. */
#define FOUR(n) { { 0, 0 }, { n, 0 } }, { { 0, 0 }, { 0, n } }, { { 0, n }, { n, 0 } }, { { 0, 0 }, { n, n } }
const short k_canalLines[CANAL_LINES][2][2] = { FOUR(64), FOUR(128), FOUR(32), FOUR(64) };
#undef FOUR
enum { ACROSS, DOWN, RISING, FALLING };
/* As in the level: the bottom goes half as fast as the banks, seen from the middle of the picture. */
enum { BANK_Z = 1351, BOTTOM_Z = 251, WHOLE = 0x10000, MIDDLE_X = 160, MIDDLE_Y = 112 };
typedef struct Wall {                                           /* PathDef */
    int look, path; short area[4], x, y; int scrollX, scrollY; U16 z, unused;
    int backPath; short backArea[4], backX, backY; int backScrollX, backScrollY; U32 backZ; int shown;
} Wall;
typedef char wall_is_64[sizeof(Wall) == 64 ? 1 : -1];

/* Is there land at that side of a cell? 0 = left, 1 = right, 2 = top, 3 = bottom */
static int land_at(const Stage *s, int x, int y, int at) {
    static const U8 k_sides[SHAPES] = { 0, 15, 1 | 4, 2 | 4, 1 | 8, 2 | 8 };
    return k_sides[shape_of(s, x, y)] >> at & 1;
}
static int wall_there(const Stage *s, int way, int x, int y) {
    int shape;
    if (x < 0 || y < 0 || x > cells_wide(s) || y > cells_high(s)) return 0;
    if (way == ACROSS) return x < cells_wide(s) && land_at(s, x, y - 1, 3) != land_at(s, x, y, 2);
    if (way == DOWN) return y < cells_high(s) && land_at(s, x - 1, y, 1) != land_at(s, x, y, 0);
    shape = shape_of(s, x, y);
    return way == RISING ? shape == TL || shape == BR : shape == TR || shape == BL;
}
void *canal_walls(const Stage *s, int first, U16 *count) {
    static const signed char k_next[4][2] = { { 1, 0 }, { 0, 1 }, { 1, -1 }, { 1, 1 } };
    /* Which picture the level has on such a strip. It has none that go straight down. */
    static const U8 k_look[2][4] = { { 113, 113, 102, 103 }, { 125, 125, 123, 121 } };
    enum { MANY = 4000 };
    static Wall walls[MANY];
    Wall *to;
    int way, x, y, n = 0;
    for (way = 0; way < 4; way++) for (y = 0; y <= cells_high(s); y++) for (x = 0; x <= cells_wide(s); x++) {
        int dx = k_next[way][0], dy = k_next[way][1], before = 0, size, k, l, t;
        Wall *w = &walls[n];
        if (n == MANY || !wall_there(s, way, x, y)) continue;
        while (wall_there(s, way, x - dx * (before + 1), y - dy * (before + 1))) before++;
        if (before & 1) continue;                               /* the one before it goes on to here */
        size = wall_there(s, way, x + dx, y + dy) ? 2 : 1;
        l = x * 64;
        t = (way == RISING && size == 2 ? y - 1 : y) * 64;
        memset(w, 0, sizeof(*w));
        w->look = k_look[size - 1][way];
        w->path = first + 8 + (size - 1) * 4 + way;
        w->backPath = first + (size - 1) * 4 + way;
        w->backX = (short)l; w->backY = (short)t;
        w->x = (short)(l / 2 + MIDDLE_X / 2); w->y = (short)(t / 2 + MIDDLE_Y / 2);
        for (k = 0; k < 4; k++) {
            int long_ = k < 2 ? 0 : (k == 2 && way != DOWN) || (k == 3 && way != ACROSS) ? 64 * size : 0, room = k < 2 ? -8 : 8;
            w->backArea[k] = (short)((k & 1 ? w->backY : w->backX) + long_ + room);
            w->area[k] = (short)((k & 1 ? w->y : w->x) + long_ / 2 + room);
        }
        w->scrollX = w->scrollY = WHOLE / 2;
        w->backScrollX = w->backScrollY = WHOLE;
        w->z = BOTTOM_Z;
        w->backZ = BANK_Z;
        n++;
    }
    to = port_lend(sizeof(Wall) * (size_t)(n + 1));
    memcpy(to, walls, sizeof(Wall) * (size_t)n);
    *count = (U16)n;
    return to;
}

void canal_exit(Stage *s, int x, int y) {
    int i, n;
    StageZone z = { 0 };
    for (i = n = 0; i < s->zoneCount; i++) if (s->zones[i].kind != LEAVE) { s->zones[n] = s->zones[i]; s->zoneFrom[n++] = s->zoneFrom[i]; }
    s->zoneCount = n;
    if (!inside(s, x, y) || n >= STAGE_ZONES) return;
    /* As wide as one cell, and as high as the water is there. */
    for (i = y; canal_water(s, x, i - 1); i--) { }
    for (n = y; canal_water(s, x, n + 1); n++) { }
    z.l = (short)(x * CANAL * 16); z.r = (short)(z.l + CANAL * 16);
    z.t = (short)(i * CANAL * 16); z.b = (short)((n + 1) * CANAL * 16);
    z.kind = LEAVE;
    z.arg = OUT;
    s->zones[s->zoneCount] = z;
    s->zoneFrom[s->zoneCount++] = -1;
}

int canal_line(Stage *s, const char *line) {
    char bits[80];
    int y, i, wide = cells_wide(s);
    if (sscanf(line, "map canal %d %79[0-9a-f]", &y, bits) != 2 || !canal_map(s) || y < 0 || y >= cells_high(s) || (int)strlen(bits) != (wide + 3) / 4) return 0;
    for (i = 0; i < wide; i++) {
        int c = bits[i / 4];
        canal_set(s, i, y, (c <= '9' ? c - '0' : c - 'a' + 10) >> i % 4 & 1);
    }
    return 1;
}

/* Only what the level has: the others look for Klaymen on his feet. */
int canal_thing(const StageObject *o) {
    int layer = o->layer & 15;
    return (layer == 3 && o->type == 25) || (layer == 2 && (o->type == 2 || o->type == 9 || o->type == 13 || o->type == 16 || (o->type >= 201 && o->type <= 228)));
}

/* ---- out of nothing --------------------------------------------------------- */

static U32 s_seed;
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return n > 0 ? (int)((s_seed >> 16 & 0x7FFF) * (U32)n >> 15) : 0; }
static double some(double from, double to) { return from + (to - from) * roll(1000) / 1000; }

static void carve(Stage *s, double x, double y, double r) {
    int cx, cy;
    for (cy = (int)(y - r); cy <= (int)(y + r) + 1; cy++) for (cx = (int)(x - r); cx <= (int)(x + r) + 1; cx++) {
        double dx = cx + 0.5 - x, dy = cy + 0.5 - y;
        if (dx * dx + dy * dy <= r * r) canal_set(s, cx, cy, 1);
    }
}
static void put(Stage *s, int layer, int type, double x, double y) {
    StageObject o;
    const ObjectKind *k;
    memset(&o, 0, sizeof(o));
    o.type = (U16)type;
    o.layer = (U8)layer;
    k = object_kind(&o);
    if (!k || s->objectCount >= MAP_THINGS || shape_of(s, (int)(x / 64), (int)(y / 64)) != WATER) return;
    o.channel = k->channel;
    o.x = (short)x; o.y = (short)y;
    o.l = (short)(x + k->l); o.t = (short)(y + k->t); o.r = (short)(x + k->r); o.b = (short)(y + k->b);
    s->from[s->objectCount] = -1;
    s->objects[s->objectCount++] = o;
}

enum { WAYS = 80, CLAY = 2, LIFE = 9, MINE = 25 };
Stage *canal_generate(const MapRecipe *r) {
    Stage *s = map_new(r->base, r->part, r->width, r->height);
    int wide = r->width / CANAL, high = r->height / CANAL, n, i, k;
    double at[WAYS][2], thick = 1.75 - r->rough * 0.2, low = 2 + thick, floor = high - 2 - thick;
    if (!s) return NULL;
    s_seed = (U32)r->seed * 2654435761u + 7;
    snprintf(s->map.key, sizeof(s->map.key), "%08x%08x", mix(s_seed), mix(s_seed + 1));     /* the same number, the same blocks */
    if (floor < low) floor = low = high / 2.0;
    n = (wide - 12) / (8 - r->rough);
    if (n < 2) n = 2;
    if (n > WAYS - 1) n = WAYS - 1;
    /* It swings from side to side, and goes on to the right. */
    for (i = 0; i <= n; i++) {
        double middle = (low + floor) / 2, half = (floor - low) / 2;
        at[i][0] = 5 + (wide - 14.0) * i / n;
        at[i][1] = middle + (i & 1 ? half : -half) * some(0.1 + r->rough * 0.15, 1) * (roll(5) ? 1 : -1);
    }
    for (i = 0; i < n; i++) {
        double x0 = at[i][0], y0 = at[i][1], x1 = at[i + 1][0], y1 = at[i + 1][1], t;
        for (t = 0; t <= 1; t += 0.02) {
            double y = y0 + (y1 - y0) * (0.5 - 0.5 * cos(t * 3.14159265));
            carve(s, x0 + (x1 - x0) * t, y, thick);
        }
        /* Another way round to the one after the next, so that an island stays between them, or a bay. */
        if (i + 2 <= n && roll(6) < 2 + r->closed * 3) {
            double y2 = at[i + 2][1], top = (y0 + y2) / 2 - y1, far = y1 + top * 2;
            if (far < low) far = low;
            if (far > floor) far = floor;
            if (fabs(far - y1) >= thick * 2 + 2) for (t = 0; t <= 1; t += 0.01) {
                double c = sin(t * 3.14159265);
                carve(s, x0 + (at[i + 2][0] - x0) * t, y0 + (y2 - y0) * t + (far - (y0 + y2) / 2) * c, thick - 0.2);
            }
        }
    }
    /* He comes in at the left, swimming to the right, and leaves to the right. */
    for (i = 2; i < 6; i++) carve(s, i, at[0][1], thick);
    for (i = wide - 10; i < wide - 1; i++) carve(s, i, at[n][1], thick);
    s->header.startX = 10;
    s->header.startY = (short)(at[0][1] * CANAL);
    canal_exit(s, wide - 6, (int)at[n][1]);
    for (i = 1; i < n; i++) {
        double x = at[i][0] * 64, y = at[i][1] * 64;
        int below = i & 1;                                      /* he turns here, and the inner side is the short way */
        if (roll(4) < r->treats) for (k = -2; k <= 2; k++) put(s, 2, CLAY, x + k * 28, y + (below ? -1 : 1) * (abs(k) * 8 - 12));
        if (i > 1 && roll(4) < r->enemies) {
            int was = s->objectCount;
            put(s, 3, MINE, x + some(-20, 20), y + (below ? 1 : -1) * thick * 30);
            if (s->objectCount > was && r->enemies > 1 && roll(3) < r->enemies - 1) {     /* it goes to and fro */
                MapPath p = { PATH_DOWN, 0, 80, 1, 0, { { 0 } } };
                s->objects[was].y = (short)(y - 40);
                s->objects[was].t = (short)(y - 48); s->objects[was].b = (short)(y - 32);
                path_new(s, &s->objects[was], &p);
            }
        }
        if (roll(4) < r->treats) {                              /* on the way to the next one */
            double mx = (at[i][0] + at[i + 1][0]) * 32, my = (at[i][1] + at[i + 1][1]) * 32, dx = at[i + 1][0] - at[i][0], dy = (at[i + 1][1] - at[i][1]) * 1.5, d = sqrt(dx * dx + dy * dy) + 0.01;
            for (k = -3; k <= 3; k++) put(s, 2, CLAY, mx + dx / d * k * 26, my + dy / d * k * 26);
        }
        if (roll(14) < r->treats) put(s, 2, LIFE, x + 60, y);
    }
    canal_lay_all(s);
    return s;
}
