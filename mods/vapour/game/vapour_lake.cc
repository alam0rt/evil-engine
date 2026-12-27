/* Which strips are mist on a lake, and where they are drawn. See include/vapour.h. */
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

#define COUNT(list) (sizeof(list) / sizeof(list[0]))

/* Ynt Eggs: four strips of 16 lines, which drift to the left, the nearer the faster. */
extern "C" const VapourLake vapour_lakes[] = {
    { 14, 1, { 1, 3, 5, 6 }, 0,  20, 48, 39, 144, 152, 206, { 10, 30, 22 } },
    { 14, 2, { 1, 2, 4, 7 }, 0,  20, 48, 39, 144, 152, 206, { 12, 26, 34 } },
    { 14, 3, { 1, 2, 3, 6 }, 16, 15, 42, 42, 180, 187, 239, { 2, 10, 18 } },
    { 14, 4, { 1, 3, 5, 6 }, 0,  32, 45, 26, 126, 152, 239, { 34, 22, 6 } },
    { 14, 5, { 1, 2, 3, 6 }, 0,  36, 33, 40, 126, 152, 239, { 30, 18, 24 } },
};
extern "C" const int vapour_lakeCount = COUNT(vapour_lakes);

/* The level has columns there, as high as the screen. Here a tendril rises from the lake at each. */
extern "C" const VapourPlumes vapour_plumes[] = {
    { 14, 2, 5, 18, 200, 100, 100, 100, { 126, 270, 430 } },
    { 14, 2, 6, 29, 222, 100, 100, 100, { 151, 439 } },
    { 14, 3, 4, 18, 210, 100, 100, 100, { 126, 270, 430 } },
    { 14, 3, 5, 29, 226, 100, 100, 100, { 151, 439 } },
    { 14, 3, 9, 38, 238, 100, 100, 100, { 175 } },
    { 14, 5, 4, 18, 200, 105, 62, 98, { 46, 270, 654 } },
    { 14, 5, 5, 29, 222, 105, 62, 98, { 215, 791, 1031 } },
    { 14, 5, 8, 38, 236, 105, 62, 98, { 127, 383, 1023, 1263 } },
};
extern "C" const int vapour_plumeCount = COUNT(vapour_plumes);

static const VapourLake *lake;
static void *strips[LAKE_STRIPS], *still;
static const VapourPlumes *plumes[PLUME_LAYERS];
static void *columns[PLUME_LAYERS];

extern "C" void lake_stage(int level, int stage) {
    int n = 0;
    lake = 0;
    still = 0;
    for (int i = 0; i < LAKE_STRIPS; i++) strips[i] = 0;
    for (int i = 0; i < PLUME_LAYERS; i++) plumes[i] = 0, columns[i] = 0;
    for (int i = 0; i < vapour_lakeCount; i++)
        if (vapour_lakes[i].level == level && vapour_lakes[i].stage == stage) lake = &vapour_lakes[i];
    for (int i = 0; i < vapour_plumeCount && n < PLUME_LAYERS; i++)
        if (vapour_plumes[i].level == level && vapour_plumes[i].stage == stage) plumes[n++] = &vapour_plumes[i];
}
extern "C" void lake_layer(int number, void *grid) {
    if (lake && !number) still = grid;
    for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] == number) strips[i] = grid;
    for (int i = 0; i < PLUME_LAYERS; i++) if (plumes[i] && plumes[i]->layer == number) columns[i] = grid;
}
static int Here() {
    GameState *g = g_pGameState;
    return lake && g && !g->demo && g->level.tileHeader;
}
static int Shown() { return Here() && vapour_lake_wanted(); }
extern "C" int lake_hides(void *grid) {
    if (!grid || !Shown()) return 0;
    for (int i = 0; i < LAKE_STRIPS; i++) if (strips[i] == grid) return 1;
    for (int i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) return 1;
    return 0;
}

/* With the camera to the sides, as the layer. The lake does not go up and down with it, and so they do not. */
static void Place(int which, VapourSteam &steam) {
    GameState *g = g_pGameState;
    const VapourPlumes *p = plumes[which];
    LayerDef *d = g->level.Layer(p->layer);
    int wrap = d->repeatY ? d->w * 16 : 0, cam = (g->camX * d->scrollX) >> 16, most = PLUMES_MOST + 2;
    steam.count = 0;
    steam.wide = p->wide;
    steam.foot = p->foot;
    steam.r = d->tint.r * p->r / 50;
    steam.g = d->tint.g * p->g / 50;
    steam.b = d->tint.b * p->b / 50;
    for (int i = 0; i < PLUMES_MOST && p->x[i]; i++) {
        int x = p->x[i] - cam;
        if (wrap) while (x < -160 - 8 * p->wide) x += wrap;
        for (; x < 480 + 8 * p->wide && steam.count < most; x += wrap) {
            if (x > -160 - 8 * p->wide) {
                steam.x[steam.count] = x;
                steam.seed[steam.count++] = i * 73 + p->layer * 31;
            }
            if (!wrap) break;
        }
    }
}
static void Steam(int which) {
    VapourSteam steam;
    Place(which, steam);
    if (steam.count) vapour_steam(&steam, which, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static void Water() {
    VapourWater with;
    with.count = 0;
    for (int i = 0; i < PLUME_LAYERS; i++) if (plumes[i] && Shown()) Place(i, with.from[with.count++]);
    vapour_water(lake, &with, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
}
extern "C" void lake_draw(void *grid) {
    if (grid && grid == still && Here() && vapour_water_wanted()) Water();
    if (!lake_hides(grid)) return;
    for (int i = 0; i < LAKE_STRIPS; i++)
        if (strips[i] == grid) vapour_lake(lake, i, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    for (int i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) Steam(i);
}
