/* Which levels go on far behind what is painted, and how (pc/far_halls.c). See VapourHalls in include/vapour.h. */
#include "game.hh"
#include "screen.hh"
#include "events.h"
#include "vapour.h"

#define YNTS 0xF8494814, 0x3A186980, 0       /* SPR_YNT_NORM_RUN_02, SPR_YNT_NORM_IDLE_02 */
#define MINE { 0, 10, 55, 10, 16, 5, 128, 10, 560, 280, 112, 35, 30, 20, 0, 0, 0, 1 }, { 0, 6, 36, 10, 32, 3, 131, 8, 480, 240, 92, 75, 100, 40, 0, 0, 0, 1 }, { 1, 3, 34, 12, 52, 8, 152, 7, 480, 200, 56, 205, 300, 60, 0, 0, 0, 1 }
/* From the horizon to the front, each lower on screen, larger and faster; `a`: the layer of the painted towers. */
#define CASTLE(a) { a - 1, 12, 70, 20, 9, 5, 0, 18, 700, 48, 0, 45, 0, 138, 7, 25 }, { a, 8, 50, 22, 16, 3, 0, 20, 640, 48, 0, 180, 60, 164, 6, 80 }, \
    { a, 5, 28, 22, 26, 8, 0, 22, 640, 48, 0, 280, 200, 196, 5, 125 }, { a, 3, 10, 24, 40, 6, 0, 24, 560, 48, 0, 420, 90, 236, 4, 190 }
#define MONKEYS 0x400C991D, 0x61581A0C          /* SPR_SKULL_NORM_RUN_2, SPR_SKULL_NORM_IDLE_01 */
#define FLAMES 0xFB260440                       /* SPR_OBJECT_FIRE_PLATFORM */
/* One painted layer alone: its ground row goes to the line y on screen. */
#define HUNG(layer, small, haze, air, wide, high, ground, pace, x, y, rise, only) { layer, small, haze, 0, 0, 0, air, 0, wide, high, ground, pace, x, y, 1, rise, 0, 0, only }
#define ROW(layer, small, haze, folk, wide, high, ground, pace, x, y, rise, only) { layer, small, haze, 0, 0, 0, 0, folk, wide, high, ground, pace, x, y, 1, rise, 0, 0, only }
/* The great balls on their legs, in three rows, and few platforms between them. */
#define BOILER ROW(0, 8, 66, 0, 587, 62, 44, 50, 340, 196, 35, 5), DEEP(0, 7, 56, 36, 16, 4, 186, 18, 420, 170, 90, 0, 0), ROW(0, 5, 48, 0, 587, 62, 44, 140, 900, 222, 95, 5), \
    DEEP(0, 4, 32, 38, 30, 9, 195, 14, 420, 150, 230, 0, 0), ROW(0, 3, 24, 0, 587, 62, 44, 330, 2100, 262, 230, 5)
/* SNO: its own ice, far below the painted houses. Simple: one row, and hardly anybody there. */
#define SNOW(a) ROW(a, 4, 62, 70, 472, 56, 37, 150, 900, 262, 70, 5)
#define BIRDS 0xE6830101, 0xB4011101             /* SPR_SMALL_BIRD_RUN_01, SPR_SMALL_BIRD_RUN_IDLE_01 */
/* Soar Head: one falls past all of them, from the moon to the shaft, and there are clouds between each and the next. */
#define DEEP(layer, small, haze, apart, shine, seed, empty, folk, wide, high, pace, bank, mine) { layer, small, haze, apart, shine, seed, empty, folk, wide, high, 0, pace, seed * 37, 0, 0, 0, bank, mine }
/* As high as is seen of it from the top of the longest part to its floor, and no map can have more than MAP_CELLS. */
#define SOAR DEEP(2, 9, 68, 0, 0, 3, 186, 0, 480, 300, 50, 30, 0), DEEP(2, 8, 58, 0, 0, 5, 188, 12, 460, 305, 80, 27, 0), DEEP(2, 6, 46, 22, 18, 11, 190, 12, 420, 300, 120, 27, 0), \
    DEEP(2, 5, 35, 24, 24, 4, 193, 11, 360, 320, 170, 26, 0), DEEP(2, 4, 24, 26, 30, 9, 197, 11, 320, 335, 240, 24, 0), DEEP(2, 3, 12, 28, 40, 6, 202, 10, 300, 340, 340, 22, 0)
/* Shards: into the depth of the cave, before and behind its painted rocks. `a`, `b`: which those are. */
#define SHARD(a, b) DEEP(0, 12, 74, 0, 0, 3, 176, 0, 600, 200, 35, 34, 1), DEEP(0, 9, 62, 14, 14, 7, 182, 14, 520, 155, 60, 32, 1), DEEP(0, 7, 50, 14, 19, 5, 188, 13, 480, 130, 95, 32, 1), \
    DEEP(0, 5, 38, 16, 26, 9, 193, 12, 420, 105, 165, 30, 1), DEEP(a, 4, 28, 18, 34, 4, 197, 11, 360, 98, 290, 28, 1), DEEP(b, 3, 16, 20, 44, 8, 203, 11, 320, 90, 440, 24, 1)
/* Evil Engine #9: works without end, from its own painted layers: platforms on their pipes (wide, low: how many tiles they are)
 * and machines (wide2, low2). They stand in the way of the hard light, so each throws its shadow. */
#define ENGINE(wide, low, wide2, low2) HUNG(0, 8, 62, 0, wide, low + 24, low, 55, 90, 214, 40, 5), HUNG(0, 6, 48, 70, wide2, low2 + 94, low2 + 70, 105, 260, 226, 70, 4), \
    HUNG(0, 4, 32, 0, wide, low + 24, low, 190, 700, 246, 110, 5), HUNG(1, 3, 18, 60, wide2, low2 + 84, low2 + 60, 340, 1500, 262, 190, 4)
#define GUARDS 0, 0x6D209C95, 0                    /* SPR_SKULL_NORM_POKE_IDLE_2 */
static const VapourHalls halls[] = {
    /* Ynt Mines, between the painted columns; each part in the colours of its own. */
    { 12, 1, "CAVE", 4, 8, 14, 11, 0, 18, YNTS, "digging the mines", 0, { MINE } },
    { 12, 2, "CAVE", 4, 5, 14, 10, 0, 18, YNTS, "digging the mines", 0, { MINE } },
    { 12, 3, "CAVE", 4, 4, 14, 9, 0, 18, YNTS, "digging the mines", 0, { MINE } },
    { 12, 4, "CAVE", 4, 4, 14, 10, 0, 18, YNTS, "digging the mines", 0, { MINE } },
    /* The Castle: walls one behind the other, down from the horizon; the sky and the moon stay free. */
    { 20, 1, "CSTL", 1, 20, 5, 5, 0, 5, GUARDS, "raising the castle", 0, { CASTLE(1) }, 100, 40, 5, 4 },
    { 20, 2, "CSTL", 1, 20, 5, 5, 0, 5, GUARDS, "raising the castle", 0, { CASTLE(2) }, 100, 40, 5, 4 },
    { 20, 3, "CSTL", 1, 20, 5, 5, 0, 5, GUARDS, "raising the castle", 0, { CASTLE(1) }, 100, 40, 5, 4 },
    { 20, 4, "CSTL", 1, 20, 5, 5, 0, 5, GUARDS, "raising the castle", 0, { CASTLE(1) }, 100, 40, 5, 4 },
    { 20, 5, "CSTL", 1, 20, 5, 5, 0, 5, GUARDS, "raising the castle", 0, { CASTLE(1) }, 100, 40, 5, 4 },
    /* Monkey Shrines: its own temples again and again over the plain, between the painted ones. Few walk there. */
    { 3, 1, "TMPL", 1, 17, 13, 7, 0, 5, MONKEYS, 0, "building temples", 0, {
        { 0, 6, 58, 60, 12, 0, 0, 60, 300, 16, 13, 90, 40, 158, 1, 90 }, { 1, 4, 42, 50, 20, 0, 0, 50, 300, 16, 13, 200, 420, 163, 1, 200 }, { 1, 3, 22, 40, 28, 0, 0, 45, 300, 16, 13, 330, 150, 170, 1, 330 } } },
    /* Hard Boiler: a few platforms with their fires. */
    { 6, 0, "BOIL", 1, 6, 10, 22, 0, 6, MONKEYS, FLAMES, "heating the boiler", 0, { BOILER } },
    /* SNO, by day. In part 3 nothing painted is slow enough to be behind them. */
    { 7, 1, "SNOW", 1, 62, 74, 90, 3, 0, MONKEYS, 0, "letting it snow", 0, { SNOW(0) } },
    { 7, 2, "SNOW", 1, 62, 74, 90, 3, 0, MONKEYS, 0, "letting it snow", 0, { SNOW(1) } },
    { 7, 4, "SNOW", 1, 78, 80, 88, 3, 0, MONKEYS, 0, "letting it snow", 0, { SNOW(0) } },
    { 18, 1, "SOAR", 2, 4, 30, 20, 0, 0, BIRDS, 0, "filling the sky", 0, { SOAR } },
    { 18, 2, "SOAR", 2, 6, 9, 28, 0, 0, BIRDS, 0, "filling the sky", 0, { SOAR } },
    { 18, 3, "SOAR", 2, 6, 9, 28, 0, 0, BIRDS, 0, "filling the sky", 0, { SOAR } },
    { 18, 4, "SOAR", 2, 17, 4, 10, 0, 0, BIRDS, 0, "filling the sky", 0, { SOAR } },
    { 19, 0, "CRYS", 1, 7, 5, 12, 2, 0, MONKEYS, 0, "growing crystals", 0, { SHARD(1, 2) } },
    { 19, 4, "CRYS", 1, 7, 5, 12, 2, 0, MONKEYS, 0, "growing crystals", 0, { SHARD(1, 1) } },
    { 25, 1, "EVIL", 1, 18, 13, 4, 0, 0, 0, 0, 0, "starting the engine", 0, { ENGINE(340, 30, 296, 46) } },
    { 25, 2, "EVIL", 2, 15, 12, 3, 0, 0, 0, 0, 0, "starting the engine", 0, { ENGINE(288, 46, 250, 50) } },
    { 25, 3, "EVIL", 3, 20, 11, 4, 0, 0, 0, 0, 0, "starting the engine", 0, { ENGINE(200, 75, 182, 82) } },
    { 25, 4, "EVIL", 4, 20, 10, 3, 0, 0, 0, 0, 0, "starting the engine", 0, { ENGINE(212, 50, 186, 60) } },
    { 25, 5, "EVIL", 5, 18, 3, 4, 0, 0, 0, 0, 0, "starting the engine", 0, { ENGINE(252, 100, 234, 96) } },
    { 12, 5, "CAVE", 4, 3, 14, 9, 0, 18, YNTS, "digging the mines", 0, { MINE } },
};
static const VapourHalls *hallsHere;
static void *hallGrids[HALLS_DEEP], *hallHidden[8];
static int hallHiddenCount;

extern "C" void halls_stage(int level, int stage) {
    hallsHere = 0;
    hallHiddenCount = 0;
    for (int i = 0; i < HALLS_DEEP; i++) hallGrids[i] = 0;
    for (int i = 0; i < (int)(sizeof(halls) / sizeof(halls[0])); i++) if (halls[i].level == level && (!halls[i].stage || halls[i].stage == stage)) hallsHere = &halls[i];
    if (hallsHere && vapour_also_wanted()) vapour_halls_ready(hallsHere);
}
extern "C" void halls_layer(int number, void *grid) {
    if (!hallsHere) return;
    for (int i = 0; i < HALLS_DEEP; i++) if (hallsHere->halls[i].small && hallsHere->halls[i].before == number) hallGrids[i] = grid;
    if (number < 32 && (hallsHere->hide >> number & 1) && hallHiddenCount < 8) hallHidden[hallHiddenCount++] = grid;
}
static int HallsShown() {
    GameState *g = g_pGameState;
    return hallsHere && g && !evil_demo_plain(g->demo) && g->level.tileHeader && !g->deathShown && vapour_also_wanted();
}
extern "C" int halls_hides(void *grid) {
    if (!grid || !HallsShown()) return 0;
    for (int i = 0; i < hallHiddenCount; i++) if (hallHidden[i] == grid) return 1;
    return 0;
}
/* The layer that the nearest of them stands before. */
static void *Front() {
    for (int i = HALLS_DEEP - 1; i >= 0; i--) if (hallGrids[i]) return hallGrids[i];
    return 0;
}
extern "C" void halls_draw(void *grid) {
    if (!grid || !HallsShown()) return;
    GameState *g = g_pGameState;
    int last = 1, middle = (g->level.tileHeader->size.y * 16 - 240) / 2;
    if (hallsHere->murk && Front() == grid) vapour_murk(hallsHere, grid, g->camX, g->camY, middle, g->frame, SCREEN->frame->ot, SCREEN->buffer);
    for (int i = HALLS_DEEP - 1; i >= 0; i--) if (hallGrids[i] == grid) vapour_hall(hallsHere, i, last, grid, g->camX, g->camY, middle, g->frame, SCREEN->frame->ot, SCREEN->buffer), last = 0;
}
