/* lamps.c -- light of a fire on what is near it.
 * There is no picture of light: the tiles and sprites get their own colours back (gpu_gl.c), sprites most of all at the
 * edge towards the fire. */
#include "budget.h"
#include <math.h>
#include <string.h>
#include "surface.h"
#include "air.h"
#include "lake.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

typedef struct Glow { float x, y, reach, r, g, b, strong; int sudden; } Glow;
static Glow glows[2][MAX_LAMPS];        /* now, and one step ago */
static unsigned last;

/* A flame's picture jumps about; its light does not. */
static void step(const VapourLamp *lamps, int count, unsigned time) {
    int taken[MAX_LAMPS] = { 0 }, i, k;
    memcpy(glows[1], glows[0], sizeof glows[0]);
    for (k = 0; k < MAX_LAMPS; k++) {
        Glow *g = &glows[0][k];
        int near = -1;
        for (i = 0; g->strong > 0 && i < count; i++)
            if (!taken[i] && lamps[i].reach == g->reach && fabsf(lamps[i].x - g->x) < 60 && fabsf(lamps[i].y - g->y) < 140) near = i;
        if (near < 0) {
            g->strong = g->strong < 0.03f ? 0 : g->strong * (g->sudden ? 0.6f : 0.86f);
            continue;
        }
        taken[near] = 1;
        g->r = lamps[near].r / 100.0f;
        g->g = lamps[near].g / 100.0f;
        g->b = lamps[near].b / 100.0f;
        if (g->sudden) {
            g->x = lamps[near].x;
            g->y = lamps[near].y;
            g->strong = 1;
            continue;
        }
        g->x += (lamps[near].x - g->x) * 0.3f;
        g->y += (lamps[near].y - g->y) * 0.3f;
        g->strong += (0.9f + 0.1f * sinf(time * 0.61f + k) * sinf(time * 0.23f + 2 * k) - g->strong) * 0.22f;
    }
    for (i = 0; i < count; i++) for (k = 0; !taken[i] && k < MAX_LAMPS; k++) if (glows[0][k].strong <= 0) {
        glows[0][k] = (Glow){ lamps[i].x, lamps[i].y, lamps[i].reach, lamps[i].r / 100.0f, lamps[i].g / 100.0f, lamps[i].b / 100.0f, lamps[i].sudden ? 0.7f : 0.1f, lamps[i].sudden };
        glows[1][k] = glows[0][k];
        glows[1][k].strong = 0;
        taken[i] = 1;
    }
}

void vapour_lamps(const VapourLamp *lamps, int count, int where, unsigned time, int camX, int camY, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static const float parts[3] = { 0, 1, 0.16f };      /* in front of all, where Klaymen is, far behind him */
    static LampPacket packets[2][3];
    static Lamp lists[2][3][MAX_LAMPS];
    LampPacket *p = &packets[buffer][where];
    Lamp *to = lists[buffer][where];
    int k;
    if (where == 0) {
        if (time == last + 1) step(lamps, count, time);
        else if (time == last) memcpy(glows[1], glows[0], sizeof glows[0]);     /* paused */
        else memset(glows, 0, sizeof glows);
        last = time;
    }
    p->count = 0;
    p->lamps = to;
    for (k = 0; k < MAX_LAMPS && parts[where] > 0; k++) {
        const Glow *g = &glows[0][k], *was = &glows[1][k];
        float all = parts[where] * light_strength / 100;
        if (g->strong <= 0 && was->strong <= 0) continue;
        to[p->count++] = (Lamp){ g->x - camX, g->y - camY, g->x - was->x, g->y - was->y, g->reach,
            g->r * all, g->g * all, g->b * all, g->strong, was->strong };
    }
    SetLamps(p);
    AddPrim(ot, p);
}
