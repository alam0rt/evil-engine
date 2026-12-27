/* Which strips are mist on a lake, and where they are drawn. See include/vapour.h. */
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

#define COUNT(list) (sizeof(list) / sizeof(list[0]))

/* Ynt Eggs: four strips of 16 lines, which drift to the left, the nearer the faster. */
extern "C" const VapourLake vapour_lakes[] = {
    { 14, 1, { 1, 3, 5, 6 }, 0,  20, 48, 39, 144, 152, 206, { 10, 30, 22 }, 0, 92 },
    { 14, 2, { 1, 2, 4, 7 }, 0,  20, 48, 39, 144, 152, 206, { 12, 26, 34 }, 0, 92 },
    { 14, 3, { 1, 2, 3, 6 }, 16, 15, 42, 42, 180, 187, 239, { 2, 10, 18 }, 0, 0 },
    { 14, 4, { 1, 3, 5, 6 }, 0,  32, 45, 26, 126, 152, 239, { 34, 22, 6 }, 0, 74 },
    { 14, 5, { 1, 2, 3, 6 }, 0,  36, 33, 40, 126, 152, 239, { 30, 18, 24 }, 0, 74 },
    /* Monk Rushmore: a sea of clouds. */
    { 16, 1, { 2, 3, 9, 10 }, -6, 40, 45, 50, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0 },
    { 16, 2, { 2, 4, 10, 11 }, -6, 36, 62, 30, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0 },
    { 16, 3, { 2, 4, 10, 11 }, -6, 70, 44, 52, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0 },
    { 16, 6, { 2, 3, 9, 10 }, -6, 40, 45, 50, 0, 0, 0, { 0, 0, 0 }, ALSO_MIST, 0 },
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

/* The level has columns there, as high as the screen. Here a tendril rises from the lake, one where
 * several stood in the same place. */
extern "C" const VapourPlumes vapour_plumes[] = {
    { 14, 2, 5, 18, 200, 100, 100, 100, { 270 } },
    { 14, 2, 6, 29, 222, 100, 100, 100, { 151, 439 } },
    { 14, 3, 4, 18, 210, 100, 100, 100, { 270 } },
    { 14, 3, 5, 29, 226, 100, 100, 100, { 439 } },
    { 14, 3, 9, 38, 238, 100, 100, 100, { 175 } },
    { 14, 5, 4, 18, 200, 105, 62, 98, { 654 } },
    { 14, 5, 5, 29, 222, 105, 62, 98, { 215, 791 } },
    { 14, 5, 8, 38, 236, 105, 62, 98, { 127, 383, 1023, 1263 } },
};
extern "C" const int vapour_plumeCount = COUNT(vapour_plumes);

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
static struct { Drawable *layer; s16 down, set; } deep[STRIPS];
/* What runs out of the pipes in part 1 of the hot dog factory is bright orange, and the sludge is not. */
enum { POUR_LEVEL = 8, POUR_STAGE = 1, POUR_LAYER = 4, POURS = 24 };
static struct { s16 x, y; } pours[POURS];
static int pourCount;
static const VapourFalls *falls;
static void *fallsGrid;
static struct { void *layer; const VapourWisps *how; } ribbons[WISPS];
static void *hidden[16];
static int deepCount, ribbonCount, levelNow, stageNow;

static const VapourLake *lake;
static void *strips[LAKE_STRIPS], *still;
static const VapourPlumes *plumes[PLUME_LAYERS];
static void *columns[PLUME_LAYERS];

extern "C" void lake_stage(int level, int stage) {
    int n = 0;
    deepCount = ribbonCount = pourCount = 0;
    levelNow = level;
    stageNow = stage;
    lake = 0;
    still = fallsGrid = 0;
    falls = 0;
    for (int i = 0; i < (int)COUNT(fallsAt); i++) if (fallsAt[i].level == level && fallsAt[i].stage == stage) falls = &fallsAt[i];
    for (int i = 0; i < LAKE_STRIPS; i++) strips[i] = 0;
    for (int i = 0; i < PLUME_LAYERS; i++) plumes[i] = 0, columns[i] = 0;
    for (int i = 0; i < 16; i++) hidden[i] = 0;
    for (int i = 0; i < vapour_lakeCount; i++)
        if (vapour_lakes[i].level == level && vapour_lakes[i].stage == stage) lake = &vapour_lakes[i];
    for (int i = 0; i < vapour_plumeCount && n < PLUME_LAYERS; i++)
        if (vapour_plumes[i].level == level && vapour_plumes[i].stage == stage) plumes[n++] = &vapour_plumes[i];
}
/* Layers get their speed when a part begins: whether they go with the camera is settled there. */
static const VapourStrip *StripOf(int number) {
    if (stageNow == 4 || stageNow == 5 || !vapour_also_wanted()) return 0;
    if (stageNow == 2 || stageNow == 3) number -= number > 2;
    for (int i = 0; i < STRIPS; i++) if (deepStrips[i].level == levelNow && deepStrips[i].layer == number) return &deepStrips[i];
    return 0;
}
extern "C" int lake_side(int number, int scroll) {
    const VapourStrip *s = StripOf(number);
    return s ? s->side * 65536 / 1000 : scroll;
}
extern "C" int lake_sink(int number, int scroll) {
    const VapourStrip *s = StripOf(number);
    return s ? s->sink * 65536 / 1000 : scroll;
}
static int Pours(int number) {
    return levelNow == POUR_LEVEL && stageNow == POUR_STAGE && number == POUR_LAYER && vapour_also_wanted();
}
extern "C" void *lake_tint(int number, void *tint) {
    static Color sludge[16];
    if (!Pours(number)) return tint;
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
    LayerDef *d = g_pGameState->level.Layer(POUR_LAYER);
    u16 *map = g_pGameState->level.Tilemap(POUR_LAYER);
    int wide = d->area.r, high = d->area.b;
    for (int y = 0; y < high; y++) for (int x = 0; x < wide && pourCount < POURS; x++) {
        if (!map[y * wide + x] || (x + 1 < wide && map[y * wide + x + 1])) continue;
        if (y + 1 < high && (map[(y + 1) * wide + x] || (x + 1 < wide && map[(y + 1) * wide + x + 1]))) continue;
        pours[pourCount].x = (d->area.l + x) * 16 + 8;
        pours[pourCount++].y = (d->area.t + y) * 16 + 10;
    }
}
extern "C" void lake_layer(int number, void *grid) {
    const VapourStrip *strip = StripOf(number);
    if (strip) {
        deep[deepCount].layer = (Drawable *)grid;
        deep[deepCount].set = 0x7FFF;
        deep[deepCount++].down = ((g_pGameState->levelBottom - 245) * (strip->sink * 65536 / 1000)) >> 16;
    }
    if (Pours(number)) FindPours();
    for (int i = 0; i < (int)COUNT(wisps); i++) {
        if (wisps[i].level != levelNow || (wisps[i].stage && wisps[i].stage != stageNow) || wisps[i].layer != number || ribbonCount == WISPS) continue;
        ribbons[ribbonCount].layer = grid;
        ribbons[ribbonCount++].how = &wisps[i];
    }
    if (lake && number == lake->at) still = grid;
    if (falls && number == falls->at) fallsGrid = grid;
    hidden[number & 15] = lake && (lake->hide >> number & 1) ? grid : 0;
    for (int i = 0; lake && i < LAKE_STRIPS; i++) if (lake->strips[i] == number) strips[i] = grid;
    for (int i = 0; i < PLUME_LAYERS; i++) if (plumes[i] && plumes[i]->layer == number) columns[i] = grid;
}
static int Here() {
    GameState *g = g_pGameState;
    return g && !g->demo && g->level.tileHeader;
}
static int Shown() { return Here() && lake && (lake->also ? vapour_also_wanted() : vapour_lake_wanted()); }
extern "C" int lake_hides(void *grid) {
    if (!grid || !Here()) return 0;
    for (int i = 0; i < ribbonCount; i++) if (ribbons[i].layer == grid) return vapour_also_wanted();
    if (!Shown()) return 0;
    if (lake->also) {
        for (int i = 0; i < 16; i++) if (hidden[i] == grid) return 1;
        return 0;
    }
    for (int i = 0; i < LAKE_STRIPS; i++) if (strips[i] == grid) return 1;
    for (int i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) return 1;
    return 0;
}

enum { LEANS = 200 };       /* so far the wind pushes the top of a tendril to a side */
/* With the camera to the sides, as the layer. The lake does not go up and down with it, and so they do not. */
static void Place(int which, VapourSteam &steam) {
    GameState *g = g_pGameState;
    const VapourPlumes *p = plumes[which];
    LayerDef *d = g->level.Layer(p->layer);
    int wrap = d->repeatY ? d->w * 16 : 0, cam = (g->camX * d->scrollX) >> 16, most = STEAMS;
    steam.count = 0;
    steam.wide = p->wide;
    steam.foot = p->foot;
    steam.r = d->tint.r * p->r / 50;
    steam.g = d->tint.g * p->g / 50;
    steam.b = d->tint.b * p->b / 50;
    for (int i = 0; i < PLUMES_MOST && p->x[i]; i++) {
        int x = p->x[i] - cam;
        if (wrap) while (x < -160 - LEANS - 8 * p->wide) x += wrap;
        for (; x < 480 + LEANS + 8 * p->wide && steam.count < most; x += wrap) {
            if (x > -160 - LEANS - 8 * p->wide) {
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
/* The lake of Ynt Eggs does not go up and down with the camera. The others do, each strip as the layer whose
 * place it takes, and the sludge as its furthest crust. */
static int StripDown(int i) { return lake->also ? -((g_pGameState->camY * g_pGameState->level.Layer(lake->strips[i])->scrollY) >> 16) : 0; }
static int Down() { return lake->also >= ALSO_WATER ? -((g_pGameState->camY * g_pGameState->level.Layer(lake->strips[0])->scrollY) >> 16) : 0; }
static void Water() {
    VapourWater with;
    with.count = 0;
    for (int i = 0; i < PLUME_LAYERS; i++) if (plumes[i] && Shown()) Place(i, with.from[with.count++]);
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
    LayerDef *d = g->level.Layer(ribbons[i].how->layer);
    /* The larger, the slower: a third of the level's own speed. */
    int x = ((g->camX * d->scrollX) >> 16) - (s32)(g->frame * d->speedX) / 24;
    int y = ((g->camY * d->scrollY) >> 16) - (s32)(g->frame * d->speedY) / 24;
    vapour_wisps(ribbons[i].how, x, y, g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
/* The backdrop of Worm Graveyard has no tiles where it is dark, and black shows there; but its own dark is not as dark. */
extern "C" int lake_back(int level, int colour) {
    enum { DARK = 4 };
    return level == 23 && colour < DARK && vapour_also_wanted() ? DARK : colour;
}
static void Falls() {
    GameState *g = g_pGameState;
    LayerDef *d = g->level.Layer(0);
    vapour_falls(falls, (g->camX * d->scrollX) >> 16, -((g->camY * d->scrollY) >> 16), g->frame, SCREEN->frame->ot, SCREEN->buffer);
}
extern "C" void lake_draw(void *grid) {
    int i;
    if (!grid || !Here()) return;
    for (i = 0; i < deepCount; i++) if (deep[i].layer == grid) Deeper(i);
    if (vapour_also_wanted()) {
        for (i = 0; i < ribbonCount; i++) if (ribbons[i].layer == grid) Ribbons(i);
    }
    if (falls && grid == fallsGrid && vapour_also_wanted()) Falls();
    if (!lake) return;
    if (grid == still && lake->also != ALSO_MIST && (lake->also ? vapour_also_wanted() : vapour_water_wanted())) Water();
    if (grid == still && lake->sky && vapour_water_wanted()) vapour_sky(lake, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    if (!Shown()) return;
    for (i = 0; i < LAKE_STRIPS; i++)
        if (strips[i] == grid) vapour_lake(lake, i, StripDown(i), lake->also ? g_pGameState->level.Layer(lake->strips[i])->scrollY : 0, g_pGameState->camX, g_pGameState->frame, SCREEN->frame->ot, SCREEN->buffer);
    for (i = 0; i < PLUME_LAYERS; i++) if (columns[i] == grid) Steam(i);
}
