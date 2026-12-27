/* Which strips are mist on a lake, and where they are drawn. See include/vapour.h. */
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

#define COUNT(list) (sizeof(list) / sizeof(list[0]))

/* Ynt Eggs: four strips of 16 lines, which drift to the left, the nearer the faster. */
extern "C" const VapourLake vapour_lakes[] = {
    { 14, 1, { 1, 3, 5, 6 }, 0,  20, 48, 39 },
    { 14, 2, { 1, 2, 4, 7 }, 0,  20, 48, 39 },
    { 14, 3, { 1, 2, 3, 6 }, 16, 15, 42, 42 },
    { 14, 4, { 1, 3, 5, 6 }, 0,  32, 45, 26 },
    { 14, 5, { 1, 2, 3, 6 }, 0,  36, 33, 40 },
};
extern "C" const int vapour_lakeCount = COUNT(vapour_lakes);

/* The columns are of three kinds, 28, 40 and 56 pixels wide, the nearer the wider. */
extern "C" const VapourPlumes vapour_plumes[] = {
    { 14, 2, 5, 14, 212, 100, 100, 100, { 126, 270, 430 } },
    { 14, 2, 6, 20, 262, 100, 100, 100, { 151, 439 } },
    { 14, 3, 4, 14, 228, 100, 100, 100, { 126, 270, 430 } },
    { 14, 3, 5, 20, 270, 100, 100, 100, { 151, 439 } },
    { 14, 3, 9, 28, 400, 100, 100, 100, { 175 } },
    { 14, 5, 4, 14, 212, 105, 62, 98, { 46, 270, 654 } },
    { 14, 5, 5, 20, 262, 105, 62, 98, { 215, 791, 1031 } },
    { 14, 5, 8, 28, 400, 105, 62, 98, { 127, 383, 1023, 1263 } },
};
extern "C" const int vapour_plumeCount = COUNT(vapour_plumes);

static const VapourLake *lake;
static void *strips[LAKE_STRIPS];
static const VapourPlumes *plumes[PLUME_LAYERS];
static void *columns[PLUME_LAYERS];

extern "C" void lake_stage(int level, int stage) {
    int n = 0;
    lake = 0;
    for (int i = 0; i < LAKE_STRIPS; i++) strips[i] = 0;
    for (int i = 0; i < PLUME_LAYERS; i++) plumes[i] = 0, columns[i] = 0;
    for (int i = 0; i < vapour_lakeCount; i++)
        if (vapour_lakes[i].level == level && vapour_lakes[i].stage == stage) lake = &vapour_lakes[i];
    for (int i = 0; i < vapour_plumeCount && n < PLUME_LAYERS; i++)
        if (vapour_plumes[i].level == level && vapour_plumes[i].stage == stage) plumes[n++] = &vapour_plumes[i];
}
extern "C" void lake_layer(int number, void *grid) {
    for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] == number) strips[i] = grid;
    for (int i = 0; i < PLUME_LAYERS; i++) if (plumes[i] && plumes[i]->layer == number) columns[i] = grid;
}
static int Shown() {
    GameState *g = g_pGameState;
    return lake && g && !g->demo && g->level.tileHeader && vapour_lake_wanted();
}
extern "C" int lake_hides(void *grid) {
    if (!grid || !Shown()) return 0;
    for (int i = 0; i < LAKE_STRIPS; i++) if (strips[i] == grid) return 1;
    for (int i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) return 1;
    return 0;
}

/* As the game places the layer: with the camera, and up by its speed in eighths of a pixel. */
static void Steam(int which) {
    GameState *g = g_pGameState;
    const VapourPlumes *p = plumes[which];
    LayerDef *d = g->level.Layer(p->layer);
    VapourSteam steam;
    int wrap = d->repeatY ? d->w * 16 : 0, cam = (g->camX * d->scrollX) >> 16, most = PLUMES_MOST + 2;
    steam.count = 0;
    steam.wide = p->wide;
    steam.foot = p->foot;
    steam.up = ((g->camY * d->scrollY) >> 16) - (s32)(g->frame * d->speedY) / 8.0f;
    steam.r = d->tint.r * p->r / 12800.0f;
    steam.g = d->tint.g * p->g / 12800.0f;
    steam.b = d->tint.b * p->b / 12800.0f;
    for (int i = 0; i < PLUMES_MOST && p->x[i]; i++) {
        int x = p->x[i] - cam;
        if (wrap) while (x < -160 - 2 * p->wide) x += wrap;
        for (; x < 480 + 2 * p->wide && steam.count < most; x += wrap) {
            if (x > -160 - 2 * p->wide) {
                steam.x[steam.count] = x;
                steam.seed[steam.count++] = i * 7.3f + p->layer * 3.1f;
            }
            if (!wrap) break;
        }
    }
    if (steam.count) vapour_steam(&steam, which, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
extern "C" void lake_draw(void *grid) {
    if (!lake_hides(grid)) return;
    for (int i = 0; i < LAKE_STRIPS; i++)
        if (strips[i] == grid) vapour_lake(lake, i, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    for (int i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) Steam(i);
}
