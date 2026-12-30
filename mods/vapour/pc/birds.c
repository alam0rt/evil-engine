/* birds.c -- flocks that pass now and then, one far away and one nearer.
 * They are the game's own flamingo (SQ_SMALL_BIRD_FLY_01) from the player's disc, made small and in one dark colour, or nearer in
 * their own, but never larger than they are.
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
enum { MOST_BIRDS = 12, MOST_DOTS = 10000, BEATS = 8, LEVEL = 2, MOST_FRAMES = 32, WIDE = 64, HIGH = 72 };
static const unsigned FLAMINGO = 0xE4CB8330, YNT = 0xB12C0854, BEES = 0xA00A0C30;     /* SPR_YNT_STRONG_FLY_1, SPR_YNT_FLY */
static const float FIRST = 5;           /* seconds until the first flock           */

/* One far away, one nearer, and the bees of the garden. The steps are counted here: the game counts anew after each death, and then the same flock would come each time.
 * Its shapes are the frames as small as it wants them, with 0 where less than half of a pixel is covered. */
typedef struct Flock {
    int number, camX, camY, before;
    unsigned last, steps;
    const VapourBirds *of;
    unsigned char shapes[MOST_FRAMES][HIGH][WIDE][4];
    int wide, high, frames, count;
    Dot dots[2][MOST_DOTS];
    DotPacket packets[2];
} Flock;
static Flock flocks[3] = { { .number = -1 }, { .number = -1 }, { .number = -1 } }, *flock;

static float any(int n) { return air_cloud(n * 17.31f + 0.5f, n * 5.77f + 0.5f); }

typedef struct Bird { float x, y; int frame; } Bird;

/* Each beat begins and ends with the wings level, and may be left out. */
static int beating(float seed, int i, float t, float span) {
    float beats = t * 5.2f / sqrtf(span + 6) + i * 0.37f;
    int n = (int)floorf(beats);
    return air_cloud(seed + i * 7.3f, n * 0.37f) < 0.42f ? LEVEL : (LEVEL + (int)((beats - n) * BEATS)) % BEATS;
}

/* Ynt i of a swarm: they keep together, each darts about for itself, and they never glide. */
static Bird ynt(const VapourBirds *f, int number, int i, float t) {
    int way = any(number * 3 + 1) < 0.5f ? 1 : -1;
    float seed = number * 13.7f, x = (t - f->span * 0.10f * i * (0.6f + any(i + number * 5))) * f->speed;
    Bird b;
    x += (air_cloud(seed + i * 9.1f, t * 0.5f) - 0.5f) * f->span * 8;
    b.x = way > 0 ? x - g_viewMargin - 40 : 320 + g_viewMargin + 40 - x;
    b.y = f->top + (f->low - f->top) * (0.2f + 0.6f * any(number * 7 + 2)) + (air_cloud(seed, t * 0.16f) - 0.5f) * (f->low - f->top) * 0.8f
        + (any(i * 5 + number) - 0.5f) * f->span * 9 + (air_cloud(seed + i * 4.3f, t * 0.8f) - 0.5f) * f->span * 5 + sinf(t * 5 + i * 1.9f) * f->span * 0.18f;
    b.frame = (int)(t * 25 + i * 5) % (flock->frames ? flock->frames : 1);
    if (b.frame < 0) b.frame = 0;
    return b;
}

/* Bird i of a flock that set off t seconds ago, from the corner of the screen as it was then. */
static Bird bird(const VapourBirds *f, int number, int i, float t) {
    if (f->ynts) return ynt(f, number, i, t);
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

static Dot *put;
static const VapourBirds *of;

static int hides;                       /* what is behind the egg isn't seen */

static int behind(float x, float y) {
    float dx = (x - of->eggX) / of->eggWide, dy = (y - of->eggY) / of->eggHigh;
    return hides && dx * dx + dy * dy < 1;
}

static void cut(unsigned id, int wide) {
    const unsigned char *file = evil_find_sprite(id, 0), *from;
    int l = 999, t = 999, r = -999, b = -999, k, x, y, w, h;
    EvilPicture p;
    float scale;
    flock->wide = flock->high = 0;
    memset(flock->shapes, 0, sizeof flock->shapes);
    if (!file || !evil_sprite_open(file, id, &p)) return;
#define LEFT(k) ((short)(p.table[(k) * 36 + 6] | p.table[(k) * 36 + 7] << 8))
#define TOP(k)  ((short)(p.table[(k) * 36 + 8] | p.table[(k) * 36 + 9] << 8))
    flock->frames = id == FLAMINGO ? BEATS : p.frames < MOST_FRAMES ? p.frames : MOST_FRAMES;
    for (k = 0; k < p.frames && k < flock->frames; k++) {
        evil_frame_size(p.table, k, &w, &h);
        if (LEFT(k) < l) l = LEFT(k);
        if (TOP(k) < t) t = TOP(k);
        if (LEFT(k) + w > r) r = LEFT(k) + w;
        if (TOP(k) + h > b) b = TOP(k) + h;
    }
    if (wide > r - l) wide = r - l;
    scale = (float)(r - l) / wide;
    if (p.frames >= flock->frames && wide <= WIDE && scale >= 1 && (b - t) / scale < HIGH) {
        for (k = 0, from = p.numbers; k < flock->frames; k++, from += w * h) {
            evil_frame_size(p.table, k, &w, &h);
            for (y = 0; y < HIGH; y++) for (x = 0; x < wide; x++) {
                int full = 0, i, red = 0, green = 0, blue = 0;
                unsigned char *to = flock->shapes[k][y][x];
                for (i = 0; i < 16; i++) {      /* so many places in each pixel */
                    int fx = (int)floorf((x + (i % 4 + 0.5f) / 4) * scale) + l - LEFT(k), fy = (int)floorf((y + (i / 4 + 0.5f) / 4) * scale) + t - TOP(k);
                    int c;
                    if (fx < 0 || fy < 0 || fx >= w || fy >= h || !from[fy * w + fx]) continue;
                    c = p.palette[from[fy * w + fx]];
                    red += (c & 31) * 8;
                    green += (c >> 5 & 31) * 8;
                    blue += (c >> 10 & 31) * 8;
                    full++;
                }
                if (!(to[3] = full > 6)) continue;
                to[0] = red / full;
                to[1] = green / full;
                to[2] = blue / full;
            }
        }
        flock->wide = wide;
        flock->high = (int)((b - t) / scale) + 1;
    }
    free(p.numbers);
}

static unsigned char lit(int colour, int tint) { int v = colour * tint / 128; return v > 255 ? 255 : v; }
/* side: how much of it is seen from the side, -1 to 1, 1 = it flies to the right; near 0 it comes towards us. */
static void draw(const Bird *b, const Bird *was, float side) {
    float narrow = fabsf(side) < 0.45f ? 0.45f : fabsf(side), left = floorf(b->x), top = floorf(b->y);
    int x, y, last, at;
    for (y = 0; y < flock->high; y++) for (x = 0, last = 999; x < flock->wide; x++) {
        const unsigned char *c = flock->shapes[b->frame][y][x];
        if (!c[3] || flock->count == MOST_DOTS) continue;
        at = (int)floorf((x + 0.5f - flock->wide * 0.5f) * (side > 0 ? -narrow : narrow));       /* it looks to the left */
        if (at == last || behind(left + at, top + y - flock->high / 2)) continue;
        last = at;
        put[flock->count] = (Dot){ left + at, top + y - flock->high / 2, b->x - was->x, b->y - was->y, 1, of->r, of->g, of->b };
        if (of->wide) {
            put[flock->count].r = lit(c[0], of->r);
            put[flock->count].g = lit(c[1], of->g);
            put[flock->count].b = lit(c[2], of->b);
        }
        flock->count++;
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

/* Swarm i of the bees: it hangs about its own part of the garden, which comes again and again. */
static Bird bees(const VapourBirds *f, int i, float t, float camX) {
    float span = 2 * g_viewMargin + 320 + 160, x = (i + 0.3f + 0.4f * any(i * 3 + 40)) * span / f->most - camX + (air_cloud(i * 9.1f, t * 0.10f) - 0.5f) * f->span * 12;
    Bird b;
    b.x = x - floorf(x / span) * span - g_viewMargin - 80;
    b.y = f->top + (f->low - f->top) * any(i * 7 + 41) + (air_cloud(i * 4.3f, t * 0.16f) - 0.5f) * f->span * 7;
    b.frame = (int)(t * 12.5f + i * 3) % (flock->frames ? flock->frames : 1);
    return b;
}

/* Pollen that Ynt or swarm i has lost: it stays where they were, spreads and sinks. x, y: how far the camera has gone since. */
static void sprinkle(const VapourBirds *f, int near, int number, int i, float t, float x, float y) {
    enum { TIMES = 17, EACH = 6 };
    static const float EVERY = 0.18f;
    static const unsigned char colours[3][3] = { { 206, 204, 84 }, { 244, 228, 116 }, { 236, 220, 104 } };
    float light = vapour_garden_light() / 102.0f, wide = near == 2 ? 44 : (f->wide ? f->wide : f->span * 3) * 0.7f, sinks = near ? 9 : 5;
    float next = 0;
    int turn = (int)floorf(t / EVERY), k, j;
    for (k = 0; k < TIMES; k++) {
        int when = turn - k;
        float then = when * EVERY, age = t - then, part = age / (TIMES * EVERY);
        Bird b = near == 2 ? bees(f, i, then, x) : bird(f, number, i, then);
        if (near == 2) { if (part > 1) continue; }
        else b.x -= x, b.y -= y;
        if (b.x < -g_viewMargin - 60 || b.x > 380 + g_viewMargin) continue;
        if (k == 0 || fabsf(next - b.x) > 20) next = b.x;
        for (j = 0; j < EACH; j++) {
            float own = when * 0.731f + i * 5.17f + j * 13.39f, u = any((int)(own * 97)), v = any((int)(own * 61) + 7), w = any((int)(own * 43) + 3);
            float shade = (0.75f + 0.25f * w) * light;
            if (j == EACH - 1) next = b.x;
            if (w * 0.9f + 0.1f < part || flock->count == MOST_DOTS) continue;
            put[flock->count++] = (Dot){ floorf(b.x + (u - 0.5f) * wide * (1 + part) - age * 4 + (b.x - next) * (j / (float)EACH)), floorf(b.y + (v - 0.35f) * wide * 0.6f + age * sinks * (0.6f + w)),
                -0.08f, sinks * (0.6f + w) * 0.02f, 1, colours[near][0] * shade, colours[near][1] * shade, colours[near][2] * shade };
        }
    }
}

void vapour_birds(int near, const VapourBirds *f, int camX, int camY, int scrollX, int scrollY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    DotPacket *p;
    float t, gone;
    int number, birds, i, still;
    flock = &flocks[near];
    p = &flock->packets[buffer];
    still = time == flock->last;
    if (f->pace) scrollX = scrollY = f->pace * 65536 / 100;
    if (f != flock->of) {
        flock->of = f;
        flock->before += flock->number + 1;
        flock->number = -1;
        flock->steps = 0;
        cut(f->ynts == 2 ? BEES : f->ynts ? YNT : FLAMINGO, f->wide ? f->wide : f->span * 3 + 1);
    } else if (time > flock->last) flock->steps += time - flock->last < 5 ? time - flock->last : 1;
    flock->last = time;
    t = flock->steps * 0.02f - (near ? 2.6f : 1) * FIRST;
    put = flock->dots[buffer];
    flock->count = 0;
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
    if (f->ynts == 2) {
        for (i = 0; i < f->most; i++) {
            float x = camX * (scrollX / 65536.0f);
            Bird b = bees(f, i, t + 60, x), was = still ? b : bees(f, i, t + 60 - 0.02f, x);
            draw(&b, fabsf(was.x - b.x) > 40 ? &b : &was, 1);
            sprinkle(f, near, 0, i, t + 60, x, 0);
        }
        goto show;
    }
    if (t < 0) return;
    number = (int)(t / f->every);
    gone = t - number * f->every;
    if (number != flock->number) {
        flock->number = number;
        flock->camX = camX;
        flock->camY = camY;
    }
    number += flock->before;
    birds = f->most / 2 + (int)(any(number * 11 + 5) * (f->most / 2 + 1));
    if (birds > MOST_BIRDS) birds = MOST_BIRDS;
    for (i = 0; i < birds; i++) {
        Bird b = bird(f, number, i, gone), was = still ? b : bird(f, number, i, gone - 0.02f);
        int way = bird(f, number, i, gone + 0.5f).x >= b.x ? 1 : -1;
        float x = (camX - flock->camX) * (scrollX / 65536.0f), y = (camY - flock->camY) * (scrollY / 65536.0f);
        if (f->ynts) sprinkle(f, near, number, i, gone, x, y);
        b.x -= x, was.x -= x;
        b.y -= y, was.y -= y;
        if (b.x < -g_viewMargin - 60 || b.x > 380 + g_viewMargin) continue;
        draw(&b, &was, way);
    }
show:
    if (!flock->count) return;
    p->dots = put;
    p->count = flock->count;
    p->level = scrollX / 65536.0f;
    SetDots(p);
    AddPrim(ot, p);
}
