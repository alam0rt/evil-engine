/* air.c  --  the weather. See air.h. */
#include <math.h>
#include "air.h"

/* The weather: the one wind that all of it is moved by, x on screen. It always blows to the left, mostly a breeze. Now and then a gust comes up,
 * goes over from the right, and dies down again. It is never even. -1 to 1, 1 = hard to the right. */
static float strength(int turn) {
    static const float turns[8] = { -0.25f, -0.75f, -0.20f, -0.30f, -0.60f, -0.22f, -0.85f, -0.28f };
    return turns[(turn + 8) & 7];
}
float air_wind(float seconds, float x) {
    enum { TURN = 10 };
    int turn;
    float to, in, way;
    if (seconds < 0) seconds = 0;
    turn = (int)(seconds / TURN);
    to = strength(turn);
    way = (to > 0 ? x : 320 - x) / 200.0f;                  /* seconds until it is there */
    way = way < 0 ? 0 : way > 3 ? 3 : way;
    in = (seconds - turn * TURN - way) / 4.5f;
    in = in < 0 ? 0 : in > 1 ? 1 : in * in * (3 - 2 * in);
    to = strength(turn - 1) + (to - strength(turn - 1)) * in;
    x *= 0.006f;
    return to * (0.85f + 0.20f * sinf(seconds * 1.3f - x) + 0.13f * sinf(seconds * 2.9f - 2 * x + 1)) + 0.08f * sinf(seconds * 0.7f + x);
}
/* A tendril is made of what left the water one after another, and each bit has gone with the wind since then. So a
 * change of wind goes up in it as a bend. lean[0] = at the water, lean[count - 1] = at the top, 1 = as far as it is high. */
void air_leans(float seconds, float x, float *lean, int stride, int count) {
    enum { STEPS = 60 };
    const float rises = 6.0f, step = rises / STEPS;         /* so many seconds to the top */
    float gone[STEPS + 1];
    int i;
    gone[0] = 0;
    for (i = 0; i < STEPS; i++) gone[i + 1] = gone[i] + air_wind(seconds - (i + 0.5f) * step, x) * step;
    for (i = 0; i < count; i++) {
        float age = powf(i / (count - 1.0f), 1.25f) * STEPS;            /* it rises slower and slower */
        int at = age >= STEPS ? STEPS - 1 : (int)age;
        lean[i * stride] = 0.15f * (gone[at] + (gone[at + 1] - gone[at]) * (age - at));
    }
}
/* How far it has carried what drifts. */
float air_drift(unsigned time) {
    static unsigned last;
    static float gone;
    if (time > last && time - last < 50) gone += air_wind(time * 0.02f, 160) * (time - last) * 0.02f;
    last = time;
    return gone;
}

static float fract(float x) { return x - air_whole(x); }
static float hash(float x, float y) {
    float a = fract(x * .1031f), b = fract(y * .1030f), c = fract(x * .0973f), d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
    return fract((a + d + b + d) * (c + d));
}
float air_cloud(float x, float y) {
    float ax = air_whole(x), ay = air_whole(y), fx = x - ax, fy = y - ay, top, low;
    ax -= air_whole((ax + NOISE_LEFT) / NOISE_W) * NOISE_W;             /* it repeats, as that of the shaders does (surface.h) */
    ay -= air_whole((ay + NOISE_TOP) / NOISE_H) * NOISE_H;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    top = hash(ax, ay) + (hash(ax + 1, ay) - hash(ax, ay)) * fx;
    low = hash(ax, ay + 1) + (hash(ax + 1, ay + 1) - hash(ax, ay + 1)) * fx;
    return top + (low - top) * fy;
}
float air_pace(unsigned time, int buffer) {
    static unsigned at[2];
    at[buffer & 1] = time;
    return time - at[(buffer & 1) ^ 1] == 1 ? 0.02f : 0;
}

SurfaceTable *air_even(AirEven *e, float a, float b, float c) {
    float *to = e->cells;
    int i;
    if (!e->table.bend || to[0] != a || to[1] != b || to[2] != c) {
        for (i = 0; i < 4 * 4; i++, to += 4) to[0] = a, to[1] = b, to[2] = c, to[3] = 0;
        e->table = (SurfaceTable){ .bend = e->cells, .w = 4, .h = 4, .changed = 1, .texture = e->table.texture };
    }
    return &e->table;
}
void air_sheet(LightPacket *p, LightProgram *shader, SurfaceTable *flow, float x, float y, unsigned time) {
    static AirEven still;
    SetLightField(p);
    p->soft = 1;
    p->shader = shader;
    p->flow = flow ? flow : air_even(&still, 0, 0, 0);
    p->cell = 1024.0f / p->flow->w;
    p->offX = p->offY = -0.5f;
    p->x = x;
    p->y = y;
    p->time = time * 0.02f;
}
void air_glass(HazePacket *p, LightProgram *shader, SurfaceTable *table, int top, int seen, float x, float y, unsigned time) {
    SetHaze(p);
    p->shader = shader;
    p->fumes = table;
    p->l = -4096;
    p->r = p->b = 4096;
    p->t = top < -200 ? -200 : top;
    p->seen = seen;
    p->cell = 1;
    p->x = x;
    p->y = y;
    p->time = time * 0.02f;
}
void air_body(const VapourBody *b, float *wide, float *high) {
    *wide = b->w * (b->h * 5 > b->w * 6 ? 0.30f : 0.48f);
    *high = b->h * 0.48f;
}
