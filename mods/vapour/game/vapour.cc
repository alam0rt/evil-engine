#include "game.hh"
#include "screen.hh"
#include "vapour.h"

/* Only remember the last placement. Never follow a saved entity pointer. */
struct Track {
    Entity *owner;
    short x, y, frame, top;
};
enum { MAX_TRACKS = 32, MAX_HIDDEN = 4 };
struct Tracks {
    int count;
    Track list[MAX_TRACKS];
};
static Tracks tracks[2];
static Tracks *now, *last;
static VapourField fog;
static const VapourPlace *place;
static void *hidden[MAX_HIDDEN];
static int hiddenCount;
int vapour_collect;
static int enabled;

/* The memory of the last stage's layers and sprites is used again for others. */
extern "C" void vapour_stage(int level, int stage) {
    hiddenCount = 0;
    enabled = 0;
    now = 0;
    place = 0;
    for (int i = 0; i < vapour_placeCount; i++)
        if (vapour_places[i].level == level && vapour_places[i].stage == stage) place = &vapour_places[i];
    if (!place) place = vapour_elsewhere();
}

extern "C" void vapour_layer(int number, void *grid) {
    if (place && number < 32 && (place->hide >> number & 1) && hiddenCount < MAX_HIDDEN) hidden[hiddenCount++] = grid;
}

extern "C" int vapour_hides(void *grid) {
    if (enabled)
        for (int i = 0; i < hiddenCount; i++) if (hidden[i] == grid) return 1;
    return 0;
}

extern "C" void vapour_begin(void *world) {
    GameState *g = g_pGameState;
    enabled = place && g && g == world && !g->demo && g->level.tileHeader && vapour_wanted();
    vapour_collect = enabled && !g->paused;
    if (!enabled) {
        now = 0;
        return;
    }
    if (!vapour_collect) return;
    last = now;
    now = now == tracks ? tracks + 1 : tracks;
    now->count = 0;
    if (g->frame != fog.time + 1) last = 0;
    fog.time = g->frame;
    fog.x = g->camX;
    fog.y = g->camY;
    fog.r = place->r;
    fog.g = place->g;
    fog.b = place->b;
    fog.count = 0;
}

extern "C" void vapour_sprite(void *entity) {
    Entity *e = (Entity *)entity;
    if (e->parallax != 0x10000 || e->parallaxY != 0x10000) return;
    const VapourCue *cue = 0;
    for (int c = 0; c < place->cueCount; c++) if (place->cues[c].sprite == e->spriteId) cue = &place->cues[c];
    if ((cue && cue->frame == VAPOUR_CALM) || now->count == MAX_TRACKS || fog.count == MAX_PUFFS) return;
    Track *t = &now->list[now->count++];
    t->owner = e;
    t->x = e->WorldX();
    t->y = e->WorldY();
    t->frame = e->frame;
    t->top = e->box.t;
    if (!last) return;
    for (int i = 0; i < last->count; i++) {
        Track *old = &last->list[i];
        if (old->owner != e) continue;
        int dx = t->x - old->x, dy = t->y - old->y;
        if (dx < -24 || dx > 24 || dy < -24 || dy > 24) return;
        /* Only on entry, even when a picture is held for several steps. */
        int flap = 0;
        if (cue && t->frame != old->frame && (cue->frame == VAPOUR_DROPS ? t->top > old->top + 3 : t->frame == cue->frame))
            flap = cue->down;
        if (!flap && !dx && !dy) return;
        Puff *p = &fog.puffs[fog.count++];
        p->x = t->x - fog.x;
        p->y = t->y - fog.y + (((e->box.t + e->box.b / 2) * e->baseScaleY) >> 16);
        if (flap) p->y -= (cue->lift * e->baseScaleY) >> 16;
        p->dx = dx;
        p->dy = dy;
        p->flap = flap;
        return;
    }
}

extern "C" int vapour_depth(void *world) {
    vapour_collect = 0;
    return enabled && world == g_pGameState && now ? place->depth : 0;
}

extern "C" void vapour_draw() {
    vapour_render(&fog, SCREEN->frame->ot, SCREEN->buffer);
}
