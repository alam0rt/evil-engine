/* Lights in the backdrop that throw shadows (pc/beams.c), and where they are. */
#include "game.hh"
#include "screen.hh"
#include "events.h"
#include "vapour.h"

extern "C" const VapourBeam vapour_beamsOf[] = {
    /* level, stage, x, y, which way it goes, size, fade, body; colour; reach, dark; haze in the dark; sun */
    /* Evil Engine #9, each in the colours of its backdrop. Part 1: gold, from above. */
    { 25, 1, 154, 14, -14, 100, 2, 230, 30, 135, 74, 18, 330, 34, 14, 8, 1, 20 },
    /* Part 2: only the glass on the right glows, green. */
    { 25, 2, 318, 88, -100, 48, 3, 200, 34, 52, 36, 5, 330, 40, 10, 6, 1, 55 },
    { 25, 3, 238, 46, -55, 100, 2, 230, 30, 190, 72, 20, 430, 34, 17, 4, 0, 0 },    /* Part 3: between the teeth */
    /* Part 4: he has gone on to the right, and it is far behind him now. */
    { 25, 4, 34, 82, 100, 36, 2, 260, 24, 150, 52, 11, 420, 40, 20, 5, 0, 100 },
    /* Part 5: another one, low on the right, and he runs towards it. */
    { 25, 5, 302, 186, -100, -42, 2, 240, 40, 100, 9, 8, 380, 34, 14, 1, 2, 45 },
    /* Monk Rushmore, part 5: the sun behind the gap in the clouds, so it shines towards us. */
    { 16, 5, 212, 58, -30, 100, 6, 230, 45, 62, 35, 8, 190, 64, 5, 2, 2, 0, 0, 0, 1 },
    /* The other parts, but for the one in the rain: the sun is high above, on the side that the clouds are painted lit from. */
    { 16, 1, 0, 0, 26, 100, 9, 170, 0, 110, 104, 88, 0, 72, 0, 0, 1, 0, 0, 100 },
    { 16, 2, 0, 0, 26, 100, 9, 170, 0, 52, 106, 26, 0, 72, 0, 0, 0, 0, 0, 100 },
    { 16, 3, 0, 0, 26, 100, 9, 170, 0, 116, 84, 66, 0, 72, 0, 0, 1, 0, 0, 100 },
    { 16, 6, 0, 0, 26, 100, 9, 170, 0, 110, 104, 88, 0, 72, 0, 0, 1, 0, 0, 100 },
    /* Elevated Structure of Terror: a day goes by. The sun is large in the haze, up on the right, where the towers are painted lit from.
     * By day it is soft: the painted colours count, and shadows are only hinted at. */
    { 10, 1, 214, 8, -100, 62, 3, 160, 34, 62, 54, 38, 480, 84, 4, 6, 10, 50, 0, 0, 1, 100 },
    { 10, 2, 252, 14, -100, 62, 3, 180, 35, 66, 52, 33, 450, 82, 5, 6, 10, 52, 0, 0, 1, 100 },
    { 10, 3, 286, 24, -100, 62, 3, 200, 36, 76, 53, 28, 420, 79, 5, 6, 9, 56, 0, 0, 1, 100 },
    /* It sets, red and low, */
    { 10, 4, 296, 112, -100, 40, 3, 240, 42, 98, 38, 15, 330, 68, 9, 5, 12, 75, 0, 0, 1, 100, 78, 58, 62 },
    /* and at last there is the moon, over a lake of clouds. */
    { 10, 5, 246, 121, -100, 62, 3, 200, 32, 40, 52, 82, 300, 62, 2, 3, 7, 55, 0, 0, 1, 100, 26, 30, 47, 72 },
    /* The Castle: a small pale light somewhere behind the fog, as on its loading picture. It shines towards us, and all that stands before it has a warm edge.
     * In part 2 the great red one is painted, and it is that which shines. */
    { 20, 1, 186, 44, -100, 62, 3, 220, 11, 56, 27, 13, 170, 88, 5, 0, 0, 100, 0, 0, 1, 100, 0, 0, 0, 0, 116, 14, 9 },
    { 20, 2, 160, 96, -100, 62, 3, 220, 60, 52, 17, 10, 170, 88, 5, 0, 0, 5, 0, 0, 1, 100, 0, 0, 0, 0, 116, 14, 9 },
    { 20, 3, 226, 40, -100, 62, 3, 220, 11, 56, 27, 13, 170, 88, 5, 0, 0, 100, 0, 0, 1, 100, 0, 0, 0, 0, 116, 14, 9 },
    { 20, 4, 206, 50, -100, 62, 3, 220, 11, 56, 27, 13, 170, 88, 5, 0, 0, 100, 0, 0, 1, 100, 0, 0, 0, 0, 116, 14, 9 },
    { 20, 5, 250, 46, -100, 62, 3, 220, 11, 56, 27, 13, 170, 88, 5, 0, 0, 100, 0, 0, 1, 100, 0, 0, 0, 0, 116, 14, 9 },
    /* Ynt Death Garden: only a little, the way of the rays that its haze has. The sun goes down from part to part, and 5 and 6 are dusk and night. */
    { 11, 1, 0, 0, -62, 100, 9, 170, 0, 74, 78, 26, 0, 80, 0, 0, 0, 0, 0, 35 },
    { 11, 2, 0, 0, -62, 100, 9, 170, 0, 82, 74, 26, 0, 78, 0, 0, 0, 0, 0, 38, 0, 0, 96, 86, 72 },
    { 11, 3, 0, 0, -62, 100, 9, 170, 0, 100, 70, 22, 0, 74, 0, 0, 0, 0, 0, 42, 0, 0, 92, 70, 54 },
    { 11, 4, 0, 0, -62, 100, 9, 170, 0, 104, 52, 24, 0, 70, 2, 0, 3, 0, 0, 40, 0, 0, 76, 48, 52 },
    { 11, 5, 0, 0, -62, 100, 9, 170, 0, 40, 44, 66, 0, 70, 2, 3, 9, 0, 0, 35, 0, 0, 40, 40, 70 },
    { 11, 6, 0, 0, -62, 100, 9, 170, 0, 24, 36, 64, 0, 70, 1, 2, 6, 0, 0, 35, 0, 0, 27, 34, 62 },
    /* Shards: between the crystals, where the level has flat wedges. Part 4 has none. */
    { 19, 1, 0, 0, 58, 80, 2, 200, 0, 24, 29, 92, 230, 66, 1, 2, 7, 0, 2 },
    { 19, 2, 0, 0, 58, 80, 2, 200, 0, 24, 29, 92, 230, 66, 1, 2, 7, 0, 2 },
    { 19, 3, 0, 0, 58, 80, 2, 200, 0, 24, 29, 92, 230, 66, 1, 2, 7, 0, 2 },
    { 19, 5, 0, 0, 58, 80, 2, 200, 0, 24, 29, 92, 230, 66, 1, 2, 7, 0, 2 },
    { 19, 6, 0, 0, 58, 80, 2, 200, 0, 24, 29, 92, 230, 66, 1, 2, 7, 0, 2 },
};
extern "C" const int vapour_beamCount = sizeof(vapour_beamsOf) / sizeof(vapour_beamsOf[0]);

/* What shines besides all that is in vapour_shines.cc, but too little to light a room: the same rows. */
static const VapourShine small[] = {
    { 0xE8628689, 0, 99, 1, 42, 40, 105, 22 },      /* green bullets to be taken: their middle glows */
};

enum { BEFORE_ALL = 9000 };             /* the HUD */
static const VapourBeam *beam;
static void *backdrop, *flat;            /* flat: the layer that shafts take the place of */
static int flatNumber, beamDrawn, glowCount;
static VapourGlow glowList[MAX_GLOWS];
static void *slow[8];                   /* the layers that are far away: they move slower than the level */
static int slowCount;

extern "C" void beams_stage(int level, int stage) {
    beam = 0;
    backdrop = flat = 0;
    slowCount = 0;
    beamDrawn = 4;                          /* nothing yet */
    for (int i = 0; i < vapour_beamCount; i++) if (vapour_beamsOf[i].level == level && vapour_beamsOf[i].stage == stage) beam = &vapour_beamsOf[i];
}
extern "C" void beams_layer(int number, int own, void *grid) {
    if (number == 0) backdrop = grid;
    if (g_pGameState->level.Layer(own)->scrollX < 0x10000 && slowCount < 8) slow[slowCount++] = grid;
    if (!beam || !beam->shafts || number != beam->shafts) return;
    flat = grid;
    flatNumber = own;
}
extern "C" int beams_here() {
    GameState *g = g_pGameState;
    return beam && backdrop && g && !evil_demo_plain(g->demo) && g->level.tileHeader && !g->deathShown && vapour_beams_wanted();
}
extern "C" int beams_hides(void *grid) { return grid && grid == flat && beams_here(); }
static const VapourShine *Shines(const VapourShine *s, int count, Entity *e) {
    for (; count; s++, count--) if (s->sprite == e->spriteId && e->frame >= s->first && e->frame <= s->last) return s;
    return 0;
}
extern "C" void beams_see(void *entity) {
    enum { WIDEST = 64 };                   /* of an explosion only the middle is clear */
    Entity *e = (Entity *)entity;
    const VapourShine *s = Shines(small, sizeof(small) / sizeof(small[0]), e);
    int part = s ? 100 : 50;
    if (!s) s = Shines(vapour_shines, vapour_shineCount, e);
    if (!s || glowCount == MAX_GLOWS) return;
    int left = e->flipX ? -e->box.l - e->box.r : e->box.l, top = e->flipY ? -e->box.t - e->box.b : e->box.t;
    int w = e->box.r * (e->scaleX >> 8) >> 8, h = e->box.b * (e->scaleY >> 8) >> 8;
    int x = e->WorldX() - g_pGameState->camX + (left * (e->scaleX >> 8) >> 8), y = e->WorldY() - g_pGameState->camY + (top * (e->scaleY >> 8) >> 8);
    if (w > WIDEST) { x += (w - WIDEST) / 2; w = WIDEST; }
    if (h > WIDEST) { y += (h - WIDEST) / 2; h = WIDEST; }
    VapourGlow *g = &glowList[glowCount++];
    g->x = x;
    g->y = y;
    g->w = w;
    g->h = h;
    g->reach = s->reach * part / 100;
    g->r = s->r;
    g->g = s->g;
    g->b = s->b;
}
extern "C" void beams_begin() { glowCount = 0; }
extern "C" void beams_tone(unsigned char *rgb) {
    if (!beam || !beam->toneR || !beams_here()) return;
    rgb[0] = rgb[0] * beam->toneR / 100;
    rgb[1] = rgb[1] * beam->toneG / 100;
    rgb[2] = rgb[2] * beam->toneB / 100;
}
/* The moon stands on the horizon. */
static const VapourBeam *Now() {
    static VapourBeam low;
    if (!beam->moon) return beam;
    low = *beam;
    low.y += lake_shore();
    return &low;
}
enum { BEHIND, FAR, GROUND, ALL };      /* as in the port's surface.h */
static void Add(int what) {
    GameState *g = g_pGameState;
    vapour_beams(Now(), backdrop, glowList, glowCount, what, SCREEN->frame->ot, SCREEN->buffer);
    if (what != ALL || !flat) return;
    LayerDef *d = g->level.Layer(flatNumber);
    vapour_shafts(((g->camX * d->scrollX) >> 16) - d->area.l * 16, ((g->camY * d->scrollY) >> 16) - d->area.t * 16, d->w * 16, d->scrollX, d->scrollY, g->frame, SCREEN->buffer);
}
/* In the open air, only layers that are far away: a tower has tiles behind its ground, too. */
static int Far(void *item) {
    if (!beam->sky) return 1;
    for (int i = 0; i < slowCount; i++) if (slow[i] == item) return 1;
    return 0;
}
/* What is queued first is drawn last. */
extern "C" void beams_before(void *item, void *ground) {
    Drawable *d = (Drawable *)item;
    if (!d) beamDrawn = ALL + 1;
    if (!d && beams_here() && beam->moon) vapour_moon(backdrop, beam->x, Now()->y, beam->moon, SCREEN->frame->ot, SCREEN->buffer);     /* behind all else */
    if (!d || d->z >= BEFORE_ALL || !ground || !beams_here()) return;
    if (beamDrawn == ALL + 1) { Add(ALL); beamDrawn = ALL; }
    if (beamDrawn == GROUND && Far(item)) { Add(FAR); beamDrawn = FAR; }        /* the ground is before this one */
    if (item == ground) { Add(GROUND); beamDrawn = GROUND; }
    if (item == backdrop) Add(BEHIND);
}
