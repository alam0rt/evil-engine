/* Smoke on a grid, see flow.h. Each quantity has an array of its own with a border
 * of empty cells around it, so that the loops need no conditions and the compiler
 * can do several cells at once; build.cmake asks it to. */
#include <math.h>
#include <string.h>
#include "flow.h"

enum { ROW = FLOW_MAX_W + 2, CELLS = ROW * (FLOW_MAX_H + 2) };
/* What is smaller than this is nothing. Still air would otherwise fade into numbers
 * so small that the processor takes many times as long for them. */
#define NOTHING 1e-12f
#define REAL(v) (fabsf(v) < NOTHING ? 0.0f : (v))

static int W, H;
static float airX[CELLS], airY[CELLS], smoke[CELLS];            /* after a step     */
static float nextX[CELLS], nextY[CELLS], nextSmoke[CELLS];      /* while it is made */
static float curls[CELLS], squeeze[CELLS], pressures[2][CELLS];
static float cells[FLOW_MAX_W * FLOW_MAX_H * 4];
static float *pressure = pressures[0], *other = pressures[1];

static int at(int x, int y) { return (y + 1) * ROW + x + 1; }

void flow_start(int w, int h) {
    W = w;
    H = h;
    memset(airX, 0, sizeof airX);
    memset(airY, 0, sizeof airY);
    memset(smoke, 0, sizeof smoke);
    memset(pressures, 0, sizeof pressures);
    memset(cells, 0, sizeof cells);
}

const float *flow_cells(void) { return cells; }

static float between(const float *p, float u, float v) {
    float top = p[0] + (p[1] - p[0]) * u, bottom = p[ROW] + (p[ROW + 1] - p[ROW]) * u;
    return top + v * (bottom - top);
}

/* Trace the moving air back to its source. Fractional positions matter
 * even for a very slow drift. */
static void advect(const FlowStep *s) {
    int x, y;
    memset(nextX, 0, sizeof nextX);
    memset(nextY, 0, sizeof nextY);
    memset(nextSmoke, 0, sizeof nextSmoke);
    /* The outer cells are beyond the visible area, and swallow what gets there. */
    for (y = 2; y < H - 2; y++) for (x = 2; x < W - 2; x++) {
        int i = at(x, y), from, l, t;
        float u = x + s->shiftX - airX[i], v = y + s->shiftY - airY[i];
        if (!(u >= 0 && v >= 0 && u < W - 1 && v < H - 1)) continue;
        l = (int)u;
        t = (int)v;
        u -= l;
        v -= t;
        from = at(l, t);
        nextX[i] = between(airX + from, u, v) * 0.99f;
        nextY[i] = between(airY + from, u, v) * 0.99f;
        nextSmoke[i] = between(smoke + from, u, v) * s->keep;
    }
}

static void push(const FlowPush *p) {
    int l = (int)floorf(p->x), t = (int)floorf(p->y), r = p->radius, x, y;
    int right = l + r < W - 1 ? l + r : W - 1, bottom = t + r < H - 1 ? t + r : H - 1;
    for (y = t > r ? t - r : 0; y <= bottom; y++) for (x = l > r ? l - r : 0; x <= right; x++) {
        float a = p->x - x, b = p->y - y, w = 1.0f - (a * a + b * b) / (r * r);
        int i = at(x, y);
        if (w <= 0) continue;
        w = w * w * w;
        nextX[i] += p->dx * w;
        nextY[i] += p->dy * w;
        nextSmoke[i] += (1.0f - nextSmoke[i]) * w * p->smoke;
    }
}

/* Restore some of the small eddies lost to interpolation. */
static void curl(float strength) {
    int x, y;
    for (y = 0; y < H; y++) {
        const float *u = nextX + at(0, y), *v = nextY + at(0, y);
        float *c = curls + at(0, y);
        for (x = 0; x < W; x++) c[x] = 0.5f * (v[x + 1] - v[x - 1] - u[x + ROW] + u[x - ROW]);
    }
    for (y = 0; y < H; y++) {
        const float *c = curls + at(0, y);
        float *u = nextX + at(0, y), *v = nextY + at(0, y);
        for (x = 0; x < W; x++) {
            float dx = fabsf(c[x + 1]) - fabsf(c[x - 1]), dy = fabsf(c[x + ROW]) - fabsf(c[x - ROW]);
            float force = strength * c[x] / sqrtf(dx * dx + dy * dy + 0.00001f);
            u[x] += dy * force;
            v[x] -= dx * force;
        }
    }
}

/* Solve for pressure, then remove the part of the flow that compresses the smoke.
 * Paired backward and forward differences on the same grid. Outside there is none. */
static void project(int passes) {
    int x, y;
    for (y = 0; y < H; y++) {
        const float *u = nextX + at(0, y), *v = nextY + at(0, y);
        float *d = squeeze + at(0, y), *p = pressure + at(0, y);
        for (x = 0; x < W; x++) {
            d[x] = u[x] - u[x - 1] + v[x] - v[x - ROW];
            p[x] = REAL(p[x] * 0.8f);
        }
    }
    while (passes-- > 0) {
        float *swap = pressure;
        for (y = 0; y < H; y++) {
            const float *p = pressure + at(0, y), *d = squeeze + at(0, y);
            float *q = other + at(0, y);
            for (x = 0; x < W; x++) q[x] = (p[x - 1] + p[x + 1] + p[x - ROW] + p[x + ROW] - d[x]) * 0.25f;
        }
        pressure = other;
        other = swap;
    }
    for (y = 0; y < H; y++) {
        int i = at(0, y);
        const float *p = pressure + i, *u = nextX + i, *v = nextY + i, *s = nextSmoke + i, *c = curls + i;
        float *newX = airX + i, *newY = airY + i, *newSmoke = smoke + i, *out = cells + y * W * 4;
        for (x = 0; x < W; x++) {
            float a = u[x] - (p[x + 1] - p[x]), b = v[x] - (p[x + ROW] - p[x]);
            newX[x] = REAL(a);
            newY[x] = REAL(b);
            newSmoke[x] = REAL(s[x]);
        }
        for (x = 0; x < W; x++, out += 4) {
            out[0] = newX[x];
            out[1] = newY[x];
            out[2] = newSmoke[x];
            out[3] = c[x];
        }
    }
}

void flow_step(const FlowStep *s) {
    int i;
    advect(s);
    for (i = 0; i < s->count; i++) push(&s->push[i]);
    curl(s->curl);
    project(s->passes);
}
