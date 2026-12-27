/* Which lamps there are in this step (vapour_shines.cc), and what they shine on. A lamp gives what is near it back
 * some of the colours that the level's tint takes away (pc/lamps.c). */
#include "game.hh"
#include "screen.hh"
#include "vapour.h"

enum { BEFORE_ALL = 9000 };             /* the HUD */
static VapourLamp lamps[MAX_LAMPS];
static int count, on, still, here, part, turn;
static unsigned at;

/* When there are too many, the weakest has to go. */
static void Add(int x, int y, int sudden, int reach, int r, int g, int b) {
    GameState *s = g_pGameState;
    int sx = x - s->camX, sy = y - s->camY, to = count;
    if (sx < -reach - 200 || sx > SCREEN->w + reach + 200 || sy < -reach || sy > SCREEN->h + reach) return;
    if (count == MAX_LAMPS) {
        to = 0;
        for (int i = 1; i < count; i++) if (lamps[i].r + lamps[i].g + lamps[i].b < lamps[to].r + lamps[to].g + lamps[to].b) to = i;
        if (lamps[to].r + lamps[to].g + lamps[to].b >= (r + g + b) * part / 100) return;
    } else count++;
    VapourLamp *l = &lamps[to];
    l->x = x;
    l->y = y;
    l->sudden = sudden;
    l->reach = reach;
    l->r = r * part / 100;
    l->g = g * part / 100;
    l->b = b * part / 100;
}

extern "C" int lamps_begin(int level, unsigned time, int paused) {
    const VapourDim *d = vapour_dims;
    on = vapour_lamps_wanted();
    if (!on) return 0;
    while (d->level && d->level != level) d++;
    part = d->part;
    if (!paused) count = 0;
    at = time;
    still = paused;
    here = level;
    return on;
}

extern "C" void lamps_see(void *entity) {
    Entity *e = (Entity *)entity;
    if (!on) return;
    for (int i = 0; i < vapour_shineCount; i++) {
        const VapourShine *s = &vapour_shines[i];
        if (s->sprite != e->spriteId || e->frame < s->first || e->frame > s->last) continue;
        int left = e->flipX ? -e->box.l - e->box.r : e->box.l, top = e->flipY ? -e->box.t - e->box.b : e->box.t;
        Add(e->WorldX() + ((left + e->box.r / 2) * (e->scaleX >> 8) >> 8), e->WorldY() + ((top + e->box.b / 2) * (e->scaleY >> 8) >> 8),
            s->sudden, s->reach, s->r, s->g, s->b);
    }
}

static void Nooks() {
    for (DefNode *n = g_pGameState->defs; n; n = n->next) for (int i = 0; i < vapour_nookCount; i++) {
        const VapourNook *k = &vapour_nooks[i];
        if (k->level == here && k->type == n->item->type) Add(n->item->x, n->item->y - k->up, 0, k->reach, k->r, k->g, k->b);
    }
}

/* From front to back, each before it is drawn; the last time with 0. What is queued first is drawn last: so
 * this says how much light there is on all that comes before. */
extern "C" void lamps_before(void *item, void *ground) {
    Drawable *d = (Drawable *)item;
    if (!on || !ground) return;
    if (turn == 0 && (!d || d->z < BEFORE_ALL)) {
        if (!still) Nooks();
        vapour_lamps(lamps, count, turn++, at, g_pGameState->camX, g_pGameState->camY, SCREEN->frame->ot, SCREEN->buffer);
    }
    if (turn == 1 && (!d || d->z < ((Drawable *)ground)->z))
        vapour_lamps(lamps, count, turn++, at, g_pGameState->camX, g_pGameState->camY, SCREEN->frame->ot, SCREEN->buffer);
    if (d) return;
    vapour_lamps(lamps, count, 2, at, g_pGameState->camX, g_pGameState->camY, SCREEN->frame->ot, SCREEN->buffer);
    turn = 0;
}
