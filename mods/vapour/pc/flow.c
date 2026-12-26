/* Smoke on a periodic grid. One fixed step per game tick, independent of
 * window size and how many intermediate pictures the renderer shows. */
#include <math.h>
#include <string.h>
#include "flow.h"
#include "view.h"

enum { N = 256 * 128 };
static int W, H;
FlowSettings vapour_settings = { 1, 12, 98, 8 };
enum { VX, VY, DENSITY, CURL };
typedef float Cell[4];
static Cell flow[N], advected[N];
static float pressure[2][N], divergence[N];
static unsigned step;
static int ready, originX, originY;
static float spacing;

static int at(int x, int y) { return (y & (H - 1)) * W + (x & (W - 1)); }

/* Trace the moving air back to its source. Fractional positions matter
 * even for a very slow drift. */
static void advect(float shiftX, float shiftY) {
    int x, y, c;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        int i = at(x, y);
        float u = x + shiftX - flow[i][VX], v = y + shiftY - flow[i][VY];
        int l = (int)floorf(u), t = (int)floorf(v);
        float *a = flow[at(l,t)], *b = flow[at(l+1,t)];
        float *d = flow[at(l,t+1)], *e = flow[at(l+1,t+1)];
        /* The outer cells are beyond the visible area. Absorb wakes here
         * so a bird leaving the screen cannot stir the opposite edge. */
        if (x < 2 || y < 2 || x >= W-2 || y >= H-2 || l < 0 || t < 0 || l >= W-1 || t >= H-1) {
            memset(advected[i], 0, sizeof(Cell));
            continue;
        }
        u -= l;
        v -= t;
        for (c = VX; c <= DENSITY; ++c) {
            float top = a[c] + (b[c] - a[c]) * u, bottom = d[c] + (e[c] - d[c]) * u;
            advected[i][c] = (top + v * (bottom - top)) * (c == DENSITY ? vapour_settings.fade * 0.01f : 0.99f);
        }
    }
}

/* A moving body carries air along. A wingbeat sends a separate jet down
 * below the sprite, regardless of the bird's own direction. */
static void push(float x, float y, float dx, float dy, float strength) {
    int l = (int)floorf(x), t = (int)floorf(y), i, j;
    int radius = 2 << vapour_settings.resolution;
    for (j = t-radius; j <= t+radius; ++j) for (i = l-radius; i <= l+radius; ++i) {
        float a = x-i, b = y-j, w = 1.0f - (a*a + b*b) / (radius * radius);
        float *p = advected[at(i,j)];
        if (w <= 0) continue;
        w = w*w*w;
        p[VX] += dx*w;
        p[VY] += dy*w;
        p[DENSITY] += (1.0f - p[DENSITY]) * w * strength;
    }
}

static void stir(const VapourField *f) {
    int i;
    for (i = 0; i < f->count; ++i) {
        const Puff *p = &f->puffs[i];
        float x = W / 2 + (p->x - VIEW_W / 2) / spacing;
        float y = H / 2 + (p->y - VIEW_H / 2) / spacing;
        int edge = 2 << vapour_settings.resolution;
        if (x < edge || x >= W-edge || y < edge || y >= H-edge) continue;
        if (p->dx || p->dy)
            push(x, y, p->dx * 0.26f / spacing, p->dy * 0.26f / spacing, 0.16f);
        if (p->flap) {
            float wing = 8.0f / spacing;
            push(x-wing, y+1, -0.18f, p->flap / spacing, 0.85f);
            push(x+wing, y+1,  0.18f, p->flap / spacing, 0.85f);
        }
    }
}

/* Restore some of the small eddies lost to interpolation. */
static void curl(void) {
    int x, y;
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x)
        advected[at(x,y)][CURL] = 0.5f * (advected[at(x+1,y)][VY] - advected[at(x-1,y)][VY]
                                        - advected[at(x,y+1)][VX] + advected[at(x,y-1)][VX]);
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) {
        float *p = advected[at(x,y)];
        float dx = fabsf(advected[at(x+1,y)][CURL]) - fabsf(advected[at(x-1,y)][CURL]);
        float dy = fabsf(advected[at(x,y+1)][CURL]) - fabsf(advected[at(x,y-1)][CURL]);
        float force = (vapour_settings.curl * 0.01f) * p[CURL] / sqrtf(dx*dx + dy*dy + 0.00001f);
        p[VX] += dy * force;
        p[VY] -= dx * force;
    }
}

/* Solve for pressure, then remove the part of the flow that compresses
 * the fog. Use paired backward and forward differences on the same grid. */
static void project(void) {
    int x, y, k;
    float *p = pressure[0], *q = pressure[1];
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) {
        int i = at(x,y);
        divergence[i] = advected[i][VX] - advected[at(x-1,y)][VX]
                      + advected[i][VY] - advected[at(x,y-1)][VY];
        p[i] *= 0.8f;
    }
    for (k = 0; k < vapour_settings.passes; ++k) {
        float *swap;
        for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) {
            int i = at(x,y);
            q[i] = (p[at(x-1,y)] + p[at(x+1,y)] + p[at(x,y-1)] + p[at(x,y+1)] - divergence[i]) * 0.25f;
        }
        swap = p; p = q; q = swap;
    }
    for (y = 0; y < H; ++y) for (x = 0; x < W; ++x) {
        int i = at(x,y);
        flow[i][VX] = advected[i][VX] - (p[at(x+1,y)] - p[i]);
        flow[i][VY] = advected[i][VY] - (p[at(x,y+1)] - p[i]);
        flow[i][DENSITY] = advected[i][DENSITY];
        flow[i][CURL] = advected[i][CURL];
    }
}

void vapour_reset(void) { ready = 0; }

SurfaceTable *vapour_flow(const VapourField *f, float *cell) {
    static SurfaceTable table = { .bend = &flow[0][0] };
    int width = 64 << vapour_settings.resolution;
    if (width != W) {
        table.w = W = width;
        table.h = H = width / 2;
        ready = 0;
    }
    /* Keep one copy of the flow visible even at the widest zoom. */
    float w = (VIEW_W + 2.0f * g_viewMargin) / (W * 0.9f);
    float h = (VIEW_H + 2.0f * g_viewMarginY) / (H * 0.8f);
    *cell = fmaxf(640.0f / W, fmaxf(w,h));
    if (ready && f->time == step) return &table;
    spacing = *cell;
    if (!ready || f->time != step + 1) {
        memset(flow, 0, sizeof flow);
        memset(pressure, 0, sizeof pressure);
        originX = f->x;
        originY = f->y;
        ready = 1;
    }
    step = f->time;
    advect((f->x - originX) / (8 * spacing), (f->y - originY) / (8 * spacing));
    originX = f->x;
    originY = f->y;
    stir(f);
    curl();
    project();
    table.changed = 1;
    return &table;
}
