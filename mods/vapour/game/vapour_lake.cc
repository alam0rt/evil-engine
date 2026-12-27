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

static const VapourLake *lake;
static void *strips[LAKE_STRIPS];

extern "C" void lake_stage(int level, int stage) {
    lake = 0;
    for (int i = 0; i < LAKE_STRIPS; i++) strips[i] = 0;
    for (int i = 0; i < vapour_lakeCount; i++)
        if (vapour_lakes[i].level == level && vapour_lakes[i].stage == stage) lake = &vapour_lakes[i];
}
extern "C" void lake_layer(int number, void *grid) {
    for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] == number) strips[i] = grid;
}
extern "C" int lake_strip(void *grid) {
    GameState *g = g_pGameState;
    if (!lake || !g || g->demo || !g->level.tileHeader || !vapour_lake_wanted()) return -1;
    for (int i = 0; i < LAKE_STRIPS; i++) if (strips[i] == grid) return i;
    return -1;
}
extern "C" void lake_draw(void *grid) {
    int strip = lake_strip(grid);
    if (strip >= 0) vapour_lake(lake, strip, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
}
