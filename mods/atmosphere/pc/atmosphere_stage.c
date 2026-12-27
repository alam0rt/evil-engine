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
#include "flight_suit.inc"
#include "port_runtime.h"
#include "../../../src/cxx/asset_names.hh"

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
    static const float SCROLL = 0.125f;
    const float (*const k[3])[3] = { k_space, k_edge, k_night };
    int rows = rows_of(SCROLL), ends[4], part, at = wide_layer(0, 32, rows, 40, SCROLL);
    tint(at, 1, 64, 62, 64);
    ends[0] = 0;
    ends[1] = row_when(AIR_BEGINS, SCROLL) + 4;
    ends[2] = row_when(CLOUDS + 300, SCROLL) + 4;
    /* Below the haze expose the exact PHRO background colour. */
    ends[3] = row_when(AIR_CALM, SCROLL);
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

/* A curved band of luminous dust behind the stars. The noise and the curve
 * both wrap horizontally, including when more sky is visible in wide view. */
static void make_dust(void) {
    enum { W = 20, H = 18 };
    static const float colours[5][3] = {
        { 0, 0, 4 }, { 12, 9, 35 }, { 50, 23, 72 }, { 31, 81, 125 }, { 111, 192, 203 }
    };
    Art a = new_art(W * 16, H * 16);
    U16 tiles[W * H];
    int x, y, at = wide_layer(0, W, H, 50, .095f);
    for (y = 0; y < a.h; y++) for (x = 0; x < a.w; x++) {
        float u = (float)x / a.w, v = (float)y / a.h;
        float strand = clouds(u, v, 5, 4, 103);
        float warp = v + (strand - .5f) * .27f;
        float d = warp - .43f - .26f * cosf(u * 6.283185f);
        float mist = clouds(u, warp, 9, 11, 239);
        float light = expf(-d * d * 28) * (.26f + mist * .72f);
        float fold = expf(-d * d * 570) * limit((strand - .28f) * 1.8f, 0, 1);
        a.v[y * a.w + x] = (light * mist + fold) * limit((1 - v) * 6, 0, 1);
        a.there[y * a.w + x] = 1;
    }
    art_tiles(&a, ramp(colours, 5, 1), SEE_THROUGH, 1, tiles);
    drop_art(&a);
    put_art(at, 0, 0, tiles, W, H);
    s_stage->layers[at].kind = ADDED;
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
        put(at, 22 + x, rows - 1 - y, upside_down(soar, cell & 0xFFF, flipped) | (cell & 0xF000));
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
        { 0, 9, 0, 0, 150, .28f, {75,75,87}, {30,30,42} },
        { 1, 8, 0, 0, 250, .56f, {108,108,120}, {33,33,45} }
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
    for (i = 3; i <= 5; i++) {
        const StageLayer *f = &gate->stage->layers[i];
        Piece statue = { i, f->l, f->t, f->r, f->b };
        int top = (DOWN * f->scrollY >> 20) + 15 - f->b;
        int at = wide_layer(top, 36, f->b, 680 - 30 * i, 1);
        s_stage->layers[at].scrollX = f->scrollX;
        s_stage->layers[at].scrollY = f->scrollY;
        memcpy(s_stage->layers[at].colours, f->colours, sizeof(f->colours));
        put_piece(gate, &statue, at, 22 + (i - 3) * 6, 0);
    }
}

enum { FLOOR_ROW = HEIGHT - 3 };
static void make_ground(Source *gate) {
    static const Piece paving = { 9, 10, 31, 27, 4 };
    static const Piece pillar = { 10, 56, 39, 12, 17 };
    int at = new_layer(0, 0, WIDTH, HEIGHT, 950, 1), i;
    StageLayer *l = &s_stage->layers[at];
    l->limitTop = l->limitBottom = l->limitLeft = l->limitRight = 1;
    memcpy(l->colours, gate->stage->layers[9].colours, sizeof(l->colours));
    for (i = 0; i < WIDTH; i += paving.w) place(gate, &paving, at, i, FLOOR_ROW - 1);
    place(gate, &pillar, at, 10, FLOOR_ROW - 14);
    place(gate, &pillar, at, 68, FLOOR_ROW - 14);
    for (i = 0; i < HEIGHT; i++) {
        stage_set_kind(s_stage, 0, i, 0x65);
        stage_set_kind(s_stage, WIDTH - 1, i, 0x65);
    }
}

static void make_things(void) {
    int row, i;
    s_stage->header.startX = 45;
    s_stage->header.startY = 8;
    /* Start within reach while he drifts. Each arc leads into the next one. */
    for (row = 36; row < HEIGHT - 72; row += 60) for (i = 0; i < 9; i++) {
        float t = (float)(row + i * 4), wide = 2 + t / 40;
        thing(2, 2, 45 * 16 + (int)(sinf((t - 36) * 3.141593f / 60) * wide * 16), (row + i * 4) * 16);
    }
    bow(12, FLOOR_ROW - 15, 5, 12);
    bow(70, FLOOR_ROW - 15, 5, 12);
    bow(26, FLOOR_ROW - 1, 5, 14);
    bow(58, FLOOR_ROW - 1, 5, 14);
    thing(10, 2, 54 * 16, FLOOR_ROW * 16 - 32);           /* the flag */
    thing(3, 2, 34 * 16, FLOOR_ROW * 16 - 8);
    thing(9, 2, 75 * 16, (FLOOR_ROW - 18) * 16);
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
        /* Keep the host sprites for the player, debris and landing effects. */
        const U8 *lists[6] = { NULL, stage_asset(weed.stage->mapFile, 600, 0), stage_asset(weed.stage->levelFile, 600, 0),
                               stage_asset(gate.stage->mapFile, 600, 0), stage_asset(gate.stage->levelFile, 600, 0) };
        Source head, finn, evil, run, temple;
        Item extras[8];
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
        fall_has_projector = borrow(extras + count, evil.stage, FALL_SHUTTLE)
                          && borrow(extras + count + 1, evil.stage, SPR_ELECTRO_BEAM_LARGE);
        if (fall_has_projector) count += 2;
        Item suit = { FALL_SUIT, flight_suit, sizeof(flight_suit) };
        lists[0] = pack(&suit, 1, NULL);
        lists[5] = pack(extras, count, NULL);
        stage_close(head.stage);
        stage_close(finn.stage);
        stage_close(evil.stage);
        stage_close(run.stage);
        /* Keep the host's three-quarter scale so the camera can follow re-entry. */
        begin(&weed, "FALL", "Free Fall", WIDTH, HEIGHT);
        memcpy(s_stage->header.back, gate.stage->header.back, sizeof(s_stage->header.back));
        make_ground(&gate);
        make_sky();
        make_dust();
        make_stars(weed.stage);
        make_moon(&soar);
        if (!use_bridge_clouds()) {
            make_clouds(&clouds);
            make_streaks();
        }
        stage_close(temple.stage);
        make_gate(&gate);
        make_things();
        port_log("free fall: %d tiles in %d of %d cells, %d palettes, %d layers", s_tileCount, s_cells, MOST_CELLS, s_paletteCount, s_stage->layerCount);
        finish(&weed, lists, 6);
        port_lend_back((void *)lists[0]);
        port_lend_back((void *)lists[5]);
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
