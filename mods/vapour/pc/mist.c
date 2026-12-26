/* Lays the grid of flow.c over the picture and tells it what moves there. One fixed
 * step per game tick, independent of window size and how many intermediate
 * pictures the renderer shows. */
#include <math.h>
#include "flow.h"
#include "mist.h"
#include "view.h"

MistSettings mist_settings = { 1, 12, 98, 8 };
static unsigned step;
static int ready, originX, originY;
static float spacing;

/* A moving body carries air along. A wingbeat sends a separate jet down
 * below the sprite, regardless of the bird's own direction. */
static int stir(const VapourField *f, FlowPush *out, int w, int h) {
    int i, n = 0, r = 2 << mist_settings.resolution;
    for (i = 0; i < f->count; i++) {
        const Puff *p = &f->puffs[i];
        float x = w / 2 + (p->x - VIEW_W / 2) / spacing;
        float y = h / 2 + (p->y - VIEW_H / 2) / spacing;
        if (x < r || x >= w - r || y < r || y >= h - r) continue;
        if (p->dx || p->dy)
            out[n++] = (FlowPush){ x, y, p->dx * 0.26f / spacing, p->dy * 0.26f / spacing, 0.16f, r };
        if (p->flap) {
            float wing = 8.0f / spacing;
            out[n++] = (FlowPush){ x - wing, y + 1, -0.18f, p->flap / spacing, 0.85f, r };
            out[n++] = (FlowPush){ x + wing, y + 1,  0.18f, p->flap / spacing, 0.85f, r };
        }
    }
    return n;
}

void mist_reset(void) { ready = 0; }

SurfaceTable *mist_flow(const VapourField *f, float *cell) {
    static SurfaceTable table;
    FlowPush push[MAX_PUFFS * 3];
    FlowStep s = { .curl = mist_settings.curl * 0.01f, .keep = mist_settings.fade * 0.01f,
                   .passes = mist_settings.passes, .hold = 0.8f, .push = push };
    int w = 64 << mist_settings.resolution, h = w / 2;
    float wide = (VIEW_W + 2.0f * g_viewMargin) / (w * 0.9f);
    float high = (VIEW_H + 2.0f * g_viewMarginY) / (h * 0.8f);
    if (table.w != w) {
        table.w = w;
        table.h = h;
        ready = 0;
    }
    /* Its edges stay outside of the picture even at the widest zoom. */
    *cell = fmaxf(640.0f / w, fmaxf(wide, high));
    if (ready && f->time == step) return &table;
    spacing = *cell;
    if (!ready || f->time != step + 1) {
        flow_start(w, h, 0, 0);
        originX = f->x;
        originY = f->y;
        ready = 1;
    }
    step = f->time;
    s.shiftX = (f->x - originX) / (8 * spacing);
    s.shiftY = (f->y - originY) / (8 * spacing);
    originX = f->x;
    originY = f->y;
    s.count = stir(f, push, w, h);
    flow_step(&s);
    table.bend = flow_cells();
    table.changed = 1;
    return &table;
}
