/* All motion comes from the camera and the game clock. No particle simulation
 * or random numbers, and no extra work on individual sprites. */
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

enum { CLOUDS, MIST, DUST, SNOW, EMBERS, POLLEN, SPECKS = 48 };
struct Weather {
    u8 level, stage, effect, r, g, b;
};
static const Weather weather[] = {
    { 18, 1, CLOUDS, 46, 58, 66 },
    { 3, 1, MIST, 25, 21, 11 },
    { 3, 2, MIST, 22, 12, 31 },
    { 3, 3, MIST, 18, 16, 14 },
    { 3, 4, MIST, 19, 17, 8 },
    { 20, 0, MIST, 42, 13, 11 },
    { 11, 5, POLLEN, 130, 74, 38 },
    { 11, 6, POLLEN, 108, 114, 56 },
    { 11, 0, POLLEN, 110, 102, 45 },
    { 7, 3, SNOW, 170, 190, 215 },
    { 6, 0, EMBERS, 190, 64, 12 },
    { 19, 0, DUST, 58, 72, 83 },
    { 25, 0, DUST, 92, 77, 52 },
};
int vapourOff;
static const Weather *air;
static void *strips[2];

extern "C" void vapour_stage(int level, int stage) {
    strips[0] = strips[1] = 0;
    air = 0;
    for (int i = 0; i < sizeof(weather) / sizeof(weather[0]); ++i)
        if (level == weather[i].level && (!weather[i].stage || weather[i].stage == stage)) air = weather + i;
}

extern "C" void vapour_layer(int i, void *grid, int) { strips[i] = grid; }
extern "C" int vapour_hides(void *grid) { return grid == strips[0] || grid == strips[1]; }

extern "C" int vapour_depth(void *world) {
    GameState *g = g_pGameState;
    if (vapourOff || !air || !g || g != world || g->demo || g->deathShown || !g->level.tileHeader) return 0;
    return air->effect == CLOUDS ? 800 : 1040;
}

/* Eight columns share their edges. Two rows fade out above the floor. */
static void Mist(unsigned time, int x, void *ot) {
    if (SCREEN->frame->quadsShaded.used > 100 - 16) return;
    int bottom = SCREEN->h;
    int left = 0;
    for (int i = 0; i <= 8; ++i) {
        int phase = (time + x + i * 53) & 255;
        int right = 96 + ((phase * (256 - phase)) >> 7);
        if (i) for (int row = 0; row < 2; ++row) {
            PolyG4 *p = SCREEN->NewShadedQuad();
            setlen(p, 8);
            p->code = 0x3A;
            p->x0 = p->x2 = (i - 1) * 40;
            p->x1 = p->x3 = i * 40;
            p->y0 = p->y1 = bottom - 80 + row * 40;
            p->y2 = p->y3 = p->y0 + 40;
#define TINT(n, v) p->r##n = air->r * (v) >> 8; p->g##n = air->g * (v) >> 8; p->b##n = air->b * (v) >> 8
            TINT(0, row * left / 2);
            TINT(1, row * right / 2);
            TINT(2, row ? left : left / 2);
            TINT(3, row ? right : right / 2);
#undef TINT
            AddPrim(ot, p);
        }
        left = right;
    }
}

/* A warm halo over the garden, lower and redder in the last parts. */
static void Glow(void *ot) {
    if (SCREEN->frame->quadsShaded.used > 100 - 16) return;
    int stage = g_pGameState->level.Stage();
    int top = stage * 16 - 56;
    static const u8 falloff[5][5] = {
        { 0, 0, 0, 0, 0 }, { 0, 6, 16, 6, 0 }, { 0, 16, 48, 16, 0 },
        { 0, 6, 16, 6, 0 }, { 0, 0, 0, 0, 0 }
    };
    for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) {
        PolyG4 *p = SCREEN->NewShadedQuad();
        setlen(p, 8);
        p->code = 0x3A;
        p->x0 = p->x2 = 160 + i * 32;
        p->x1 = p->x3 = p->x0 + 32;
        p->y0 = p->y1 = top + j * 32;
        p->y2 = p->y3 = p->y0 + 32;
#define LIGHT(n, v) p->r##n = v; p->g##n = (v) * (9 - stage) >> 3; p->b##n = (v) >> 2
        LIGHT(0, falloff[j][i]);
        LIGHT(1, falloff[j][i + 1]);
        LIGHT(2, falloff[j + 1][i]);
        LIGHT(3, falloff[j + 1][i + 1]);
#undef LIGHT
        AddPrim(ot, p);
    }
}

static void Grains(unsigned time, int x, int y, void *ot, int buffer) {
    static TilePrim grains[2][SPECKS];
    for (unsigned i = 0; i < SPECKS; ++i) {
        unsigned seed = (i + 1) * 2654435769U;
        seed ^= seed >> 16;
        seed *= 2246822519U;
        unsigned t = time * (2 + (i & 3));
        int dx = (air->effect == SNOW ? t : t >> 2);
        int dy = air->effect == SNOW ? t : air->effect == EMBERS ? -t : t >> 3;
        int left = (int)(((seed & 511) + dx / 4 - x) & 511) - 2;
        if (left >= 320 || left + 1 + (int)(i & 1) <= 0) continue;
        TilePrim *p = &grains[buffer][i];
        setlen(p, 3);
        p->code = 0x62;
        p->x0 = left;
        p->y0 = (((seed >> 22) + dy / 4 - y) & 255);
        p->w = p->h = 1 + (i & 1);
        p->r0 = air->r; p->g0 = air->g; p->b0 = air->b;
        AddPrim(ot, p);
    }
}

extern "C" void vapour_draw() {
    static DrMode mode[2];
    GameState *g = g_pGameState;
    void *ot = SCREEN->frame->ot;
    int buffer = SCREEN->buffer;
    if (air->effect == CLOUDS) {
        static VapourField field;
        static const VapourPlace soar = { 18, 1 };
        field.place = &soar;
        field.x = g->camX;
        field.y = g->camY;
        field.time = g->frame;
        field.clock = field.time << 8;
        field.r = air->r; field.g = air->g; field.b = air->b;
        field.count = 0;
        if (g->player) {
            Puff *wake = field.puffs;
            wake->x = g->player->WorldX() - g->camX;
            wake->y = g->player->WorldY() - g->camY - 16;
            field.count = 1;
        }
        vapour_grid(&field, ot, buffer);
        return;
    }
    if (air->effect == MIST) Mist(g->frame, g->camX, ot);
    else {
        if (air->effect == POLLEN) Glow(ot);
        Grains(g->frame, g->camX, g->camY, ot, buffer);
    }
    SetDrawTPage(&mode[buffer], 0, 0, GetTPage(0, 1, 0, 0));
    AddPrim(ot, &mode[buffer]);
}
