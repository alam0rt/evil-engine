/* birds.c -- a flock that passes far away, now and then.
 * Each bird is a few of the game's own pixels, drawn here: a body and two wings with a joint. They beat for a while and then
 * glide, as the game's yellow bird does. Where a bird is, is worked out from the time alone: each flies where the
 * leader flew a moment ago, a little beside it, and the wind that moves the clouds moves them. */
#include <math.h>
#include "air.h"
#include "surface.h"
#include "view.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);
enum { MOST_BIRDS = 12, MOST_DOTS = 1400 };
static const float FIRST = 5;           /* seconds until the first flock           */

/* The steps are counted here: the game counts anew after each death, and then the same flock would come each time. */
static struct { int number, camX, camY, before; unsigned last, steps; const VapourBirds *of; } flock = { -1, 0, 0, 0, 0, 0, 0 };

static float any(int n) { return air_cloud(n * 17.31f + 0.5f, n * 5.77f + 0.5f); }

typedef struct Bird { float x, y, lift; } Bird;

/* Bird i of a flock that set off t seconds ago, from the corner of the screen as it was then. lift: its wings, -1 to 1. */
static Bird bird(const VapourBirds *f, int number, int i, float t) {
    int way = any(number * 3 + 1) < 0.5f ? 1 : -1;
    float late = t - i * (0.10f + 0.10f * any(i + number * 5)) * 60 / f->speed * f->span / 2.4f, seed = number * 13.7f;
    float side = (i & 1 ? 1 : -1) * ((i + 1) / 2) * f->span * 1.1f;      /* a loose V */
    float x = late * f->speed, beats, up;
    Bird b;
    x += (air_cloud(seed + i * 9.1f, t * 0.22f) - 0.5f) * f->span * 5;
    b.x = way > 0 ? x - g_viewMargin - 40 : 320 + g_viewMargin + 40 - x;
    b.y = f->top + (f->low - f->top) * any(number * 7 + 2) + (air_cloud(seed, late * 0.13f) - 0.5f) * (f->low - f->top) * 1.1f
        + side * (0.6f + 0.6f * air_cloud(seed + 3, t * 0.10f)) + (air_cloud(seed + i * 4.3f, t * 0.35f) - 0.5f) * f->span * 3
        + air_wind(t, b.x) * f->span * 0.8f;
    beats = (air_cloud(i * 7.3f + seed, t * 0.55f) - 0.36f) * 7;
    beats = beats < 0 ? 0 : beats > 1 ? 1 : beats;
    up = sinf(t * (26.0f / sqrtf(f->span + 1)) + i * 1.9f);
    b.lift = 0.22f + (up - 0.10f) * 0.85f * beats;
    return b;
}

static Dot dots[2][MOST_DOTS];
static int count;
static Dot *put;
static const VapourBirds *of;

static void line(const Bird *b, const Bird *was, float x0, float y0, float x1, float y1, int thick) {
    float w = fabsf(x1 - x0), h = fabsf(y1 - y0);
    int n = (int)(w > h ? w : h) + 1, i, k;
    for (i = 0; i <= n; i++) for (k = 0; k < thick && count < MOST_DOTS; k++)
        put[count++] = (Dot){ b->x + floorf(x0 + (x1 - x0) * i / n + 0.5f), b->y + floorf(y0 + (y1 - y0) * i / n + 0.5f) + k,
                              b->x - was->x, b->y - was->y, 1, of->r, of->g, of->b };
}

void vapour_birds(const VapourBirds *f, int camX, int camY, int scrollX, int scrollY, unsigned time, void *ot, int buffer) {
    static DotPacket packets[2];
    DotPacket *p = &packets[buffer];
    float t, gone, s = f->span;
    int number, birds, i, still = time == flock.last;
    if (f != flock.of) {
        flock.of = f;
        flock.before += flock.number + 1;
        flock.number = -1;
        flock.steps = 0;
    } else if (time > flock.last) flock.steps += time - flock.last < 5 ? time - flock.last : 1;
    flock.last = time;
    t = flock.steps * 0.02f - FIRST;
    if (t < 0) return;
    number = (int)(t / f->every);
    gone = t - number * f->every;
    if (number != flock.number) {
        flock.number = number;
        flock.camX = camX;
        flock.camY = camY;
    }
    number += flock.before;
    birds = f->most / 2 + (int)(any(number * 11 + 5) * (f->most / 2 + 1));
    if (birds > MOST_BIRDS) birds = MOST_BIRDS;
    put = dots[buffer];
    count = 0;
    of = f;
    for (i = 0; i < birds; i++) {
        Bird b = bird(f, number, i, gone), was = still ? b : bird(f, number, i, gone - 0.02f);
        int way = bird(f, number, i, gone + 0.5f).x >= b.x ? 1 : -1;
        float x = (camX - flock.camX) * (scrollX / 65536.0f), y = (camY - flock.camY) * (scrollY / 65536.0f);
        b.x -= x, was.x -= x;
        b.y -= y, was.y -= y;
        if (b.x < -g_viewMargin - 60 || b.x > 380 + g_viewMargin) continue;
        /* The body, with the head in front; then the wings, the far one shorter. */
        line(&b, &was, -0.45f * s * way, 0, 0.45f * s * way, 0, 1);
        if (s >= 5) line(&b, &was, -0.15f * s * way, 1, 0.25f * s * way, 1, 1);
        for (int wing = -1; wing <= 1; wing += 2) {
            float up = fabsf(b.lift), wide = (wing < 0 ? s : 0.8f * s) * (1 - 0.35f * up);
            float joint = -b.lift * 0.75f * s - 0.18f * s, tip = -b.lift * 1.15f * s + 0.12f * s;
            line(&b, &was, 0, 0, wing * 0.45f * wide, joint, 1);
            line(&b, &was, wing * 0.45f * wide, joint, wing * wide - 0.25f * s * way, tip, 1);
        }
    }
    if (!count) return;
    p->dots = put;
    p->count = count;
    p->level = scrollX / 65536.0f;
    SetDots(p);
    AddPrim(ot, p);
}
