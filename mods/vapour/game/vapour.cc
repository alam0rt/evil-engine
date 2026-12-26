#include "asset_names.hh"
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

/* Only remember the last placement. Never follow a saved entity pointer. */
struct Track {
    Entity *owner;
    short x, y, frame, top;
};
enum { MAX_TRACKS = 32 };
struct Tracks {
    int count;
    Track list[MAX_TRACKS];
};
static Tracks tracks[2];
static Tracks *now, *last;
static VapourField fog;
void *vapour_clouds[2];
int vapour_collect;
static int enabled;

extern "C" void vapour_begin(void *world) {
    GameState *g = g_pGameState;
    enabled = g && g == world && !g->demo && g->level.tileHeader &&
              g->level.Level() == 18 && g->level.Stage() == 1 && vapour_wanted();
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
    fog.r = 46;
    fog.g = 58;
    fog.b = 66;
    fog.count = 0;
}

extern "C" void vapour_sprite(void *entity) {
    Entity *e = (Entity *)entity;
    if (e->parallax != 0x10000 || e->parallaxY != 0x10000 ||
        e->spriteId == SPR_OBJECT_BALL_COLLECT_ONE || e->spriteId == SPR_FX_PICKUP_SPARKLE ||
        now->count == MAX_TRACKS || fog.count == MAX_PUFFS) return;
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
        /* The yellow bird brings its wings down on 3..5 of 10. Only
         * fire on entry, even when a picture is held for several steps. */
        int flap = 0;
        if (t->frame != old->frame) {
            if (e->spriteId == SPR_OBJECT_FLIGHTY_BIRD_FLY && t->frame == 4) flap = 12;
            /* The chute opens wide on 3, then settles. While gliding
             * the wings stay spread and the body leaves a steady wake. */
            if (e->spriteId == SPR_KLAY_FLIGHTY_CHUTE_OPEN && t->frame == 4) flap = 18;
            if (e->spriteId == SPR_SMALL_BIRD_FLY_01 && t->top > old->top + 3) flap = 6;
        }
        if (!flap && !dx && !dy) return;
        Puff *p = &fog.puffs[fog.count++];
        p->x = t->x - fog.x;
        p->y = t->y - fog.y + (((e->box.t + e->box.b / 2) * e->baseScaleY) >> 16);
        if (e->spriteId == SPR_KLAY_FLIGHTY_CHUTE_OPEN && flap) p->y -= (20 * e->baseScaleY) >> 16;
        p->dx = dx;
        p->dy = dy;
        p->flap = flap;
        return;
    }
}

extern "C" int vapour_depth(void *world) {
    vapour_collect = 0;
    return enabled && world == g_pGameState && now ? 800 : 0;
}

extern "C" void vapour_draw() {
    vapour_render(&fog, SCREEN->frame->ot, SCREEN->buffer);
}
