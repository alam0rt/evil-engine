/* Which strips are mist on a lake, and where they are drawn. See include/vapour.h. */
#include "game.hh"
#include "screen.hh"
#include "map_air.h"
#include "events.h"
#include "vapour.h"

extern "C" void StoreImage(VramRect *r, void *p);

#define COUNT(list) (sizeof(list) / sizeof(list[0]))
/* The row of a table that is for this part of this level, or 0. */
#define FIND(row, list) do { \
    row = 0; \
    for (int i = 0; i < (int)COUNT(list); i++) if (list[i].level == levelNow && list[i].stage == stageNow) row = &list[i]; \
} while (0)

/* Ynt Eggs: four strips of 16 lines, which drift to the left, the nearer the faster. The layers it hides besides have columns
 * as high as the screen, which stand still. */
extern "C" const VapourLake vapour_lakes[] = {
    { 14, 1, { 1, 3, 5, 6 }, 0,  20, 48, 39, 144, 152, 206, { 40, 76, 48 }, 0, 92 },
    { 14, 2, { 1, 2, 4, 7 }, 0,  20, 48, 39, 144, 152, 206, { 44, 70, 84 }, 0, 92, 0, 0, 1 << 5 | 1 << 6 },
    { 14, 3, { 1, 2, 3, 6 }, 16, 15, 42, 42, 180, 187, 239, { 8, 30, 50 }, 0, 0, 0, 0, 1 << 4 | 1 << 5 | 1 << 9 },
    { 14, 4, { 1, 3, 5, 6 }, 0,  32, 45, 26, 126, 152, 239, { 90, 62, 32 }, 0, 74 },
    { 14, 5, { 1, 2, 3, 6 }, 0,  36, 33, 40, 126, 152, 239, { 88, 62, 56 }, 0, 74, 0, 0, 1 << 4 | 1 << 5 | 1 << 8 },
    /* Sno: between its houses on poles. In part 4 the last strip is before all, as the snow that blew there was. */
    { 7, 1, { 0, 1, 2, NO_STRIP }, 0, 38, 30, 14, 0, 0, 0, { 158, 178, 216 }, ALSO_SKY, 0, 0, 0, 0 },
    { 7, 2, { 0, 1, 2, NO_STRIP }, 0, 38, 30, 14, 0, 0, 0, { 158, 178, 216 }, ALSO_SKY, 0, 0, 0, 0 },
    { 7, 3, { NO_STRIP, NO_STRIP, 0, NO_STRIP }, 0, 38, 30, 14, 0, 0, 0, { 158, 178, 216 }, ALSO_SKY, 0, 0, 0, 1 << 1 | 1 << 5 },
    { 7, 4, { 0, 1, NO_STRIP, 5 }, 0, 32, 26, 12, 0, 0, 0, { 172, 188, 220 }, ALSO_SKY, 0, 0, 0, 1 << 5 },
    /* Soar Head, where one falls: clouds behind the moon, before it, and before all; how fast they come up: fallSpeeds. */
    { 18, 1, { 1, 2, 2, 5 }, 0, 34, 48, 38, 0, 0, 0, { 14, 62, 40 }, ALSO_SKY, 1, 0, 0, 0 },
    { 18, 2, { 1, 2, 2, 5 }, 0, 28, 32, 46, 0, 0, 0, { 14, 18, 44 }, ALSO_SKY, 1, 0, 0, 0 },
    { 18, 3, { 1, 2, 2, 5 }, 0, 28, 32, 46, 0, 0, 0, { 14, 18, 44 }, ALSO_SKY, 1, 0, 0, 0 },
    { 18, 4, { 2, 2, 2, 5 }, 0, 34, 22, 32, 0, 0, 0, { 32, 10, 24 }, ALSO_SKY, 1, 0, 0, 0 },
    /* Ynt Death Garden: haze between its three rows of plants. */
    { 11, 1, { 0, 1, 2, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    { 11, 2, { 0, 1, 2, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    { 11, 3, { 0, 1, 2, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    { 11, 4, { 0, 1, 2, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    { 11, 5, { 0, 1, 2, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    { 11, 6, { 1, 2, 3, NO_STRIP }, 0, 34, 34, 15, 0, 0, 0, { 58, 62, 16 }, ALSO_HAZE, 0, 0, 0, 0 },
    /* Ynt Weeds. */
    { 13, 1, { 0, 1, 2, 4 }, 0, 16, 34, 42, 0, 0, 0, { 9, 24, 38 }, ALSO_WOODS, 0, 0, 0, 0 },
    { 13, 2, { 1, NO_STRIP, NO_STRIP, NO_STRIP }, 0, 30, 30, 18, 0, 0, 0, { 44, 44, 30 }, ALSO_WOODS, 0, 0, 0, 1 << 0 | 1 << 3 | 1 << 4 },
    { 13, 3, { 0, 1, 2, 4 }, 0, 16, 34, 42, 0, 0, 0, { 9, 24, 38 }, ALSO_WOODS, 0, 0, 0, 1 << 6 },
    { 13, 4, { 0, 1, 2, 4 }, 0, 16, 34, 42, 0, 0, 0, { 9, 24, 38 }, ALSO_WOODS, 0, 0, 0, 1 << 6 },
    /* Monk Rushmore: a sea of clouds. */
    { 16, 1, { 2, 4, 4, 10 }, 0, 80, 70, 48, 0, 0, 0, { 44, 66, 112 }, ALSO_HEAPS, 0, 0, 0, 1 << 2 | 1 << 3 | 1 << 4 | 1 << 9 | 1 << 10 },
    { 16, 2, { 2, 5, 5, 11 }, 0, 70, 84, 34, 0, 0, 0, { 10, 58, 34 }, ALSO_HEAPS, 0, 0, 0, 1 << 2 | 1 << 4 | 1 << 5 | 1 << 10 | 1 << 11 },
    { 16, 3, { 2, 5, 5, 11 }, 0, 86, 56, 42, 0, 0, 0, { 52, 32, 58 }, ALSO_HEAPS, 0, 0, 0, 1 << 2 | 1 << 4 | 1 << 5 | 1 << 10 | 1 << 11 },
    /* and one in the rain, which is painted on two layers */
    { 16, 4, { NO_STRIP, NO_STRIP, NO_STRIP, NO_STRIP }, 0, 30, 30, 18, 0, 0, 0, { 0, 0, 0 }, ALSO_WOODS, 0, 0, 0, 1 << 0 | 1 << 7 },
    /* and one with its mountain in the still picture: all of them lie before that, only a few and low, so that it is seen */
    { 16, 5, { NO_STRIP, 0, 0, 0 }, 16, 76, 50, 24, 0, 0, 0, { 42, 26, 38 }, ALSO_HEAPS, 0, 0, 0, 0 },
    { 16, 6, { 2, 4, 4, 10 }, 0, 80, 70, 48, 0, 0, 0, { 44, 66, 112 }, ALSO_HEAPS, 0, 0, 0, 1 << 2 | 1 << 3 | 1 << 4 | 1 << 9 | 1 << 10 },
    /* Elevated Structure of Terror, the night: a lake of clouds, whose near edge laps at the platforms and goes round them. Its banks are the painted clouds of
     * its layers 0 and 1, which are hidden only because the lake draws them: at more depths, in the wind, and in the light of the moon. */
    { 10, 5, { 0, 1, 1, 2 }, 0, 100, 104, 112, 0, 0, 0, { 62, 68, 82 }, ALSO_HEAPS, 1, 0, 70, 1 << 0 | 1 << 1 },
    { 10, 2, { 0, 1, 1, 2 }, 0, 100, 100, 100, 0, 0, 0, { 186, 156, 132 }, ALSO_HEAPS, 1, 0, 0, 1 << 0 | 1 << 1 },       /* by day, far below at first */
    /* The hot dog factory: sludge, with crusts that drift on it and a smog that smells. */
    { 8, 1, { 1, 3, 7, 8 }, -10, 8, 7, 3, 134, 148, 0, { 30, 14, 7 }, ALSO_WATER, 0, 0, 1 },
    { 8, 3, { 1, 3, 6, 7 }, -10, 8, 7, 3, 134, 148, 0, { 30, 14, 7 }, ALSO_WATER, 0, 0, 1 },
    { 8, 4, { 1, 3, 6, 7 }, -10, 8, 7, 3, 134, 148, 0, { 30, 14, 7 }, ALSO_WATER, 0, 0, 1 },
    /* Monkey Shrines: the pool behind the path, and spray at the foot of the falls. */
    { 3, 1, { 3, 4, 5, 6 }, 2, 18, 14, 7, 168, 174, 206, { 14, 11, 3 }, ALSO_POOL, 0, 3 },
    { 3, 2, { 3, 4, 5, 6 }, 2, 15, 8, 22, 168, 174, 206, { 9, 3, 14 }, ALSO_POOL, 0, 3, 0, 1 << 3 | 1 << 4 },
    { 3, 3, { 3, 4, 5, 6 }, -14, 26, 24, 20, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0, 0, 1, 1 << 4 },
    { 3, 4, { 1, 2, 3, 3 }, -4, 9, 8, 3, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0, 0, 1 },
};
extern "C" const int vapour_lakeCount = COUNT(vapour_lakes);

static const VapourWoods woodsAt[] = { { 13, 2, 3, 1, 4, 62, 66, 56 }, { 13, 3, 6, 0, 0 }, { 13, 4, 6, 0, 0 }, { 16, 4, NO_STRIP, 2, 7, 50, 64, 72 } };
static const VapourWoods *woods;
static const VapourSnow snowAt[] = { { 7, 3, 1, 5 } };
static const VapourSnow *snow;
static const VapourSteams steamsAt[] = { { 11, 1, 3, 5 }, { 11, 2, 3, 5 }, { 11, 3, 3, 5 }, { 11, 4, NO_STRIP, 5 }, { 11, 5, 3, 5 } };
static const VapourSteams *steams;
static void *steamGrids[2];             /* far, near */
static short steamAt[2][8];             /* the middle of each, in its layer */
static int steamCount[2];
static short liftAt[LIFTS];
static int liftCount;

static const VapourFalls fallsAt[] = { { 3, 3, 2, 68, 110, 96, 60 }, { 3, 4, 1, 118, 120, 100, 40 } };

/* Monk Rushmore has the same layers in parts 1 and 6, and one more before them in parts 2 and 3. */
static const VapourStrip deepStrips[] = {
    { 16, 0, 6, 0 }, { 16, 1, 12, 0 }, { 16, 2, 30, 0 }, { 16, 3, 60, 18 }, { 16, 4, 60, 18 }, { 16, 9, 130, 38 }, { 16, 10, 260, 70 },
};
/* Worm Graveyard. The one in front has another number in some parts, and part 6 has none. */
static const VapourWisps wisps[] = {
    { 23, 0, 1, 0, 118, 113, 104 }, { 23, 0, 2, 1, 125, 119, 110 },
    { 23, 1, 6, 2, 84, 79, 74 }, { 23, 2, 6, 2, 84, 79, 74 }, { 23, 3, 6, 2, 84, 79, 74 }, { 23, 4, 5, 2, 84, 79, 74 }, { 23, 5, 7, 2, 84, 79, 74 },
};
enum { STRIPS = COUNT(deepStrips), WISPS = 3 };
static struct { Drawable *layer; s16 down, set; int *side, *sink, wasSide, wasSink; const VapourStrip *how; } deep[STRIPS + 1];     /* one more: two layers of parts 2 and 3 share a row */
static int deepNow;                     /* they have their own speeds, not those of the disc */
/* What runs out of the pipes in part 1 of the hot dog factory is bright orange, and the sludge is not. */
enum { POUR_LEVEL = 8, POUR_STAGE = 1, POUR_LAYER = 4, POURS = 24 };
static struct { s16 x, y; } pours[POURS];
static int pourCount;
static const VapourFalls *falls;
static void *fallsGrid;
static const VapourShroud shroudAt[] = { { 16, 1, 2, 1 }, { 16, 2, 3, 0 }, { 16, 3, 3, 0 }, { 16, 5, 0, 1 }, { 16, 6, 2, 1 } };
static const VapourShroud *shroud;
static const VapourShroud lidAt[] = { { 16, 1, 0 }, { 16, 2, 0 }, { 16, 3, 0 }, { 16, 6, 0 } };
static const VapourShroud *lid;
static void *lidGrid;
static void *shroudGrids[2];            /* the layer behind the mountain, and the mountain */
static int shroudX, shroudY;
static struct { void *layer; const VapourWisps *how; } ribbons[WISPS];
static void *hiddenGrids[16], *woodGrids[16];
static int deepCount, ribbonCount, levelNow, stageNow;

/* Few, and far: level, part, before which layer; every so many seconds, how many, wing, speed; between which lines; colour. */
static const VapourBirds birdsAt[] = {
    { 2, 1, 0, 50, 8, 3, 20, 18, 60, 10, 18, 18 },
    { 3, 1, 0, 50, 8, 3, 20, 20, 75, 18, 12, 6 },           /* behind the ruins */
    { 3, 3, 2, 42, 10, 4, 24, 25, 75, 66, 58, 54 },         /* over the falls */
    { 7, 1, 1, 45, 7, 6, 40, 50, 150, 92, 104, 138 },       /* between the houses */
    { 7, 2, 1, 45, 9, 4, 26, 40, 120, 112, 128, 164 },
    { 14, 1, 0, 0, 5, 3, 13, 78, 100, 14, 34, 22, 224, 140, 46, 68 },
    { 14, 2, 0, 0, 5, 3, 13, 78, 100, 16, 26, 38, 224, 140, 46, 68 },
    { 14, 4, 0, 0, 6, 4, 18, 38, 74, 34, 24, 10, 196, 132, 66, 105 },
    { 14, 5, 0, 0, 6, 4, 18, 38, 74, 40, 24, 26, 196, 132, 66, 105 },
    { 16, 1, 2, 40, 10, 3, 18, 25, 80, 20, 22, 34 },
    { 16, 2, 2, 40, 10, 3, 18, 30, 95, 4, 26, 16 },
    { 16, 3, 2, 40, 10, 3, 18, 30, 95, 22, 10, 20 },
    { 16, 4, 2, 60, 5, 3, 26, 50, 110, 22, 26, 28 },        /* few, in the rain */
    { 16, 5, 0, 34, 12, 3, 16, 45, 95, 26, 12, 4 },         /* before the sun */
    { 16, 6, 2, 40, 10, 3, 18, 25, 80, 20, 22, 34 },
    /* The flying Ynts of the garden, between the rows of its plants. */
    { 11, 1, 0, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 11, 2, 0, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 11, 3, 0, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 11, 4, 0, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 11, 5, 0, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 11, 6, 1, 30, 9, 4, 22, 30, 100, 58, 70, 14, 0, 0, 0, 0, 0, 0, 1 },
    { 18, 1, 2, 32, 12, 5, 30, 50, 130, 8, 20, 14 },         /* before the moon */
    { 18, 2, 2, 32, 12, 5, 30, 105, 170, 10, 8, 16 },
    { 18, 3, 2, 32, 12, 5, 30, 105, 170, 10, 8, 16 },
    { 20, 2, 1, 50, 9, 4, 24, 30, 90, 12, 0, 0 },           /* before the moon */
};
/* Another one, nearer. Monk Rushmore: before the sea of clouds, and before the sun still only dark shapes. */
static const VapourBirds nearBirdsAt[] = {
    { 16, 1, 4, 46, 7, 13, 44, 60, 150, 122, 116, 110, 0, 0, 0, 0, 44, 35 },
    { 16, 2, 5, 46, 7, 13, 44, 60, 150, 96, 122, 66, 0, 0, 0, 0, 44, 35 },
    { 16, 3, 5, 46, 7, 13, 44, 60, 150, 126, 86, 84, 0, 0, 0, 0, 44, 35 },
    { 16, 5, 3, 42, 7, 9, 36, 60, 140, 18, 7, 6, 0, 0, 0, 0, 0, 30 },
    { 16, 6, 4, 46, 7, 13, 44, 60, 150, 122, 116, 110, 0, 0, 0, 0, 44, 35 },
    { 11, 1, 1, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
    { 11, 2, 1, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
    { 11, 3, 1, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
    { 11, 4, 1, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
    { 11, 5, 1, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
    { 11, 6, 2, 38, 7, 8, 32, 50, 130, 104, 112, 60, 0, 0, 0, 0, 26, 0, 1 },
};
/* Bees that stay, at their own size, but dim and behind the plants, for those that sting look the same. */
static const VapourBirds beesAt[] = {
    { 11, 1, 1, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
    { 11, 2, 1, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
    { 11, 3, 1, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
    { 11, 4, 1, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
    { 11, 5, 1, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
    { 11, 6, 2, 0, 3, 9, 0, 50, 150, 112, 116, 64, 0, 0, 0, 0, 64, 0, 2 },
};
static const VapourBirds *birds, *nearBirds, *bees;
static void *birdGrid, *nearBirdGrid, *beeGrid;

static const VapourLake *lake;
static void *strips[LAKE_STRIPS], *still;

/* A player's map leaves out some layers of the level it is made of. All numbers here are those of the level: In says which
 * of the map's own that is, or -1, and From the other way. */
static const signed char *mapFrom;
static int mapLayers;
static int From(int number) { return mapFrom && number >= 0 && number < mapLayers ? mapFrom[number] : number; }
static int In(int number) {
    if (!mapFrom) return number;
    for (int i = 0; i < mapLayers; i++) if (mapFrom[i] == number) return i;
    return -1;
}
static LayerDef *LayerIn(int number) { return g_pGameState->level.Layer(In(number)); }
static u16 *TilesIn(int number) { return g_pGameState->level.Tilemap(In(number)); }

/* Every other level has a little haze between its far layers (setting depth_haze). Which layers those are, their speed
 * says; its colour is that of the furthest one. */
enum { HAZE_PART = 42 };
static VapourLake haze;
static int hazeColour;                  /* 1 = it is known */
static void FindHaze() {
    GameState *g = g_pGameState;
    int far[16], n = 0, i, k;
    if (!levelNow || levelNow == 4 || (levelNow == 23 && stageNow == 2)) return;    /* the canals are seen from above; that part is good as it is */
    int front = -1;
    for (i = 0; i < g->level.LayerCount(); i++) {
        LayerDef *d = g->level.Layer(i);
        if (!d->skip && d->kind != 3 && d->scrollX == 0x10000 && d->scrollY == 0x10000 && d->z < 1000 && d->z > front) front = d->z;
    }
    for (i = 0; i < g->level.LayerCount() && n < 16; i++) {
        LayerDef *d = g->level.Layer(i);
        if (d->skip || d->kind || d->z >= front || d->scrollX >= 0xF800) continue;
        for (k = n++; k > 0 && g->level.Layer(far[k - 1])->z > d->z; k--) far[k] = far[k - 1];
        far[k] = i;
    }
    /* Of those that are as far away as another, only the last. */
    for (i = k = 0; i < n; i++) if (i == n - 1 || g->level.Layer(far[i + 1])->scrollX - g->level.Layer(far[i])->scrollX > 0x800) far[k++] = far[i];
    n = k;
    if (!n) return;
    for (i = 0; i < n; i++) far[i] = From(far[i]);
    haze.level = levelNow;
    haze.stage = stageNow;
    haze.also = ALSO_HAZE;
    haze.thick = HAZE_PART;
    for (i = 0; i < LAKE_STRIPS; i++) haze.strips[i] = NO_STRIP;
    if (n == 1) haze.strips[1] = far[0];
    else {
        haze.strips[0] = far[0];
        haze.strips[1] = far[n / 2];
        if (n > 2) haze.strips[2] = far[n - 1];
    }
    hazeColour = 0;
    lake = &haze;
}

/* What the map says itself: clouds or haze between the same layers, and birds before the furthest. */
static VapourLake ownLake;
static VapourBirds ownBirds;
static int ownAuto;                     /* 1 = in the colour of what is furthest, as the haze */
extern "C" { int vapour_own; }
static void OwnSky(const EvilAir *a) {
    ownAuto = 0;
    FindHaze();
    if (!lake) return;
    int first = haze.strips[haze.strips[0] == NO_STRIP];
    if (a->birds) {
        static const VapourBirds flock = { 0, 0, 0, 0, 0, 4, 26, 30, 110 };      /* filled in here, it would need memset, which a PlayStation has not */
        ownBirds = flock;
        ownBirds.level = levelNow;
        ownBirds.stage = stageNow;
        ownBirds.layer = first;
        ownBirds.every = a->birds;
        ownBirds.most = a->most;
        ownBirds.r = a->skyR / 5 + 8;
        ownBirds.g = a->skyG / 5 + 8;
        ownBirds.b = a->skyB / 5 + 8;
        birds = &ownBirds;
    }
    if (!a->sky || !a->thick) return;
    ownLake = haze;
    ownLake.also = a->sky == AIR_HAZE ? ALSO_HAZE : ALSO_SKY;
    ownLake.thick = a->sky == AIR_HAZE ? a->thick : 0;
    ownLake.much = a->sky == AIR_HAZE ? 0 : a->thick;
    ownLake.size = a->skySize;
    ownLake.speed = a->skySpeed - 100;
    ownAuto = !a->skyR && !a->skyG && !a->skyB;
    /* In the shade, and what the light adds. */
    ownLake.deep[0] = a->skyR;
    ownLake.deep[1] = a->skyG;
    ownLake.deep[2] = a->skyB;
    ownLake.r = a->skyR / 5 + 6;
    ownLake.g = a->skyG / 5 + 4;
    ownLake.b = a->skyB / 5;
    lake = &ownLake;
}

/* Where the camera is when the lake of clouds lies as it was made to: low down in part 2 of the Elevated Structure, whose way goes down to it. */
static int LakeCamera() { return stageNow == 2 ? 545 : 352; }
/* What stands in the lake of clouds: for each column of tiles, how much of it is where the near bank is, in percent. */
static void FindStands() {
    enum { MOST = 256 };
    int from = (158 + LakeCamera()) / 16, to = (268 + LakeCamera()) / 16;
    static u8 much[MOST];
    GameState *g = g_pGameState;
    int count = 0;
    for (int x = 0; x < MOST; x++) much[x] = 0;
    for (int i = 0; i < g->level.LayerCount(); i++) {
        LayerDef *d = g->level.Layer(i);
        if (d->skip || d->kind == 3 || d->scrollX != 0x10000 || d->scrollY != 0x10000) continue;
        u16 *map = g->level.Tilemap(i);
        for (int x = 0; x < d->area.r && d->area.l + x < MOST; x++) {
            int at = d->area.l + x, n = 0;
            for (int y = from; y <= to; y++) if (y >= d->area.t && y < d->area.t + d->area.b) n += (map[(y - d->area.t) * d->area.r + x] & 0xFFF) != 0;
            n = n > 1 ? 100 : n * 65;
            if (n > much[at]) much[at] = n;
            if (at >= count) count = at + 1;
        }
    }
    vapour_stands(much, count);
}
extern "C" void lake_stage(int level, int stage, const EvilAirMap *map) {
    deepCount = ribbonCount = pourCount = 0;
    levelNow = level;
    stageNow = stage;
    FIND(steams, steamsAt);
    steamGrids[0] = steamGrids[1] = 0;
    steamCount[0] = steamCount[1] = 0;
    still = fallsGrid = 0;
    shroudGrids[0] = shroudGrids[1] = lidGrid = 0;
    birdGrid = nearBirdGrid = beeGrid = 0;
    vapour_no_flakes();
    vapour_no_paintings();
    vapour_stands(0, 0);
    liftCount = 0;
    for (int i = 0; i < LAKE_STRIPS; i++) strips[i] = 0;
    for (int i = 0; i < 16; i++) hiddenGrids[i] = woodGrids[i] = 0;
    mapFrom = map ? map->from : 0;
    mapLayers = map ? map->layers : 0;
    vapour_own = 0;
    FIND(birds, birdsAt);
    FIND(nearBirds, nearBirdsAt);
    FIND(bees, beesAt);
    FIND(snow, snowAt);
    FIND(woods, woodsAt);
    FIND(falls, fallsAt);
    FIND(shroud, shroudAt);
    FIND(lid, lidAt);
    FIND(lake, vapour_lakes);
    if (map && map->air->own) {             /* only with all that it needs */
        if (birds && In(birds->layer) < 0) birds = 0;
        if (nearBirds && In(nearBirds->layer) < 0) nearBirds = 0;
        if (bees && In(bees->layer) < 0) bees = 0;
        if (snow && (In(snow->far) < 0 || In(snow->near) < 0)) snow = 0;
        if (woods && ((woods->rainFar && In(woods->rainFar) < 0) || (woods->rainNear && In(woods->rainNear) < 0))) woods = 0;
        if (falls && In(falls->at) < 0) falls = 0;
        if (shroud && (In(shroud->layer) < 0 || In(shroud->layer - 1) < 0)) shroud = 0;
        if (lid && In(lid->layer) < 0) lid = 0;
        for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] != NO_STRIP && In(lake->strips[i]) < 0) lake = 0;
    } else if (map) {
        birds = nearBirds = bees = 0; snow = 0; woods = 0; falls = 0; shroud = lid = 0; lake = 0;
        OwnSky(map->air);
        vapour_own = 1;
        return;
    }
    if (!lake) FindHaze();
    if (lake && lake->also == ALSO_HEAPS && lake->sky) FindStands();
}
static const VapourStrip *StripOf(int number) {
    if (stageNow == 4 || stageNow == 5) return 0;
    if (stageNow == 2 || stageNow == 3) number -= number > 2;
    for (int i = 0; i < STRIPS; i++) if (deepStrips[i].level == levelNow && deepStrips[i].layer == number) return &deepStrips[i];
    return 0;
}
/* The setting can change while the part is played, or rides past behind the menu. */
static void Speeds() {
    deepNow = vapour_also_wanted();
    for (int i = 0; i < deepCount; i++) {
        *deep[i].side = deepNow ? deep[i].how->side * 65536 / 1000 : deep[i].wasSide;
        *deep[i].sink = deepNow ? deep[i].how->sink * 65536 / 1000 : deep[i].wasSink;
    }
}
/* Comes after lake_layer of the same one. */
extern "C" void lake_speeds(int number, int *side, int *sink) {
    if (!StripOf(From(number))) return;
    deep[deepCount].side = side;
    deep[deepCount].sink = sink;
    deep[deepCount].wasSide = *side;
    deep[deepCount++].wasSink = *sink;
    Speeds();
}
static int Pours(int number) {
    return levelNow == POUR_LEVEL && stageNow == POUR_STAGE && number == POUR_LAYER && vapour_also_wanted();
}
extern "C" void *lake_tint(int number, void *tint) {
    static Color sludge[16];
    if (!Pours(From(number))) return tint;
    for (int i = 0; i < 16; i++) {
        sludge[i] = ((Color *)tint)[i];
        sludge[i].r = sludge[i].r * 50 / 64;
        sludge[i].g = sludge[i].g * 51 / 64;
        sludge[i].b = sludge[i].b * 48 / 64;
    }
    return sludge;
}
/* Where each stream ends: tiles with nothing below and beside them to the right. */
static void FindPours() {
    LayerDef *d = LayerIn(POUR_LAYER);
    u16 *map = TilesIn(POUR_LAYER);
    int wide = d->area.r, high = d->area.b;
    for (int y = 0; y < high; y++) for (int x = 0; x < wide && pourCount < POURS; x++) {
        if (!map[y * wide + x] || (x + 1 < wide && map[y * wide + x + 1])) continue;
        if (y + 1 < high && (map[(y + 1) * wide + x] || (x + 1 < wide && map[(y + 1) * wide + x + 1]))) continue;
        pours[pourCount].x = (d->area.l + x) * 16 + 8;
        pours[pourCount++].y = (d->area.t + y) * 16 + 10;
    }
}
/* Where the lifts are: the columns of its layer that have a tile in every row. */
/* Each is some tiles wide; what is narrower is there to be seen by nobody. */
static void FindSteams(int number, int near, void *grid) {
    enum { NARROWEST = 4 };
    LayerDef *d = LayerIn(number);
    u16 *map = TilesIn(number);
    int wide = d->area.r, high = d->area.b, from = -1;
    steamGrids[near] = grid;
    for (int x = 0; x <= wide; x++) {
        int any = 0;
        for (int y = 0; x < wide && y < high && !any; y++) any = map[y * wide + x] & 0xFFF;
        if (any && from < 0) from = x;
        if (any || from < 0) continue;
        if (x - from >= NARROWEST && steamCount[near] < 8) steamAt[near][steamCount[near]++] = (from + x) * 8;
        from = -1;
    }
}
static int Here();
static int Steams() { return steams && Here() && (vapour_also_wanted() || vapour_garden_light() > 64); }
static void FindLifts() {
    LayerDef *d = LayerIn(woods->lifts);
    u16 *map = TilesIn(woods->lifts);
    int wide = d->area.r, high = d->area.b;
    for (int x = 0; x < wide && liftCount < LIFTS; x++) {
        int y = 0;
        while (y < high && map[y * wide + x]) y++;
        if (y == high) liftAt[liftCount++] = (d->area.l + x) * 16 + 8;
    }
}
extern "C" void lake_layer(int number, void *grid) {
    number = From(number);
    const VapourStrip *strip = StripOf(number);
    if (strip) {
        deep[deepCount].layer = (Drawable *)grid;
        deep[deepCount].set = 0x7FFF;
        deep[deepCount].how = strip;
        deep[deepCount].down = ((g_pGameState->levelBottom - 245) * (strip->sink * 65536 / 1000)) >> 16;
    }
    if (Pours(number)) FindPours();
    if (steams && (number == steams->far || number == steams->near)) FindSteams(number, number == steams->near, grid);
    if (woods && number == woods->lifts) FindLifts();
    if ((woods || snow) && number < 16) woodGrids[number] = grid;
    for (int i = 0; i < (int)COUNT(wisps); i++) {
        if (wisps[i].level != levelNow || (wisps[i].stage && wisps[i].stage != stageNow) || wisps[i].layer != number || ribbonCount == WISPS) continue;
        ribbons[ribbonCount].layer = grid;
        ribbons[ribbonCount++].how = &wisps[i];
    }
    if (lake && number == lake->at) still = grid;
    if (falls && number == falls->at) fallsGrid = grid;
    if (lid && number == lid->layer) lidGrid = grid;
    if (shroud && (number == shroud->layer || number == shroud->layer - 1)) shroudGrids[number == shroud->layer] = grid;
    if (birds && number == birds->layer) birdGrid = grid;
    if (nearBirds && number == nearBirds->layer) nearBirdGrid = grid;
    if (bees && number == bees->layer) beeGrid = grid;
    hiddenGrids[number & 15] = lake && (lake->hide >> number & 1) ? grid : 0;
    for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] == number) strips[i] = grid;
}
static int There() {
    GameState *g = g_pGameState;
    return g && !evil_demo_plain(g->demo) && g->level.tileHeader;
}
/* While he dies there is only he, on black. */
static int Here() { return There() && !g_pGameState->deathShown; }
static int Shown() { return Here() && lake && (lake == &haze ? vapour_haze_wanted() && !beams_here() : lake->also ? vapour_also_wanted() : vapour_lake_wanted()); }
extern "C" int lake_hides(void *grid) {
    if (!grid || !Here()) return 0;
    if ((grid == steamGrids[0] || grid == steamGrids[1]) && Steams()) return 1;
    for (int i = 0; i < ribbonCount; i++) if (ribbons[i].layer == grid) return vapour_also_wanted();
    if (!Shown()) return 0;
    for (int i = 0; i < 16; i++) if (hiddenGrids[i] == grid) return 1;
    if (lake->also) return 0;
    for (int i = 0; i < LAKE_STRIPS; i++) if (strips[i] == grid) return 1;
    return 0;
}

/* Its backdrop stands still, so they have speeds of their own: so many percent of the camera's, to the side and down. */
static const short fallSpeeds[LAKE_STRIPS][2] = { { 6, 12 }, { 20, 32 }, { 55, 68 }, { 130, 150 } };
/* A lake of clouds (ALSO_HEAPS with `sky`) lies in the level, not in its backdrop: its far shore hardly moves, and its near one goes with the platforms.
 * Where each bank is when the camera is at LakeCamera: bankTop in lake.c. Here: thousandths of the camera's speed. */
static const short lakePaces[LAKE_STRIPS] = { 62, 200, 550, 1000 };
static int InLevel() { return lake && lake->also == ALSO_HEAPS && lake->sky; }
static int Risen(int i) { return ((LakeCamera() - g_pGameState->camY) * lakePaces[i]) / 1000; }
extern "C" int lake_shore() { return InLevel() ? Risen(0) : 0; }
static int Side(int i) {
    if (InLevel()) return lakePaces[i] * 65536 / 1000;
    static const short paces[2][LAKE_STRIPS] = { { 30, 60, 130, 330 }, { 12, 30, 60, 130 } };       /* thousandths; and for those that lie before the still picture */
    if (lake->also == ALSO_HEAPS) return paces[lake->strips[i] == 0][i] * 65536 / 1000;
    return lake->also == ALSO_SKY && lake->sky ? fallSpeeds[i][0] * 65536 / 100 : LayerIn(lake->strips[i])->scrollX; }
static int Sink(int i) { return InLevel() ? lakePaces[i] * 65536 / 1000 : lake->also == ALSO_SKY && lake->sky ? fallSpeeds[i][1] * 65536 / 100 : LayerIn(lake->strips[i])->scrollY; }

/* The lake of Ynt Eggs does not go up and down with the camera. The others do, each strip as the layer whose
 * place it takes, and the sludge as its furthest crust. */
static int StripDown(int i) {
    LayerDef *d = LayerIn(lake->strips[i]);
    if (InLevel()) return Risen(i);
    /* In a wood its ground, which is seen at the bottom of the level */
    if (lake->also == ALSO_WOODS) return 210 + 7 * i + (((g_pGameState->levelBottom - 240 - g_pGameState->camY) * d->scrollY) >> 16);
    return lake->also ? -((g_pGameState->camY * Sink(i)) >> 16) : 0;
}
static int Down() { return lake->also >= ALSO_WATER ? -((g_pGameState->camY * LayerIn(lake->strips[0])->scrollY) >> 16) : 0; }
static void Water() {
    VapourWater with;
    with.count = 0;
    if (pourCount) {                        /* rings where the streams go in */
        VapourSteam &s = with.from[with.count++];
        GameState *g = g_pGameState;
        s.count = s.r = s.g = s.b = 0;
        s.wide = 4;
        for (int i = 0; i < pourCount && s.count < STEAMS; i++) {
            int x = pours[i].x - g->camX;
            if (x < -160 || x > 480) continue;
            s.x[s.count] = x;
            s.seed[s.count++] = i * 17;
            s.foot = pours[i].y - g->camY;
        }
    }
    vapour_water(lake, &with, Down(), g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
}
/* At the bottom of the level they lie where they always did. The game sets the place of a layer in each step, but not
 * while it is paused: from there, once. */
static void Deeper(int i) {
    Drawable *d = deep[i].layer;
    if (d->drawY != deep[i].set) d->drawY = deep[i].set = d->drawY + deep[i].down;
}
static void Ribbons(int i) {
    GameState *g = g_pGameState;
    LayerDef *d = LayerIn(ribbons[i].how->layer);
    /* The larger, the slower: a third of the level's own speed. */
    int x = ((g->camX * d->scrollX) >> 16) - (s32)(g->frame * d->speedX) / 24;
    int y = ((g->camY * d->scrollY) >> 16) - (s32)(g->frame * d->speedY) / 24;
    vapour_wisps(ribbons[i].how, x, y, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
/* The backdrop of Worm Graveyard has no tiles where it is dark, and black shows there; but its own dark is not as dark. */
extern "C" int lake_back(int level, int colour) {
    enum { DARK = 4 };
    (void)level;                            /* of a map it is another */
    return levelNow == 23 && colour < DARK && vapour_also_wanted() ? DARK : colour;
}
/* The sky between the plants is the colour behind all layers. It goes with the tints, or what is far would be lighter than it. */
enum { GARDEN = 11, BEFORE_ALL = 9000 };        /* the HUD */
static int Light() { return There() && levelNow == GARDEN ? vapour_garden_light() : 64; }
static int Lit(int colour) { colour = colour * Light() / 64; return colour > 255 ? 255 : colour; }
/* Where the original left the sprites much darker than the ground they stand on: the ground's tint, for them. */
static const struct { unsigned char level, stage, tint[3]; } spritesAt[] = {
    { 16, 5, { 109, 93, 93 } },                 /* Monk Rushmore, before the sun: the clouds were lit, and he was not */
};
static const unsigned char *Sprites() {
    for (int i = 0; i < (int)COUNT(spritesAt); i++)
        if (spritesAt[i].level == levelNow && spritesAt[i].stage == stageNow && There() && vapour_beams_wanted()) return spritesAt[i].tint;
    return 0;
}
extern "C" void lake_tone(void *item) {
    static int ends;                            /* its end is queued: the HUD is before it */
    Drawable *d = (Drawable *)item;
    GameState *g = g_pGameState;
    int light = Light();
    if ((light > 64 || Sprites()) && !ends && (!d || d->z < BEFORE_ALL)) {
        vapour_tone(0, 0, 0, 0, 0, 0, SCREEN->frame->ot, SCREEN->buffer);
        ends = 1;
    }
    if (d) return;
    if (ends) vapour_tone(light, Sprites(), 1, Lit(g->back[0]), Lit(g->back[1]), Lit(g->back[2]), SCREEN->frame->ot, SCREEN->buffer);
    ends = 0;
}
static void Falls() {
    GameState *g = g_pGameState;
    LayerDef *d = LayerIn(0);
    vapour_falls(falls, g->camX, g->camY, d->scrollX, d->scrollY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static VapourBody bodies[BODIES];
static int bodyCount;
extern "C" int lake_lifts(short *x, short *wide) {
    int n = 0;
    *wide = 9;
    if (Steams()) {
        LayerDef *d = LayerIn(steams->near);        /* he is lifted where it is when it is in the middle of the screen */
        *wide = 26;
        for (int i = 0; i < steamCount[1] && n < MAX_LIFTS; i++) {
            int at = 160 + (steamAt[1][i] - 160) * 65536 / d->scrollX - g_pGameState->camX;
            if (at > -200 && at < 520) x[n++] = at;
        }
        return n;
    }
    if (!woods || !Shown()) return 0;
    for (int i = 0; i < liftCount && n < MAX_LIFTS; i++) {
        int at = liftAt[i] - g_pGameState->camX;
        if (at > -200 && at < 520) x[n++] = at;
    }
    return n;
}
extern "C" int lake_rains() { return ((woods && woods->rainNear) || snow) && Shown(); }
extern "C" int lake_bodies(VapourBody *out) {
    for (int i = 0; i < bodyCount; i++) out[i] = bodies[i];
    return bodyCount;
}
extern "C" void lake_dry() { bodyCount = 0; }
extern "C" void lake_body(int x, int y, int w, int h) {
    if (w < 6 || h < 6 || w > 200 || h > 200 || x + w < -200 || x > 600 || bodyCount == BODIES) return;
    VapourBody &b = bodies[bodyCount++];
    b.x = x;
    b.y = y;
    b.w = w;
    b.h = h;
}
static void Woods(void *grid) {
    GameState *g = g_pGameState;
    if (woods->lifts != NO_STRIP && grid == woodGrids[woods->lifts]) vapour_lifts(woods, vapour_air(), liftAt, liftCount, g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
    if (woods->rainFar && grid == woodGrids[woods->rainFar]) vapour_rain(0, woods, 0, 0, g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
    if (woods->rainNear && grid == woodGrids[woods->rainNear]) vapour_rain(1, woods, bodies, bodyCount, g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
/* The colours of one tile, from the video memory; what is see-through is 0. */
static void Dots(const TileInfo *t, u16 *out) {
    u16 dots[16 * 10], colours[256];
    VramRect r;
    int deep = (t->tpage >> 7 & 3) == 1;
    r.x = ((t->tpage & 15) << 6) + (t->u >> (deep ? 1 : 2));
    r.y = (t->tpage >> 4 & 1) << 8 | (t->tpage >> 11 & 1) << 9 | t->v;
    r.w = deep ? 9 : 5;
    r.h = 16;
    StoreImage(&r, dots);
    r.x = (t->clut & 63) << 4;
    r.y = t->clut >> 6;
    r.w = deep ? 256 : 16;
    r.h = 1;
    StoreImage(&r, colours);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++)
        *out++ = colours[deep ? dots[y * 9 + ((x + (t->u & 1)) >> 1)] >> (((x + t->u) & 1) * 8) & 255
                              : dots[y * 5 + ((x + (t->u & 3)) >> 2)] >> (((x + t->u) & 3) * 4) & 15];
}
/* The colour of what stands furthest away, more that of its light parts than of its dark ones, for haze lightens; with the background where it has holes. */
static void HazeColour() {
    GameState *g = g_pGameState;
    int number = haze.strips[haze.strips[0] == NO_STRIP], sum[3] = { 0, 0, 0 }, n = 0, i, k;
    LayerDef *d = LayerIn(number);
    u16 *map = TilesIn(number);
    int all = d->area.r * d->area.b, step = all / 90 + 1;
    int tint[3] = { d->tint.r, d->tint.g, d->tint.b };
    for (i = step / 2; i < all; i += step) {
        int tile = map[i] & 0xFFF;
        u16 dots[256];
        if (tile && tile < g->tileCount) Dots(&g->tiles[tile], dots);
        else for (k = 0; k < 256; k++) dots[k] = 0;
        for (k = 0; k < 256; k += 5) {
            int dot[3], light = 4;
            for (int c = 0; c < 3; c++) light += dot[c] = dots[k] ? (dots[k] >> (5 * c) & 31) * 255 / 31 * tint[c] / 128 : g->back[c];
            for (int c = 0; c < 3; c++) sum[c] += dot[c] * light / 16;
            n += light;
        }
    }
    int most = 1, lift = 100;
    for (i = 0; i < 3; i++) {
        sum[i] = n >= 16 ? sum[i] / (n / 16) : 0;
        if (sum[i] > most) most = sum[i];
    }
    if (most < 30) lift = 3000 / most > 300 ? 300 : 3000 / most;       /* haze is never quite black */
    for (i = 0; i < 3; i++) {
        int c = sum[i] * lift / 100;
        if (c > 210) c = 210;
        haze.deep[i] = c * 9 / 10;
        (i == 0 ? haze.r : i == 1 ? haze.g : haze.b) = c * 40 / 255;
    }
    hazeColour = 1;
}
/* What a layer shows now, from the video memory: red lowest, with `solid` added where there is something, and 0 elsewhere. */
static void Picture(int number, u32 *picture, u32 solid) {
    GameState *g = g_pGameState;
    LayerDef *d = LayerIn(number);
    u16 *map = TilesIn(number);
    int wide = d->area.r * 16;
    for (int row = 0; row < d->area.b; row++) for (int col = 0; col < d->area.r; col++) {
        int tile = map[row * d->area.r + col] & 0xFFF;
        const TileInfo *t = tile && tile < g->tileCount ? &g->tiles[tile] : 0;
        u16 dots[256];
        if (t) Dots(t, dots);
        for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) {
            u32 c = t ? dots[y * 16 + x] : 0;
            if (c) c = (c & 31) * 2106 >> 8 | (c >> 5 & 31) * 2106 >> 8 << 8 | (c >> 10 & 31) * 2106 >> 8 << 16 | solid;
            picture[(row * 16 + y) * wide + col * 16 + x] = c;
        }
    }
}
/* The painted clouds, for the banks of the lake. */
static void CutClouds() {
    for (int i = 0; i < PAINTINGS; i++) {
        LayerDef *d = LayerIn(i);
        u32 *picture = (u32 *)vapour_painting(i, d->area.r * 16, d->area.b * 16);
        if (picture) Picture(i, picture, 255u << 24);
    }
}
static void CutFlakes(int near, int number) {
    enum { WIDE = 21 * 16, HIGH = 16 * 16 };
    u32 *picture = (u32 *)vapour_flakes_room(HIGH * WIDE);
    if (!picture) return;
    LayerDef *d = LayerIn(number);
    if (d->area.r * 16 > WIDE || d->area.b * 16 > HIGH) return;
    Picture(number, picture, 0);
    vapour_flakes(near, picture, d->area.r * 16, d->area.b * 16);
}
static void Snow(int near) {
    GameState *g = g_pGameState;
    int number = near ? snow->near : snow->far;
    LayerDef *d = LayerIn(number);
    if (!vapour_has_flakes(near)) CutFlakes(near, number);
    vapour_snow(near, g->camX, g->camY, d->scrollX, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
/* They go a little slower and faster than the level, as they always did. */
static void Steam(int near) {
    GameState *g = g_pGameState;
    LayerDef *d = LayerIn(near ? steams->near : steams->far);
    short x[8];
    for (int i = 0; i < steamCount[near]; i++) x[i] = steamAt[near][i] - ((g->camX * d->scrollX) >> 16) + g->camX;
    vapour_steams(near, steams->far == NO_STRIP, vapour_air(), x, steamCount[near], g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static void Birds(int near) {
    GameState *g = g_pGameState;
    const VapourBirds *f = near == 2 ? bees : near ? nearBirds : birds;
    LayerDef *d = LayerIn(f->layer);
    vapour_birds(near, f, g->camX, g->camY, d->scrollX, d->scrollY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static void Before(void *grid);
/* What is before a layer. The birds are behind all of that, for they are far away. */
extern "C" void lake_draw(void *grid) {
    if (!grid || !Here()) return;
    vapour_follow(grid);
    Before(grid);
    vapour_follow(0);
    if (!vapour_birds_wanted()) return;
    if (grid == nearBirdGrid) Birds(1);
    if (grid == beeGrid) Birds(2);
    if (grid == birdGrid) Birds(0);
}
static int Blooms() { return levelNow == GARDEN && lake && lake->also == ALSO_HAZE; }
/* The later it is, the less pollen there is, and the more fireflies: for each part, in percent. */
static void Pollen(int row) {
    static const u8 flies[7] = { 0, 0, 0, 0, 25, 80, 100 }, pollen[7] = { 100, 100, 100, 100, 80, 0, 0 };
    GameState *g = g_pGameState;
    int part = beams_here() && stageNow < 7 ? stageNow : 0;
    if (flies[part]) vapour_fireflies(row, flies[part], g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
    if (pollen[part]) vapour_pollen(row, vapour_garden_light() * pollen[part] / 100, g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static void Strip(const VapourLake *how, int i) {
    if (InLevel() && !vapour_has_paintings()) CutClouds();
    vapour_follow(strips[i]);
    vapour_lake(how, i, StripDown(i), lake->also ? Sink(i) : 0, Side(i), g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
}
static int Nearer(int i) { return lake->also == ALSO_HEAPS && i == LAKE_STRIPS - 1 && lake->strips[i] && strips[i]; }
/* Through the towers, from the right to the left as the wind goes. The same three stand in both parts: x, y is how much further one is. */
#define AT(px, py, wide) { (short)(px), (short)(py), wide }
/* in over the ledge, along the floor, and down over the sill */
#define OVER(x, y) 10, 6, 0, { AT(x + 196, y + 462, 9), AT(x + 184, y + 432, 10), AT(x + 170, y + 414, 9), AT(x + 148, y + 409, 8), AT(x + 124, y + 408, 7), \
    AT(x + 98, y + 410, 8), AT(x + 80, y + 413, 8), AT(x + 70, y + 424, 8), AT(x + 72, y + 448, 9), AT(x + 80, y + 480, 11) }
/* in at the door, up the wall at the back, and out of the window */
#define THROUGH(x, y) 11, 8, 0, { AT(x + 660, y + 540, 9), AT(x + 640, y + 517, 10), AT(x + 612, y + 508, 9), AT(x + 580, y + 507, 8), AT(x + 554, y + 502, 8), \
    AT(x + 541, y + 484, 8), AT(x + 526, y + 474, 7), AT(x + 502, y + 476, 7), AT(x + 480, y + 476, 7), AT(x + 464, y + 462, 8), AT(x + 456, y + 428, 11) }
/* in over the ledge, along the floor, up the wall and along under the ceiling */
#define UP(x, y) 11, 0, 0, { AT(x + 1096, y + 548, 9), AT(x + 1088, y + 520, 10), AT(x + 1070, y + 508, 9), AT(x + 1046, y + 507, 8), AT(x + 1010, y + 508, 8), \
    AT(x + 976, y + 507, 8), AT(x + 950, y + 500, 9), AT(x + 942, y + 474, 9), AT(x + 946, y + 444, 8), AT(x + 966, y + 430, 8), AT(x + 1004, y + 428, 9) }
/* and now and then from there down again, into where it came from */
#define AGAIN(x, y) 8, 0, 1, { AT(x + 952, y + 438, 6), AT(x + 966, y + 431, 6), AT(x + 988, y + 435, 6), AT(x + 1001, y + 453, 5), \
    AT(x + 999, y + 476, 5), AT(x + 986, y + 494, 6), AT(x + 966, y + 503, 6), AT(x + 948, y + 497, 6) }
static const VapourStream streamsAt[] = {
    { 10, 5, 100, 112, 132, OVER(0, 0) }, { 10, 5, 100, 112, 132, THROUGH(0, 0) }, { 10, 5, 100, 112, 132, UP(0, 0) },
    { 10, 5, 100, 112, 132, AGAIN(0, 0) },
    { 10, 2, 66, 60, 56, THROUGH(-352, -144) }, { 10, 2, 66, 60, 56, OVER(480, 0) }, { 10, 2, 66, 60, 56, THROUGH(1776, -32) }, { 10, 2, 66, 60, 56, UP(2592, 206) },
    { 10, 2, 66, 60, 56, AGAIN(2592, 206) },
};
static void Streams(int outside) {
    GameState *g = g_pGameState;
    for (int i = 0; i < (int)COUNT(streamsAt); i++) {
        static VapourStream each[COUNT(streamsAt)];
        if (streamsAt[i].level != levelNow || streamsAt[i].stage != stageNow || (outside && !streamsAt[i].outside)) continue;
        each[i] = streamsAt[i];
        if (outside) {                              /* there the night does not get to it, as to the nearest bank */
            beams_tone(&each[i].r);
            each[i].r = each[i].r * 4 / 5;
            each[i].g = each[i].g * 3 / 4;
            each[i].b = each[i].b * 3 / 5;
        }
        vapour_stream(i, &each[i], outside, g->camX, g->camY, g->frame, SCREEN->frame->ot, SCREEN->buffer);
    }
}
extern "C" void lake_ground() { if (Here() && InLevel() && Shown()) Streams(0); }
extern "C" void lake_front(void *item) {
    static u8 done;
    if (!item) done = 0;
    if (!item || done || ((Drawable *)item)->z >= BEFORE_ALL) return;
    done = 1;
    /* A sea of clouds is one scene, with its sky and its mountain. */
    int whole = Here() && lake && lake->also == ALSO_HEAPS && Shown();
    vapour_whole(whole && shroud);
    /* Its nearest bank is before the level, and so before the shadows that it throws. */
    if (whole && Nearer(LAKE_STRIPS - 1)) {
        static VapourLake near;                 /* the light of the night does not get to it, so it has to have that itself */
        near = *lake;
        beams_tone(near.deep);
        beams_tone(&near.r);
        if (InLevel() && near.r < lake->r) {     /* and what shines through those behind it does not get to it either */
            near.r = near.r * 3 / 2;
            near.g = near.g * 3 / 2;
            near.b = near.b * 3 / 2;
        }
        Strip(&near, LAKE_STRIPS - 1);
        vapour_follow(0);
        if (InLevel()) Streams(1);
    }
    if (Here() && Blooms() && Shown()) Pollen(POLLEN_FRONT);
}
static void Before(void *grid) {
    int i;
    if (deepCount && deepNow != vapour_also_wanted()) Speeds();
    for (i = 0; deepNow && i < deepCount; i++) if (deep[i].layer == grid) Deeper(i);
    if (vapour_also_wanted()) {
        for (i = 0; i < ribbonCount; i++) if (ribbons[i].layer == grid) Ribbons(i);
    }
    for (i = 0; i < 2; i++) if (steamGrids[i] == grid && Steams()) Steam(i);
    if (falls && grid == fallsGrid && vapour_also_wanted()) Falls();
    if (lid && lake && grid == lidGrid && vapour_also_wanted())
        vapour_lid(lake, LayerIn(lid->layer)->area.t * 16 + ((Drawable *)grid)->drawY, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    if (shroud && lake && (grid == shroudGrids[0] || grid == shroudGrids[1]) && vapour_also_wanted()) {
        int front = grid == shroudGrids[1];
        LayerDef *d = LayerIn(shroud->layer);
        if (front) {                            /* the mountain is drawn first, from front to back */
            /* Not where a layer is that drifts by itself: that starts over after its length, and all of them would leap. */
            shroudX = shroud->alone ? -((g_pGameState->camX * Side(0)) >> 16) : d->area.l * 16 + ((Drawable *)grid)->drawX;
            shroudY = (shroud->alone ? 144 + lake->down : d->area.t * 16) + ((Drawable *)grid)->drawY;
        }
        vapour_shroud(lake, front, shroud->alone, shroudX, shroudY, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    }
    if (!lake) return;
    if (grid == still && lake->also >= ALSO_WATER && lake->also < ALSO_WOODS && vapour_also_wanted()) Water();
    if (!Shown()) return;
    if ((lake == &haze || (lake == &ownLake && ownAuto)) && !hazeColour) {
        HazeColour();
        for (int i = 0; i < 3; i++) ownLake.deep[i] = haze.deep[i] * 9 / 8 + 8 > 220 ? 220 : haze.deep[i] * 9 / 8 + 8;
        ownLake.r = haze.r + 6;
        ownLake.g = haze.g + 5;
        ownLake.b = haze.b + 5;
    }
    const VapourLake *how = lake;
    static VapourLake lit;                      /* its haze is as bright as what it is before */
    if (Light() > 64) {
        lit = *lake;
        for (i = 0; i < 3; i++) lit.deep[i] = Lit(lit.deep[i]);
        lit.r = Lit(lit.r);
        lit.g = Lit(lit.g);
        lit.b = Lit(lit.b);
        how = &lit;
    }
    vapour_follow(0);                           /* the weather is here, not far away */
    if (woods) Woods(grid);
    if (snow && (grid == woodGrids[snow->far] || grid == woodGrids[snow->near])) Snow(grid == woodGrids[snow->near]);
    for (i = LAKE_STRIPS - 1; i >= 0; i--)     /* the last that is added is behind the others */
        if (strips[i] == grid && !Nearer(i)) {
            if (Blooms()) Pollen(i);
            Strip(how, i);
        }
}
