/* birds.c -- a flock that passes far away, now and then.
 * They are the game's own flamingo (SQ_SMALL_BIRD_FLY_01) from the player's disc, made small and in one dark colour.
 * They beat for a while and then glide. Where a bird is, is worked out from the time alone: each flies where the
 * leader flew a moment ago, a little beside it, and the wind that moves the clouds moves them. */
#include "budget.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "air.h"
#include "disc_assets.h"
#include "surface.h"
#include "view.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);
enum { MOST_BIRDS = 12, MOST_DOTS = 4000, FLAMINGO = 0xE4CB8330, BEATS = 8, LEVEL = 2, WIDE = 28, HIGH = 20 };
static const float FIRST = 5;           /* seconds until the first flock           */

/* The steps are counted here: the game counts anew after each death, and then the same flock would come each time. */
static struct { int number, camX, camY, before; unsigned last, steps; const VapourBirds *of; } flock = { -1, 0, 0, 0, 0, 0, 0 };

static float any(int n) { return air_cloud(n * 17.31f + 0.5f, n * 5.77f + 0.5f); }

typedef struct Bird { float x, y; int frame; } Bird;

/* Each beat begins and ends with the wings level, and may be left out. */
static int beating(float seed, int i, float t, float span) {
    float beats = t * 5.2f / sqrtf(span + 6) + i * 0.37f;
    int n = (int)floorf(beats);
    return air_cloud(seed + i * 7.3f, n * 0.37f) < 0.42f ? LEVEL : (LEVEL + (int)((beats - n) * BEATS)) % BEATS;
}

/* Bird i of a flock that set off t seconds ago, from the corner of the screen as it was then. */
static Bird bird(const VapourBirds *f, int number, int i, float t) {
    int way = any(number * 3 + 1) < 0.5f ? 1 : -1;
    float late = t - i * (0.10f + 0.10f * any(i + number * 5)) * 60 / f->speed * f->span / 1.4f, seed = number * 13.7f;
    float side = (i & 1 ? 1 : -1) * ((i + 1) / 2) * f->span * 1.8f;      /* a loose V */
    float x = late * f->speed;
    Bird b;
    x += (air_cloud(seed + i * 9.1f, t * 0.22f) - 0.5f) * f->span * 5;
    b.x = way > 0 ? x - g_viewMargin - 40 : 320 + g_viewMargin + 40 - x;
    b.y = f->top + (f->low - f->top) * any(number * 7 + 2) + (air_cloud(seed, late * 0.13f) - 0.5f) * (f->low - f->top) * 1.1f
        + side * (0.6f + 0.6f * air_cloud(seed + 3, t * 0.10f)) + (air_cloud(seed + i * 4.3f, t * 0.35f) - 0.5f) * f->span * 3
        + air_wind(t, b.x) * f->span * 0.8f;
    b.frame = beating(seed, i, t, f->span);
    return b;
}

static Dot dots[2][MOST_DOTS];
static int count;
static Dot *put;
static const VapourBirds *of;

static int hides;                       /* what is behind the egg isn't seen */

static int behind(float x, float y) {
    float dx = (x - of->eggX) / of->eggWide, dy = (y - of->eggY) / of->eggHigh;
    return hides && dx * dx + dy * dy < 1;
}

/* The frames as small as this level wants them: which pixels are more than half covered. */
static unsigned char shapes[BEATS][HIGH][WIDE];
static int shapeWide, shapeHigh;

static void cut(int wide) {
    const unsigned char *file = evil_find_sprite(FLAMINGO, 0), *from;
    int l = 999, t = 999, r = -999, b = -999, k, x, y, w, h;
    EvilPicture p;
    float scale;
    shapeWide = shapeHigh = 0;
    memset(shapes, 0, sizeof shapes);
    if (!file || !evil_sprite_open(file, FLAMINGO, &p)) return;
#define LEFT(k) ((short)(p.table[(k) * 36 + 6] | p.table[(k) * 36 + 7] << 8))
#define TOP(k)  ((short)(p.table[(k) * 36 + 8] | p.table[(k) * 36 + 9] << 8))
    for (k = 0; k < p.frames && k < BEATS; k++) {
        evil_frame_size(p.table, k, &w, &h);
        if (LEFT(k) < l) l = LEFT(k);
        if (TOP(k) < t) t = TOP(k);
        if (LEFT(k) + w > r) r = LEFT(k) + w;
        if (TOP(k) + h > b) b = TOP(k) + h;
    }
    scale = (float)(r - l) / wide;
    if (p.frames >= BEATS && wide <= WIDE && scale >= 1 && (b - t) / scale < HIGH) {
        for (k = 0, from = p.numbers; k < BEATS; k++, from += w * h) {
            evil_frame_size(p.table, k, &w, &h);
            for (y = 0; y < HIGH; y++) for (x = 0; x < wide; x++) {
                int full = 0, i;
                for (i = 0; i < 16; i++) {      /* so many places in each pixel */
                    int fx = (int)floorf((x + (i % 4 + 0.5f) / 4) * scale) + l - LEFT(k), fy = (int)floorf((y + (i / 4 + 0.5f) / 4) * scale) + t - TOP(k);
                    full += fx >= 0 && fy >= 0 && fx < w && fy < h && from[fy * w + fx];
                }
                shapes[k][y][x] = full > 6;
            }
        }
        shapeWide = wide;
        shapeHigh = (int)((b - t) / scale) + 1;
    }
    free(p.numbers);
}

/* side: how much of it is seen from the side, -1 to 1, 1 = it flies to the right; near 0 it comes towards us. */
static void draw(const Bird *b, const Bird *was, float side) {
    float narrow = fabsf(side) < 0.45f ? 0.45f : fabsf(side), left = floorf(b->x), top = floorf(b->y);
    int x, y, last, at;
    for (y = 0; y < shapeHigh; y++) for (x = 0, last = 999; x < shapeWide; x++) {
        if (!shapes[b->frame][y][x] || count == MOST_DOTS) continue;
        at = (int)floorf((x + 0.5f - shapeWide * 0.5f) * (side > 0 ? -narrow : narrow));       /* it looks to the left */
        if (at == last || behind(left + at, top + y - shapeHigh / 2)) continue;
        last = at;
        put[count++] = (Dot){ left + at, top + y - shapeHigh / 2, b->x - was->x, b->y - was->y, 1, of->r, of->g, of->b };
    }
}

/* Bird i on its way round the egg: each has its own height and distance, and they keep loosely together. far: behind it. */
static Bird circling(const VapourBirds *f, int i, float t, float *turn) {
    float wide = f->eggWide * (1.25f + 0.45f * any(i * 3 + 2)) + (air_cloud(i * 5.1f, t * 0.10f) - 0.5f) * f->eggWide * 0.3f;
    Bird b;
    *turn = t * f->speed / (f->eggWide * 1.45f) - i * 0.42f - (i > f->most / 2 ? 2.2f : 0) + (air_cloud(i * 3.7f, t * 0.12f) - 0.5f) * 0.9f;
    b.x = f->eggX + cosf(*turn) * wide;
    b.y = f->top + (f->low - f->top) * any(i * 7 + 4) + sinf(*turn) * wide * 0.17f + (air_cloud(i * 8.3f, t * 0.3f) - 0.5f) * f->span * 2.5f;
    b.frame = beating(0, i, t, f->span);
    return b;
}

void vapour_birds(const VapourBirds *f, int camX, int camY, int scrollX, int scrollY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static DotPacket packets[2];
    DotPacket *p = &packets[buffer];
    float t, gone;
    int number, birds, i, still = time == flock.last;
    if (f != flock.of) {
        flock.of = f;
        flock.before += flock.number + 1;
        flock.number = -1;
        flock.steps = 0;
        cut(f->span * 3 + 1);
    } else if (time > flock.last) flock.steps += time - flock.last < 5 ? time - flock.last : 1;
    flock.last = time;
    t = flock.steps * 0.02f - FIRST;
    put = dots[buffer];
    count = 0;
    of = f;
    hides = 0;
    if (f->eggWide) {
        for (i = 0; i < f->most; i++) {
            float turn, before;
            Bird b = circling(f, i, t + 90, &turn), was = still ? b : circling(f, i, t + 90 - 0.02f, &before);
            hides = sinf(turn) < 0;
            draw(&b, &was, -sinf(turn));
        }
        goto show;
    }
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
    for (i = 0; i < birds; i++) {
        Bird b = bird(f, number, i, gone), was = still ? b : bird(f, number, i, gone - 0.02f);
        int way = bird(f, number, i, gone + 0.5f).x >= b.x ? 1 : -1;
        float x = (camX - flock.camX) * (scrollX / 65536.0f), y = (camY - flock.camY) * (scrollY / 65536.0f);
        b.x -= x, was.x -= x;
        b.y -= y, was.y -= y;
        if (b.x < -g_viewMargin - 60 || b.x > 380 + g_viewMargin) continue;
        draw(&b, &was, way);
    }
show:
    if (!count) return;
    p->dots = put;
    p->count = count;
    p->level = scrollX / 65536.0f;
    SetDots(p);
    AddPrim(ot, p);
}
