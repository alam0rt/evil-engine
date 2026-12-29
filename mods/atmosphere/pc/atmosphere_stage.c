/* =============================================================================
 * atmosphere_stage.c  --  makes the map of FREE FALL, see atmosphere.h
 * =============================================================================
 * Everything far away is on layers that move by less than the camera does. So where on its
 * layer a thing has to be depends on when he is to pass it: row_when().
 * ========================================================================== */
#define MAKE_GROUND 9                       /* Skullmonkey Gate */
#define MAKE_GROUND_END 11
#include "game_ptr.h"
#include "stage_make.h"
#include "atmosphere.h"
#include "editor.h"
#include "port_runtime.h"
#include "../../../src/cxx/asset_names.hh"

int fall_has_bolt;
static int fall_has_flyers;
int fall_has_fire, fall_has_birds, fall_has_projector, fall_has_skulls, fall_has_bombers, fall_has_mines;

enum { WIDTH = FALL_WIDTH, HEIGHT = FALL_HEIGHT, DOWN = HEIGHT * 16 - 240 };

/* The row that is in the middle of the picture when the camera is at y. */
static int row_when(int y, float scroll) { return (int)(((float)y * scroll + 120) / 16); }
static int rows_of(float scroll) { return (int)((DOWN * scroll + 240) / 16) + 6; }
/* One that goes round from left to right, but not up and down. */
static int wide_layer(int top, int w, int h, int z, float scroll) {
    int at = new_layer(0, top, w, h, z, scroll);
    s_stage->layers[at].repeatY = 257;
    return at;
}

/* ---- the sky: black, the blue edge of the air, a night over land ---- */

static void make_sky(void) {
    static const float k_space[4][3] = { { 2, 2, 8 }, { 2, 3, 14 }, { 4, 8, 32 }, { 8, 20, 66 } };
    static const float k_edge[4][3] = { { 8, 20, 66 }, { 26, 78, 144 }, { 22, 66, 122 }, { 19, 36, 46 } };
    /* The sky layer draws at half brightness. Match the clear colour before
     * the last row scrolls away, allowing for the 5-bit tile palette. */
    float k_night[4][3] = { { 19, 36, 46 }, { 24, 43, 45 } };
    for (int c = 0; c < 3; c++)
        k_night[2][c] = k_night[3][c] = 2 * s_stage->header.back[c];
    static const float SCROLL = 0.06f;      /* all of it within 1024 pixels: some emulators do not draw what is further down */
    const float (*const k[3])[3] = { k_space, k_edge, k_night };
    int rows = rows_of(SCROLL) - 6, ends[4], part, at = wide_layer(0, 32, rows, 40, SCROLL);
    tint(at, 1, 64, 62, 64);
    ends[0] = 0;
    ends[1] = row_when(AIR_BEGINS, SCROLL) + 4;
    ends[2] = row_when(CLOUDS + 300, SCROLL) + 1;
    /* Below the haze expose the exact PHRO background colour. */
    ends[3] = (int)(DOWN * SCROLL / 16) + 1;
    for (part = 0; part < 3; part++) {
        int high = ends[part + 1] - ends[part], x, y;
        U16 tiles[128];
        Art a = new_art(16, high * 16);
        for (y = 0; y < a.h; y++) for (x = 0; x < 16; x++) {
            a.v[y * 16 + x] = ((float)y + 0.5f) / (float)a.h;
            a.there[y * 16 + x] = 1;
        }
        art_tiles(&a, ramp(k[part], 4, 0), SOLID, 0, tiles);
        for (y = 0; y < high; y++) for (x = 0; x < 32; x++) put(at, x, ends[part] + y, tiles[y] | (part == 2 ? 0x1000 : 0));
        drop_art(&a);
    }
}

/* Sample the glow on the disc at several sizes. Baking these into the scrolling
 * layers keeps hundreds of distant lights out of the entity list. */
static void make_stars(const Stage *stage) {
    static const float white[2][3] = { { 0, 0, 0 }, { 255, 255, 255 } };
    static const struct { float scroll; int width, spacing, diameter, brightness; } layers[] = {
        { .022f, 53, 3, 3, 96 }, { .075f, 61, 8, 6, 112 }, { .19f, 47, 28, 12, 136 }
    };
    Art glow = sprite_light(stage, SPR_FX_UNIVERSE_ENEMA_GLOW);
    int palette = ramp(white, 2, 1), i;
    if (!glow.v) return;
    for (i = 0; i < 3; i++) {
        float scroll = layers[i].scroll;
        int w = layers[i].width, rows = row_when(CLOUDS, scroll) + 8;
        int at = wide_layer(0, w, rows, 60 + i * 10, scroll), j, x, y;
        Art strip = new_art(16 * 8, 16);
        U16 tiles[8];
        for (j = 0; j < 8; j++) {
            float d = layers[i].diameter * (0.65f + j * .05f);
            float cx = 8 + (roll(5) - 2), cy = 8 + (roll(5) - 2);
            for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) {
                int n = y * strip.w + j * 16 + x;
                strip.v[n] = smooth_at(&glow, (glow.w - 1) * .5f + (x - cx) * glow.w / d,
                                              (glow.h - 1) * .5f + (y - cy) * glow.h / d);
                strip.there[n] = 1;
            }
        }
        art_tiles(&strip, palette, SEE_THROUGH, 1, tiles);
        drop_art(&strip);
        s_stage->layers[at].kind = ADDED;
        for (j = 0; j < 4; j++) {
            int b = layers[i].brightness * (4 - j) / 4;
            tint(at, j, b, b, b);
            tint(at, j + 4, b / 2, b * 3 / 4, b);
            tint(at, j + 8, b, b * 3 / 4, b / 2);
        }
        for (y = 0; y < rows; y++) for (x = 0; x < w; x++) {
            float down = (y * 16 - 120) / scroll;
            if (y * 16 + 16 >= AIR_CALM * scroll) continue;
            float density = limit((CLOUDS - down) / (CLOUDS - AIR_BEGINS), 0, 1);
            if (!roll(layers[i].spacing) && roll(1000) < density * 1000)
                put(at, x, y, tiles[roll(8)] | (roll(3) * 4 + roll(4)) << 12);
        }
    }
    drop_art(&glow);
}

/* Tile numbers are local to a source, so each source needs its own cache. */
static int upside_down(Source *s, int n, U16 *made) {
    const Stage *g = s->stage;
    int big = g->header.bigTiles, small = n > big, stride = small ? 8 : 16, y;
    U8 px[256];
    if (n < 1 || n > big + g->header.smallTiles || n >= 4096) return 0;
    if (!made[n]) {
        const U8 *from = stage_asset(g->tileFile, 300, 0);
        const U8 *palettes = stage_asset(g->tileFile, 301, 0), *flags = stage_asset(g->tileFile, 302, 0);
        from += small ? big * 256 + (n - big - 1) * 128 : (n - 1) * 256;
        for (y = 0; y < 16; y++) memcpy(px + y * stride, from + (15 - y) * stride, stride);
        made[n] = (U16)add_tile(px, small, palette_from(s, palettes[n - 1]), flags[n - 1] & SEE_THROUGH);
    }
    return made[n];
}
/* The bottom of SOAR 2's moon ends abruptly. Turn its curved crown
 * downwards at the top of the map and let the camera leave it behind. */
static void make_moon(Source *soar) {
    const StageLayer *f = &soar->stage->layers[2];
    U16 flipped[4096] = { 0 };
    int rows = f->b < 6 ? f->b : 6;
    /* Wide view fits a backdrop to its travel across the whole level.
     * Give it enough horizontal travel to avoid cropping the top at zoom. */
    int at = new_layer(0, 0, 120, rows_of(.055f), 90, .055f);
    s_stage->layers[at].scrollX = ONE * 5 / 8;
    for (int y = 0; y < rows; y++) for (int x = 0; x < f->r; x++) {
        int cell = cell_of(soar, 2, f->l + x, f->t + y);
        put(at, 6 + x, rows - 1 - y, upside_down(soar, cell & 0xFFF, flipped) | (cell & 0xF000));
    }
    memcpy(s_stage->layers[at].colours, f->colours, sizeof(f->colours));
}

/* ---- cloud banks ---- */
static void bank(Source *clouds, int from, int layer, int row, int shift, int rows) {
    static U16 flipped[4096];  /* only one cloud source is used per map */
    const StageLayer *f = &clouds->stage->layers[from], *l = &s_stage->layers[layer];
    int x, y;
    for (y = 0; y < rows * 2; y++) for (x = 0; x < l->r; x++) {
        int down = y < rows ? y : rows * 2 - 1 - y, n = cell_of(clouds, from, f->l + (x + shift) % f->r, f->t + down) & 0xFFF;
        int cell = y < rows ? tile_from(clouds, n) : upside_down(clouds, n, flipped);
        int at = (row + y - l->t) * l->r + x;
        if (cell && at >= 0 && at < l->r * l->b && !s_stage->cells[layer][at]) s_stage->cells[layer][at] = (U16)(cell | (y * 16 / (rows * 2)) << 12);
    }
}
static void make_clouds(Source *clouds) {
    static const struct { int z, lower, speed; float scroll; U8 top[3], under[3]; } k[6] = {
        { 200, 0, 0, 0.25f, { 22, 34, 62 }, { 12, 20, 40 } }, { 300, -4, -1, 0.4f, { 34, 48, 78 }, { 16, 25, 46 } },
        { 310, 2, -1, 0.42f, { 38, 52, 82 }, { 17, 26, 48 } }, { 400, -3, -1, 0.6f, { 48, 62, 92 }, { 20, 30, 52 } },
        { 410, 4, -2, 0.63f, { 52, 66, 96 }, { 22, 32, 54 } }, { 700, 0, -2, 0.85f, { 62, 76, 104 }, { 24, 35, 58 } },
    };
    int i, j, c;
    for (i = 0; i < 6; i++) {
        int row = row_when(CLOUDS, k[i].scroll) - 6 + k[i].lower, at = wide_layer(row, 32, 12, k[i].z, k[i].scroll);
        bank(clouds, 3, at, row, i * 5, clouds->stage->layers[3].b);
        for (j = 0; j < 16; j++) for (c = 0; c < 3; c++) {      /* darker and darker towards the lower side */
            s_stage->layers[at].colours[j][c] = (U8)(k[i].top[c] + (k[i].under[c] - k[i].top[c]) * j / 15);
        }
        s_stage->layers[at].speedX = (short)k[i].speed;
    }
    /* Mist, in front of him too. */
    for (i = 0; i < 2; i++) {
        float scroll = i ? 1.5f : 0.5f;
        int row = row_when(i ? CLOUDS : CLOUDS - 700, scroll), at = wide_layer(row - 15, 21, 32, i ? 1250 : 350, scroll);
        for (j = 0; j < (i ? 3 : 1); j++) bank(clouds, 9, at, row - 15 + j * 10, j * 8, clouds->stage->layers[9].b);
        s_stage->layers[at].kind = ADDED;
        tint_all(at, i ? 26 : 10, i ? 34 : 15, i ? 50 : 26);
        s_stage->layers[at].speedX = (short)(i ? -6 : -2);
    }
}

/* BRG1 has no underside. Reflect the top rows at native scale, reusing the
 * same tiles for every pass. Short reflections isolate individual curls. */
typedef struct CloudPass {
    int layer, rows, offset, shift, z;
    float scroll;
    U8 top[3], bottom[3];
} CloudPass;

static void bridge_pass(Source *bridge, const CloudPass *pass) {
    const StageLayer *f = &bridge->stage->layers[pass->layer];
    int rows = f->b < pass->rows ? f->b : pass->rows;
    int row = row_when(CLOUDS + pass->offset, pass->scroll) - rows;
    int at = wide_layer(row, f->r, rows * 2, pass->z, pass->scroll);
    s_stage->layers[at].scrollX = f->scrollX;
    bank(bridge, pass->layer, at, row, pass->shift, rows);
    for (int j = 0; j < 16; j++) for (int c = 0; c < 3; c++)
        s_stage->layers[at].colours[j][c] = (U8)((pass->top[c] * (15 - j) + pass->bottom[c] * j) / 15);
}

static int use_bridge_clouds(void) {
    static const CloudPass original[] = {
        { 0, 6, 0, 0, 150, .28f, {75,75,87}, {30,30,42} },
        { 1, 7, 0, 0, 250, .56f, {108,108,120}, {33,33,45} }
    };
    static const CloudPass wisps[] = {
        { 1, 3, -530, 9, 310, .51f, {83,89,114}, {41,48,68} },
        { 0, 8, -15, 3, 150, .31f, {67,74,90}, {31,36,51} },
        { 1, 6, 85, 0, 260, .59f, {105,108,124}, {37,41,59} },
        { 1, 3, 490, 26, 380, .84f, {90,96,108}, {28,33,44} }
    };
    static const CloudPass sunset[] = {
        { 0, 9, -245, 6, 150, .28f, {110,89,91}, {53,43,58} },
        { 1, 7, -75, 15, 230, .45f, {138,108,96}, {64,45,60} },
        { 0, 8, 140, 11, 310, .63f, {107,74,71}, {43,35,52} },
        { 1, 5, 325, 2, 380, .88f, {123,91,80}, {35,31,44} }
    };
    static const CloudPass storm[] = {
        { 0, 9, -370, 8, 150, .30f, {55,74,105}, {22,30,55} },
        { 1, 8, -230, 20, 210, .44f, {79,97,126}, {28,34,62} },
        { 0, 7, 70, 1, 260, .54f, {62,72,96}, {20,27,46} },
        { 1, 8, 235, 4, 320, .68f, {84,91,111}, {21,26,40} },
        { 1, 4, 545, 24, 390, .96f, {59,65,85}, {20,22,34} }
    };
    static const struct { const char *name; const CloudPass *passes; int count; } presets[] = {
        { "BRG1", original, sizeof(original) / sizeof(*original) },
        { "WISPS", wisps, sizeof(wisps) / sizeof(*wisps) },
        { "SUNSET", sunset, sizeof(sunset) / sizeof(*sunset) },
        { "STORM", storm, sizeof(storm) / sizeof(*storm) }
    };
    const char *choice = getenv("PORT_FALL_CLOUDS");
    Source bridge;
    int selected = 0;
    if (choice && !strcmp(choice, "CLOU")) return 0;
    open_source(&bridge, "BRG1", 1);
    if (!bridge.stage || bridge.stage->layerCount < 2) {
        stage_close(bridge.stage);
        return 0;
    }
    if (choice) for (int i = 1; i < (int)(sizeof(presets) / sizeof(*presets)); i++)
        if (!strcmp(choice, presets[i].name)) selected = i;
    for (int i = 0; i < presets[selected].count; i++) bridge_pass(&bridge, &presets[selected].passes[i]);
    stage_close(bridge.stage);
    return 1;
}

/* The air that rushes past: thin lines, which only move because he does. */
static void make_streaks(void) {
    enum { KINDS = 4, LONG = 5, ROUND = 40 };
    static const float SCROLL = 1.7f, k_light[2][3] = { { 8, 10, 14 }, { 200, 220, 250 } };
    int first = row_when(AIR_BEGINS + 200, SCROLL), last = row_when(AIR_CALM + 500, SCROLL), high = last - first, x, y, i, j;
    int at = wide_layer(first, ROUND, high, 1240, SCROLL);
    U16 tiles[KINDS * LONG];
    Art a = new_art(KINDS * 16, LONG * 16);
    for (i = 0; i < KINDS; i++) for (x = i * 16 + 3 + i * 3, y = 0; y < a.h - i * 14; y++) {
        a.v[y * a.w + x] = sinf((float)y / (float)(a.h - i * 14) * 3.1416f) * (0.4f + 0.2f * (float)i);
        a.there[y * a.w + x] = 1;
    }
    art_tiles(&a, ramp(k_light, 2, 1), SEE_THROUGH, 1, tiles);
    drop_art(&a);
    s_stage->layers[at].kind = ADDED;
    for (i = 0; i < 16; i++) tint(at, i, 4 + i * 3, 4 + i * 3, 5 + i * 3);
    for (i = 0; i < high * ROUND / 45; i++) {
        int kind = roll(KINDS), end;
        x = roll(ROUND);
        y = roll(high - LONG);
        end = (y < high - y ? y : high - y) / 5;
        for (j = 0; j < LONG; j++) if (tiles[j * KINDS + kind]) put(at, x, y + j, tiles[j * KINDS + kind] | (end > 15 ? 15 : end) << 12);
    }
}

/* ---- Skullmonkey Gate ---- */

/* Gate's opening view is about 40 tiles down its map. Keep the same skyline
 * at touchdown, so the slowest layer is already visible through the clouds. */
int fall_way(int row16);
static int s_towers[3];                      /* the layers of its statues, the nearest first */
static void make_gate(Source *gate) {
    int i;
    for (i = 0; i < 3; i++) {
        const StageLayer *f = &gate->stage->layers[i];
        int top = f->t + 1 + ((HEIGHT - 15 - 40) * f->scrollY >> 16);
        int at = wide_layer(top, f->r, f->b, 410 + 40 * i, 1);
        StageLayer *l = &s_stage->layers[at];
        l->scrollX = f->scrollX;
        l->scrollY = f->scrollY;
        memcpy(l->colours, f->colours, sizeof(l->colours));
        for (int j = 0; j < f->r * f->b; j++) {
            int cell = gate->stage->cells[i][j];
            put(at, j % f->r, j / f->r, tile_from(gate, cell & 0xFFF) | (cell & 0xF000));
        }
    }
    /* The statues, and above them on the same layers the towers: a layer more is 23 KB of the console's memory. */
    for (i = 3; i <= 5; i++) {
        const StageLayer *f = &gate->stage->layers[i];
        Piece statue = { i, f->l, f->t, f->r, f->b };
        float scroll = (float)f->scrollY / ONE;
        int bottom = (DOWN * f->scrollY >> 20) + 15, top = row_when(STRUCTURE - 100, scroll) - 4;
        int at = wide_layer(top, 36, bottom - top, 680 - 30 * i, 1);
        s_stage->layers[at].scrollX = f->scrollX;
        s_stage->layers[at].scrollY = f->scrollY;
        memcpy(s_stage->layers[at].colours, f->colours, sizeof(f->colours));
        put_piece(gate, &statue, at, 13 + (i - 3) * 6, bottom - top - f->b);
        s_towers[i - 3] = at;
    }
}

/* ---- the Elevated Structure of Terror ------------------------------------------
 * Its towers hang in the air, from the clouds down to where the Gate's columns begin: small and in the haze far away,
 * larger further in front, its green slabs to stand on, and columns of the Gate that rush past before him. */
enum { TOWER_W = 11, TOWER_H = 28, SMALL_W = 6, SMALL_H = 14, COLUMN_W = 6, COLUMN_H = 8, BLOCKS = 3 };      /* a column is so many of one block */
/* Colours of a layer from `first`: `n` steps from the evening light under the clouds to the dark of the Gate. */
static void evening(int layer, int first, int n, const U8 *from, const U8 *to) {
    for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++)
        s_stage->layers[layer].colours[first + i][c] = (U8)(from[c] + (to[c] - from[c]) * i / (n - 1));
}
/* The disc's towers end in a straight line below, where its camera never looks. Here it does: they are broken off, so far down. */
static int broken_at(int x) {
    static const U8 k[] = { 13, 14, 12, 10, 9, 7, 6, 8, 11, 12, 14, 15, 13, 11, 8, 6, 4, 3, 5, 6, 9, 10, 12, 11, 9, 8, 10 };
    return k[x % (int)sizeof(k)];
}
static int broken(int tile, int column, int top) {         /* top: only a little, and above */
    Tile t;
    int x, y, none = 0;
    if (!tile || s_tiles[tile].small) return tile;
    t = s_tiles[tile];
    while (none < 255 && s_palettes[t.palette][none]) none++;
    for (x = 0; x < 16; x++) for (y = 0; y < 16; y++) if (top ? y < broken_at(column * 16 + x) / 4 : y >= broken_at(column * 16 + x)) t.px[y * 16 + x] = (U8)none;
    return add_tile(t.px, 0, t.palette, t.flags);
}
/* A tower whose middle he passes at y. */
static void tower(int layer, const U16 *tiles, int w, int h, int x, int y, int first, int n) {
    const StageLayer *l = &s_stage->layers[layer];
    int row = row_when(y, (float)l->scrollY / ONE) - h / 2 - l->t;
    int shade = first + (int)limit((float)(y - STRUCTURE) / (STRUCTURE_ENDS - STRUCTURE) * (float)n, 0, (float)(n - 1));
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) if (tiles[j * w + i]) put(layer, (x + i) % l->r, row + j, tiles[j * w + i] | shade << 12);
}
static void make_structure(Source *gate) {
    static const float haze[4][3] = { { 26, 20, 30 }, { 74, 50, 56 }, { 138, 96, 88 }, { 204, 158, 134 } };
    static const U8 far_from[3] = { 58, 56, 74 }, far_to[3] = { 14, 20, 20 }, mid_from[3] = { 92, 78, 86 }, mid_to[3] = { 24, 30, 26 };
    static const U8 near_from[3] = { 34, 27, 34 }, near_to[3] = { 20, 20, 18 }, slab_from[3] = { 104, 104, 108 }, slab_to[3] = { 64, 72, 60 };
    static const Piece slab = { 3, 43, 24, 15, 4 };
    static const struct { short x, y; } k_slabs[] = { { 5, 9420 }, { 21, 9980 }, { 4, 10540 }, { 20, 11080 } };
    enum { SHADES = 6, SLABS = 2 };         /* the ground has colours 2 and 3 left */
    static U16 whole[TOWER_W * TOWER_H], small[SMALL_W * SMALL_H], column[COLUMN_W * COLUMN_H], head[COLUMN_W];
    Source bridge;
    int i, x, y;
    open_source(&bridge, "BRG1", 2);
    if (!bridge.stage || bridge.stage->layerCount < 5) { stage_close(bridge.stage); return; }

    /* Half as large, for what is far away, in the colours of the haze. */
    {
        Art a = new_art(SMALL_W * 16, SMALL_H * 16);
        for (y = 0; y < a.h; y++) for (x = 0; x < a.w; x++) {
            float sum = 0;
            int n = 0, i, j;
            for (j = 0; j < 2; j++) for (i = 0; i < 2; i++) {
                int px = 31 * 16 + x * 2 + i, py = 10 * 16 + y * 2 + j;
                const StageLayer *f = &bridge.stage->layers[4], *b = &bridge.stage->layers[3];
                float v = light_at(&bridge, 4, px - f->l * 16, py - f->t * 16);
                if (v < 0) v = light_at(&bridge, 3, px - b->l * 16, py - b->t * 16);
                if (v >= 0 && px < (31 + TOWER_W) * 16) { sum += v; n++; }
            }
            if (n < 2 || y - (a.h - 24) >= broken_at(x)) continue;
            a.v[y * a.w + x] = limit(sum / (float)n * 1.35f, 0, 1);
            a.there[y * a.w + x] = 1;
        }
        art_tiles(&a, ramp(haze, 4, 0), SOLID, 0, small);
        drop_art(&a);
    }
    over(&bridge, 3, 4, 31, 10, TOWER_W, TOWER_H, whole);
    for (x = 0; x < TOWER_W; x++) {
        for (y = TOWER_H - 1; y > 0 && !whole[y * TOWER_W + x]; y--) { }
        if (y >= TOWER_H - 3) whole[y * TOWER_W + x] = (U16)broken(whole[y * TOWER_W + x], x, 0);
    }
    for (y = 0; y < COLUMN_H; y++) for (x = 0; x < COLUMN_W; x++) column[y * COLUMN_W + x] = (U16)tile_from(gate, cell_of(gate, 12, 96 + x, 39 + y) & 0xFFF);

    for (x = 0; x < COLUMN_W; x++) head[x] = (U16)broken(column[x], x, 1);

    evening(s_towers[2], 1, SHADES, far_from, far_to);
    evening(s_towers[1], 1, SHADES, far_from, far_to);
    evening(s_towers[0], 1, SHADES, mid_from, mid_to);
    {   /* In front of each other: layer 2 is the furthest. */
        static const short far_away[][2] = { { 5, 9300 }, { 24, 9750 }, { 13, 10350 }, { 29, 10900 }, { 4, 11300 } };
        static const short further[][2] = { { 16, 9500 }, { 1, 10050 }, { 25, 10600 }, { 10, 11200 } };
        static const short nearer[][2] = { { 19, 9640 }, { 2, 10320 }, { 21, 11050 } };
        for (i = 0; i < 5; i++) tower(s_towers[2], small, SMALL_W, SMALL_H, far_away[i][0], far_away[i][1], 1, SHADES);
        for (i = 0; i < 4; i++) tower(s_towers[1], small, SMALL_W, SMALL_H, further[i][0], further[i][1], 1, SHADES);
        for (i = 0; i < 3; i++) tower(s_towers[0], whole, TOWER_W, TOWER_H, nearer[i][0], nearer[i][1], 1, SHADES);
    }
    /* Slabs to rest on, in the layer of the ground. */
    for (i = 0; i < 4; i++) {
        int c, left = k_slabs[i].x, row = k_slabs[i].y / 16, shade = SLABS + (i > 1);
        place(&bridge, &slab, 0, left, row);
        for (y = 0; y < slab.h; y++) for (x = 0; x < slab.w; x++) {
            U16 *cell = &s_stage->cells[0][(row + y) * WIDTH + left + x];
            if (*cell) *cell = (U16)((*cell & 0xFFF) | shade << 12);
        }
        for (c = 0; c < 3; c++) s_stage->layers[0].colours[shade][c] = i > 1 ? slab_to[c] : slab_from[c];
    }
    /* Columns before him, to the right and to the left in turn. Who follows the clayballs sees them pass beside him:
     * the camera has him 120 pixels from the left. Between the slabs, not over them. */
    {
        static const short k_columns[] = { 9020, 9580, 10140, 10700, 11260 };
        float scroll = 1.35f;
        int top = row_when(STRUCTURE - 400, scroll), high = row_when(STRUCTURE_ENDS + 100, scroll) - top, n = 5;
        int at = wide_layer(top, 48, high, 1230, scroll);
        evening(at, 0, 8, near_from, near_to);
        for (i = 0; i < n; i++) {
            float camera = limit((float)fall_way(k_columns[i] + 140) - 120, 0, WIDTH * 16 - 320);
            int left = (int)floorf((camera * scroll + (i & 1 ? -40 : 262)) / 16), row = row_when(k_columns[i], scroll) - top;
            for (y = 0; y < COLUMN_H * BLOCKS; y++) for (x = 0; x < COLUMN_W; x++) if (column[y % COLUMN_H * COLUMN_W + x])
                put(at, (left + x + 48) % 48, row + y, (y ? column[y % COLUMN_H * COLUMN_W + x] : head[x]) | (i * 7 / 4) << 12);
        }
    }
    stage_close(bridge.stage);
}

enum { FLOOR_ROW = HEIGHT - 3 };
static void make_ground(Source *gate) {
    static const Piece paving = { 9, 10, 31, 27, 4 };
    static const Piece pillar = { 10, 56, 39, 12, 14 };      /* below that is what hangs from it */
    int at = new_layer(0, 0, WIDTH, HEIGHT, 950, 1), i;
    StageLayer *l = &s_stage->layers[at];
    l->limitTop = l->limitBottom = l->limitLeft = l->limitRight = 1;
    memcpy(l->colours, gate->stage->layers[9].colours, sizeof(l->colours));
    for (i = 0; i < WIDTH; i += paving.w) place(gate, &paving, at, i, FLOOR_ROW - 1);
    place(gate, &pillar, at, 1, FLOOR_ROW - 14);
    for (i = 0; i < HEIGHT; i++) {
        stage_set_kind(s_stage, 0, i, 0x65);
        stage_set_kind(s_stage, WIDTH - 1, i, 0x65);
    }
}

/* ---- the way down ------------------------------------------------------------
 * What he lands on is of the Gate's stones, adrift in space: blocks beside each other, and below them what still
 * hangs on. `look`: which of the three shapes, and of the three colours. */
typedef struct Moon { short middle, row, look; } Moon;
static const Moon k_moons[] = {
    /* To the left and to the right of the middle in turn, each a little over it: he lands on all of them. */
    { 15, 44, 0 }, { 26, 72, 1 }, { 14, 100, 2 }, { 27, 128, 0 }, { 15, 158, 1 },
    { 31, 190, 2 }, { 9, 194, 0 }, { 20, 238, 1 },
    { 13, 470, 1 }                          /* stuck in the clouds */
};
enum { MOONS = sizeof(k_moons) / sizeof(k_moons[0]), MOON_AIR = 7, MOON_CLOUD = 8 };

/* The kind of ground that is most like these heights, 0 to 16 above the lower edge of the tile. */
static int kind_like(const int *high) {
    int port_editor_slope(int kind, int x);
    int k, x, best = 0, least = 60;
    for (k = 2; k <= 57; k++) {
        int off = 0;
        for (x = 0; x < 16; x++) off += abs(port_editor_slope(k, x) - (high[x] < 0 ? 0 : high[x] > 16 ? 16 : high[x]));
        if (off < least) { least = off; best = k; }
    }
    return best;
}
/* A tile without the shadow that is painted beside the stone: there is nothing behind it here. */
static int bare(Source *s, int n, int high) {      /* high: and without what is below so many lines */
    static U16 made[4096];
    const Stage *g = s->stage;
    if (n < 1 || n > g->header.bigTiles) return tile_from(s, n);
    if (!made[n]) {
        const U8 *from = (const U8 *)stage_asset(g->tileFile, 300, 0) + (n - 1) * 256;
        int palette = palette_from(s, ((const U8 *)stage_asset(g->tileFile, 301, 0))[n - 1]), i, none = 0;
        U8 px[256];
        while (none < 255 && s_palettes[palette][none]) none++;
        for (i = 0; i < 256; i++) {
            U16 c = s_palettes[palette][from[i]];
            px[i] = (U8)(i / 16 >= high || (c & 31) + (c >> 5 & 31) + (c >> 10 & 31) < 14 ? none : from[i]);
        }
        made[n] = (U16)add_tile(px, 0, palette, 0);
    }
    return made[n];
}
static void make_small_moons(Source *gate) {
    /* Pieces of PHRO, stage 1, and where they go: from the left end, and rows below the top. */
    typedef struct Part { Piece from; short x, y; } Part;
    static const Part k_shapes[3][5] = {
        { { { 10, 128, 37, 5, 3 }, 0, 0 }, { { 10, 112, 37, 8, 3 }, 5, 0 }, { { 10, 113, 40, 6, 6 }, 6, 3 } },
        { { { 9, 127, 30, 10, 3 }, 0, 0 }, { { 9, 128, 33, 6, 3 }, 2, 3 }, { { 10, 144, 34, 6, 4 }, 2, 6 } },
        { { { 10, 162, 37, 5, 3 }, 0, 0 }, { { 9, 127, 30, 5, 3 }, 5, 0 }, { { 10, 113, 40, 6, 6 }, 2, 3 } }
    };
    static const short k_wide[3] = { 13, 10, 10 };
    /* The clay is red. This makes it as grey, as sandy and as blue as moons are. */
    static const U8 looks[3][3] = { { 74, 112, 130 }, { 78, 108, 116 }, { 64, 110, 148 } };
    enum { OWN = 4 };                       /* the first colours are the ground's, and the player's */
    int at = 0, i, k, r, c, x, flat[16];    /* in the layer of the ground: another of this height is 60 KB of the console's memory */
    for (x = 0; x < 16; x++) flat[x] = 14;
    /* The ground has its colours 0 and 7. */
    for (i = 0; i < WIDTH * HEIGHT; i++) if (s_stage->cells[at][i] >> 12 == 7) s_stage->cells[at][i] = (U16)((s_stage->cells[at][i] & 0xFFF) | 1 << 12);
    memcpy(s_stage->layers[at].colours[1], s_stage->layers[at].colours[7], 3);
    /* Lit from above: darker further down, and bluer. */
    for (i = 0; i < 3; i++) for (c = 0; c < 4; c++) {
        static const U8 dark[4] = { 128, 100, 74, 52 };
        tint(at, OWN + i * 4 + c, looks[i][0] * dark[c] / 128, looks[i][1] * dark[c] / 128, looks[i][2] * dark[c] / 128 + c * 3);
    }
    for (i = 0; i < MOONS; i++) {
        const Moon *m = &k_moons[i];
        int left = m->middle - k_wide[m->look] / 2;
        for (k = 0; k < 5 && k_shapes[m->look][k].from.w; k++) {
            const Part *p = &k_shapes[m->look][k];
            for (r = 0; r < p->from.h; r++) for (c = 0; c < p->from.w; c++) {
                int n = cell_of(gate, p->from.from, p->from.x + c, p->from.y + r) & 0xFFF;
                if (n) put(at, left + p->x + c, m->row + p->y + r, bare(gate, n, p->from.h == 3 && r == 2 ? (p->from.from == 9 ? 11 : 14) : 16) | (OWN + m->look * 4 + p->y / 3) << 12);      /* each stone is of one shade */
            }
        }
        for (c = 0; c < k_wide[m->look]; c++) stage_set_kind(s_stage, left + c, m->row, kind_like(flat));
    }
}

/* Where the clayballs lead: column and row. The gaps in the mines, and what else can be
 * touched, go by it, and so does the pilot of tools/check_fall.py. */
typedef struct Node { short row, column; } Node;
enum { GATE = 285, GATES = 6, GATE_STEP = 30, GAP = 5 };
static const Node k_way[] = {
    { 20, 19 }, { 44, 17 }, { 58, 24 }, { 72, 25 }, { 86, 18 }, { 100, 16 }, { 114, 23 }, { 128, 25 }, { 143, 18 }, { 158, 12 },
    { 172, 23 }, { 190, 20 }, { 226, 19 }, { 238, 17 }, { 262, 26 }, { 285, 25 }, { 315, 14 }, { 345, 24 }, { 375, 13 }, { 405, 22 },
    { 435, 14 }, { 466, 11 },
    { 490, 21 }, { 520, 28 }, { 550, 17 }, { 580, 11 }, { 610, 22 }, { 640, 29 }, { 670, 18 }, { 700, 12 }, { 730, 20 }, { 770, 28 }
};
enum { NODES = sizeof(k_way) / sizeof(k_way[0]) };
int fall_way(int row16) {                   /* both in pixels */
    int i;
    for (i = 1; i < NODES - 1 && k_way[i].row * 16 < row16; i++) { }
    {
        const Node *a = &k_way[i - 1], *b = &k_way[i];
        float t = limit((float)(row16 - a->row * 16) / (float)((b->row - a->row) * 16), 0, 1);
        t = t * t * (3 - 2 * t);
        return (int)((a->column + (b->column - a->column) * t) * 16) + 8;
    }
}
static void grouped(int type, int layer, int x, int y, int group) {
    thing(type, layer, x, y);
    s_stage->objects[s_stage->objectCount - 1].group = group;
}
/* Something that comes by itself: fall_things.cc. */
static void comes(int row, int what) { grouped(FALL_THING, 1, WIDTH * 8, row * 16, what); }
/* A flyer has to be there as soon as any of its way is seen. */
static void flies(int type, int x, int y, int way, int w, int h) {
    StageObject *o;
    grouped(type, 1, x, y, way);
    o = &s_stage->objects[s_stage->objectCount - 1];
    o->r = (short)(x + w + 32);
    o->t = (short)(y - h - 32);
    o->b = (short)(y + h + 32);
}

/* Can he get there? Not in a stone, and not right below something that he has to walk off first. */
static int in_reach(int x, int row) {
    int r, c, column = x / 16;
    for (r = row + 1; r >= row - 12 && r >= 0; r--) for (c = column - 1; c <= column + 1; c++)
        if (c > 0 && c < WIDTH - 1 && s_stage->cells[0][r * WIDTH + c]) return 0;
    return 1;
}
static void make_things(void) {
    static const struct MapPath paths[] = {       /* the shapes of maps.h: side to side, a circle, an eight */
        { 0, 160, 0, 4, 0, { { 0 } } }, { 2, 130, 90, 5, 0, { { 0 } } }, { 3, 200, 70, 5, 0, { { 0 } } }
    };
    enum { ACROSS = 1, CIRCLE, EIGHT };
    /* Each falls 12 rows or so further on, in the middle of a swing: who follows the clayballs is out of its
     * way by then, and who stays where he is is not. Later there are two. */
    static const short k_strikes[] = { 498, 528, 558, 580, 588, 618, 640, 648, 670, 678 };
    int i, k;
    ways(paths, 3);
    s_stage->header.startX = 20;
    s_stage->header.startY = 8;

    /* The moons. He drifts, and each one is within reach of the last. */
    thing(26, 1, 28 * 16, 72 * 16 + 12);
    thing(26, 1, 29 * 16, 128 * 16 + 12);
    /* And on two slabs of the Structure. */
    thing(26, 1, 26 * 16, 623 * 16 + 4);
    thing(26, 1, 26 * 16, 692 * 16 + 4);
    if (fall_has_mines) {
        static const U8 k_loose[][2] = { { 5, 78 }, { 36, 92 }, { 4, 116 }, { 35, 148 }, { 29, 174 }, { 5, 178 }, { 12, 214 }, { 28, 214 }, { 36, 232 }, { 5, 232 } };
        for (i = 0; i < (int)(sizeof(k_loose) / sizeof(k_loose[0])); i++) thing(25, 3, k_loose[i][0] * 16, k_loose[i][1] * 16);
    }
    if (fall_has_flyers) {
        flies(23, 14 * 16, 90 * 16, ACROSS, 160, 0);
        flies(23, 17 * 16, 116 * 16, ACROSS, 160, 0);
        flies(23, 31 * 16, 212 * 16, CIRCLE, 130, 90);
    }
    comes(92, FALL_COMET_RIGHT);
    comes(150, FALL_COMET_LEFT);
    comes(204, FALL_COMET_RIGHT);
    /* The birds sit where he comes down; the way goes on at the other side. */
    thing(10, 2, 12 * 16, 158 * 16 - 14);
    thing(10, 2, 17 * 16, 238 * 16 - 14);
    thing(8, 2, 24 * 16 + 8, 238 * 16 - 12);

    /* The shaft: a row of mines, one gap. Between them bombers cross, and later comets. */
    if (fall_has_mines) for (i = 0; i < GATES; i++) {
        int row = GATE + i * GATE_STEP, gap = fall_way(row * 16);
        for (k = 24; k < WIDTH * 16; k += 48) if (abs(k - gap) > GAP * 16) thing(25, 3, k, row * 16 + (k / 48 & 1) * 10);
    }
    comes(300, FALL_BOMBER_RIGHT);
    comes(331, FALL_BOMBER_LEFT);
    comes(360, FALL_COMET_RIGHT);
    comes(391, FALL_BOMBER_RIGHT);
    comes(420, FALL_COMET_LEFT);
    comes(449, FALL_BOMBER_LEFT);
    thing(10, 2, 10 * 16, 470 * 16 - 14);
    thing(8, 2, 17 * 16 + 8, 470 * 16 - 8);

    /* The clouds: lightning at the column he is in, wind, and skulls to bounce off. */
    for (i = 0; i < (int)(sizeof(k_strikes) / sizeof(k_strikes[0])); i++) comes(k_strikes[i], FALL_LIGHTNING);
    comes(560, FALL_WIND_LEFT);
    comes(646, FALL_WIND_RIGHT);
    if (fall_has_flyers) {
        flies(23, 6 * 16, 536 * 16, EIGHT, 200, 70);
        flies(23, 14 * 16, 640 * 16, ACROSS, 160, 0);
        flies(23, 8 * 16, 662 * 16, CIRCLE, 130, 90);
        flies(23, 22 * 16, 690 * 16, EIGHT, 200, 70);
    }

    /* Clayballs show the way, in runs of five. */
    for (i = 24; i < 760; i += 4) if (i / 4 % 8 < 5 && !(i > 232 && i < 250) && !(i > 462 && i < 482)
            && in_reach(fall_way(i * 16), i)) thing(2, 2, fall_way(i * 16), i * 16);
    for (i = 0; i < 7; i++) thing(2, 2, 15 * 16 - 60 + i * 20, 44 * 16 - 20 - (9 - (i - 3) * (i - 3)));
    bow(3, FLOOR_ROW - 15, 5, 12);
    bow(16, FLOOR_ROW - 1, 5, 14);
    thing(10, 2, 30 * 16, FLOOR_ROW * 16 - 14);           /* the flag */
    thing(3, 2, 23 * 16, FLOOR_ROW * 16 - 8);
    thing(9, 2, 7 * 16, (FLOOR_ROW - 18) * 16);
}

/* Sprite lists can be much longer than the 64-entry stage asset tables. */
static int borrow(Item *item, const Stage *stage, U32 id) {
    int k;
    if (!stage) return 0;
    for (k = 0; k < 2; k++) {
        U32 length, count, i;
        const U8 *list = stage_asset(k ? stage->levelFile : stage->mapFile, 600, &length);
        if (!list || length < 4) continue;
        memcpy(&count, list, 4);
        for (i = 0; i < count && i < (length - 4) / 12; i++) {
            U32 e[3];
            memcpy(e, list + 4 + i * 12, 12);
            if (e[0] != id || e[2] > length || e[1] > length - e[2]) continue;
            *item = (Item){ id, list + e[2], e[1] };
            return 1;
        }
    }
    return 0;
}

static int has_sprite(const U8 *file, U32 id) {
    const U8 *list = stage_asset(file, 600, 0);
    U32 count, i, e;
    if (!list) return 0;
    for (memcpy(&count, list, 4), i = 0; i < count; i++) if (memcpy(&e, list + 4 + i * 12, 4), e == id) return 1;
    return 0;
}

/* ---- what is heard: game/fall_air.cc and game/fall_things.cc play it ---- */
static void make_sounds(const Source *weed, const Source *soar, const Source *run, const Source *evil, const Source *gate) {
    static Source castle, temple, rain, bridge, science, park, globe;
    open_source(&castle, "CSTL", 1);
    open_source(&temple, "TMPL", 2);
    open_source(&rain, "WEED", 2);
    open_source(&bridge, "BRG1", 1);
    open_source(&science, "SCIE", 4);
    open_source(&park, "GLID", 1);
    open_source(&globe, "PHRO", 2);
    const struct { const Source *from; U32 id; int volume; } k[] = {
        { &globe, FX_AMBIENT_GLOBE, 0x3FFF }, { soar, FX_AMBIENT_TORCH, 0x3FFF }, { &park, FX_AMBIENT_THERMAL, 0x3FFF }, { &rain, FX_AMBIENT_RAINSTORM, 0x3FFF },
        { &bridge, FX_AMBIENT_WIND, 0x3FFF }, { &science, FX_AMBIENT_LIGHTNING, 0x3FFF }, { &temple, FX_OBJECT_MONKEY_SPARK, 0x2400 },
        { &castle, FX_OBJECT_FIREBALL, 0x3000 }, { &castle, FX_OBJECT_FIREBALL_SCREAM, 0x1200 }, { run, FX_SKULL_BOMBER_FLY, 0x2800 }, { &science, FX_SKULL_SCREAM_01, 0x2000 },
        { evil, FX_SHUTTLE_HOLOGRAM_ON, 0x1800 }, { evil, FX_SHUTTLE_HOLOGRAM_OFF, 0x1800 },
        { gate, FX_KLAY_FOOTSTEP_LEFT_ECHO, -1 }, { gate, FX_KLAY_FOOTSTEP_RIGHT_ECHO, -1 }, { gate, FX_KLAY_FOOTSTEP_QUIET_ECHO, -1 }, { gate, FX_KLAY_RUN_FAST_ECHO, -1 }, { gate, FX_KLAY_LAND_ECHO, -1 }
    };
    int i;
    all_sounds(weed->stage);                /* flags 0 below: never by chance, so a run stays the same */
    for (i = 0; i < (int)(sizeof(k) / sizeof(k[0])); i++)
        if (!sound_from(k[i].from->stage, k[i].id, k[i].volume, k[i].volume < 0 ? -1 : 0)) port_log("free fall: no sound %08x", k[i].id);
}

/* ---- all of it ---- */

static int make(void) {
    static int tried;
    static Source weed, soar, clouds, gate;
    if (tried) return s_mapFile != 0;
    tried = 1;
    open_source(&weed, "WEED", 1);
    open_source(&soar, "SOAR", 2);
    open_source(&clouds, "CLOU", 1);
    open_source(&gate, "PHRO", 1);
    if (weed.stage && soar.stage && clouds.stage && gate.stage && gate.stage->layerCount > 11 && soar.stage->layerCount > 2 && clouds.stage->layerCount > 9) {
        /* The host's level file has those of the player, debris and landing. The console has no room for more
         * than is used: about 200 KB beside a map of this size. */
        const U8 *lists[1];
        Source head, finn, evil, run, temple;
        Item extras[64];
        int count = 0;
        open_source(&head, "HEAD", 1);
        open_source(&temple, "TMPL", 1);
        open_source(&finn, "FINN", 1);
        open_source(&evil, "EVIL", 1);
        fall_has_fire = borrow(extras + count, head.stage, SPR_PROJECTILE_FIRE_SHOT_1);
        count += fall_has_fire;
        fall_has_mines = borrow(extras + count, finn.stage, SPR_MINE);
        count += fall_has_mines;
        fall_has_birds = borrow(extras + count, soar.stage, SPR_SMALL_BIRD_FLY_01);
        count += fall_has_birds;
        open_source(&run, "RUNN", 1);
        fall_has_skulls = borrow(extras + count, clouds.stage, SPR_SKULL_NORM_FLY_2);
        count += fall_has_skulls;
        fall_has_bombers = borrow(extras + count, run.stage, SPR_SKULL_DRIVEY_RUN_BOMBER);
        count += fall_has_bombers;
        {   /* What he can bounce off. */
            static const U32 k_flyer[] = { SPR_SKULL_FLY, SPR_SKULL_FLY_TURN };
            static const U32 k_walker[] = { SPR_SKULL_NORM_RUN_2, SPR_SKULL_NORM_IDLE_02, SPR_SKULL_NORM_IDLE_TURN_02, SPR_SKULL_NORM_IDLE_BLINK_02, SPR_SKULL_NORM_IDLE_BOB_02 };
            int k;
            fall_has_flyers = borrow(extras + count, soar.stage, k_flyer[0]) && borrow(extras + count + 1, soar.stage, k_flyer[1]);
            if (fall_has_flyers) count += 2;
            for (k = 0; k < 5; k++) count += borrow(extras + count, soar.stage, k_walker[k]);
        }
        fall_has_projector = borrow(extras + count, evil.stage, FALL_SHUTTLE)
                          && borrow(extras + count + 1, evil.stage, SPR_ELECTRO_BEAM_LARGE);
        if (fall_has_projector) count += 2;
        /* Keep the host's three-quarter scale so the camera can follow re-entry. */
        begin(&weed, "FALL", "Free Fall", WIDTH, HEIGHT);
        memcpy(s_stage->header.back, gate.stage->header.back, sizeof(s_stage->header.back));
        make_ground(&gate);
        make_sky();
        make_stars(weed.stage);
        make_moon(&soar);
        make_small_moons(&gate);
        if (!use_bridge_clouds()) {
            make_clouds(&clouds);
            make_streaks();
        }
        stage_close(temple.stage);
        make_gate(&gate);
        make_structure(&gate);
        make_things();
        make_sounds(&weed, &soar, &run, &evil, &gate);
        port_log("free fall: %d tiles in %d of %d cells, %d palettes, %d layers", s_tileCount, s_cells, MOST_CELLS, s_paletteCount, s_stage->layerCount);
        {   /* And what its things look like. */
            const Stage *from[] = { weed.stage, gate.stage, soar.stage, clouds.stage };
            /* Those that the table does not know, as it has what each thing shows first. */
            static const U32 k_later[] = { SPR_OBJECT_FLAG_UNCHECKED, SPR_OBJECT_FLAG_CHECKED, SPR_OBJECT_FLAG_CHECK_ONCE, SPR_OBJECT_FLAG_CHECK_AGAIN, SPR_SMALL_EXPLODE_01,
                                           SPR_SKULL_EXPLODE_PIECE_02, SPR_SKULL_EXPLODE_PIECE_03, SPR_SKULL_EXPLODE_PIECE_04,
                                           SPR_SHUTTLE_EXPLODE_PIECE_01, SPR_SHUTTLE_EXPLODE_PIECE_02, SPR_SHUTTLE_EXPLODE_PIECE_04, SPR_KLAY_IDLE_LOOK_BACK, SPR_KLAY_IDLE_SWITCH_HEAD_ARM };
            int i, k, j;
            for (i = 0; i < (int)(sizeof(k_later) / sizeof(k_later[0])); i++) {
                Item own;
                for (j = 0; j < count && extras[j].number != k_later[i]; j++) { }
                if (j < count || has_sprite(weed.stage->levelFile, k_later[i])) continue;
                for (j = 0; j < 4; j++) if (borrow(&own, from[j], k_later[i])) { extras[count++] = own; break; }
                if (j == 4) port_log("free fall: no stage has sprite %08x", k_later[i]);
            }
            for (i = 0; i < s_stage->objectCount; i++) for (k = 0; k < g_objectSpriteCount; k++) {
                const ObjectSprite *o = &g_objectSprites[k];
                Item own;
                if (o->type != s_stage->objects[i].type || o->layer != (s_stage->objects[i].layer & 15) || has_sprite(weed.stage->levelFile, o->sprite)) continue;
                for (j = 0; j < count && extras[j].number != o->sprite; j++) { }
                if (j < count || count == 64) continue;
                for (j = 0; j < 4; j++) if (borrow(&own, from[j], o->sprite)) { extras[count++] = own; break; }
                if (j == 4) port_log("free fall: thing %d has no sprite %08x", o->type, o->sprite);
            }
        }
        lists[0] = pack(extras, count, NULL);
        finish(&weed, lists, 1);
        port_lend_back((void *)lists[0]);
        stage_close(head.stage);
        stage_close(finn.stage);
        stage_close(evil.stage);
        stage_close(run.stage);
    }
    stage_close(weed.stage);
    stage_close(soar.stage);
    stage_close(clouds.stage);
    stage_close(gate.stage);
    return s_mapFile != 0;
}

static const OwnData *fall_data(void) { return make() ? &s_data : 0; }
static Stage *open_fall(void) { return make() ? open_made() : 0; }
__attribute__((constructor)) static void known(void) {
    static const OwnStage k_fall = { FALL_LEVEL, 13, "FALL", "Free Fall", 18, 1, fall_data, open_fall, fall_begun };
    own_stage_add(&k_fall);
}
