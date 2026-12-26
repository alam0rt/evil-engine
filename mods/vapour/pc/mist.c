/* Lays the grid of flow.c over the picture and tells it what moves there. One fixed
 * step per game tick, independent of window size and how many intermediate
 * pictures the renderer shows. */
#include <math.h>
#include <string.h>
#include "flow.h"
#include "ground.h"
#include "mist.h"
#include "view.h"

MistSettings mist_settings = { 1, 12, 98, 8 };
static unsigned step;
static int ready, originX, originY;
static float spacing;
static Mist mist;
static int among, camX, camY;

/* A moving body carries air along. A wingbeat sends a separate jet down
 * below the sprite, regardless of the bird's own direction. */
static int stir_far(const VapourField *f, FlowPush *out, int w, int h) {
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

static void far_away(const VapourField *f, FlowStep *s, FlowPush *push) {
    SurfaceTable *table = &mist.table;
    int w = 64 << mist_settings.resolution, h = w / 2;
    float wide = (VIEW_W + 2.0f * g_viewMargin) / (w * 0.9f);
    float high = (VIEW_H + 2.0f * g_viewMarginY) / (h * 0.8f);
    if (table->w != w || table->h != h) {
        table->w = w;
        table->h = h;
        ready = 0;
    }
    /* Its edges stay outside of the picture even at the widest zoom. */
    mist.cell = fmaxf(640.0f / w, fmaxf(wide, high));
    mist.offX = mist.offY = 0;
    if (ready && f->time == step) return;
    spacing = mist.cell;
    if (!ready || f->time != step + 1) {
        flow_start(w, h, 0, 0);
        originX = f->x;
        originY = f->y;
    }
    s->shiftX = (f->x - originX) / (8 * spacing);
    s->shiftY = (f->y - originY) / (8 * spacing);
    s->hold = 0.8f;
    originX = f->x;
    originY = f->y;
    s->count = stir_far(f, push, w, h);
    flow_step(s);
}

/* ---- among the walls ------------------------------------------------------
 * Here the grid is fixed to the level: a wall is always in the same cells, and the grid goes
 * on by whole ones when the camera moves. Four cells for each tile, or less when so much is shown
 * that there would be too many. */
enum { TILE = 16, AROUND = 24, CALM = 32 };

static int fits(int part, int wide, int high, int *w, int *h) {     /* part: sixteenths of a tile, times 3 */
    *w = (wide + 2 * AROUND) * 3 / part + 2;
    *h = (high + 2 * AROUND) * 3 / part + 2;
    return *w <= FLOW_MAX_W && *h <= FLOW_MAX_H && *w * *h <= (2048 << 2 * mist_settings.resolution) * 5 / 4;
}

/* A burst goes on for some steps, less and less. */
enum { BURSTS = 8, LASTS = 8 };
static struct { float x, y, strong; int left; } bursts[BURSTS];

static void burst(float x, float y, float strong) {
    int i, to = 0;
    for (i = 1; i < BURSTS; i++) if (bursts[i].left < bursts[to].left) to = i;
    bursts[to].x = x;
    bursts[to].y = y;
    bursts[to].strong = strong;
    bursts[to].left = LASTS;
}

static int stir_near(const VapourField *f, FlowPush *out, int w, int h) {
    int i, n = 0, r = (int)(14 / spacing + 0.5f);
    float one = 1 / spacing;
    if (r < 2) r = 2;
    for (i = 0; i < f->count; i++) {
        const Puff *p = &f->puffs[i];
        float x = (p->x + f->x) * one - mist.left - 0.5f, y = (p->y + f->y) * one - mist.top - 0.5f;
        if (x < -r || x >= w + r || y < -r || y >= h + r) continue;
        if (p->dx || p->dy) out[n++] = (FlowPush){ x, y, p->dx * 0.30f * one, p->dy * 0.30f * one, 0.10f, r };
        if (p->flap) out[n++] = (FlowPush){ x, y, 0, p->flap * 0.8f * one, 0.5f, r };
        if (p->burst) burst(p->x + f->x, p->y + f->y, p->burst);
    }
    for (i = 0; i < BURSTS; i++) {
        /* So many pixels per step at its edge. */
        float wide = (12 + 2 * bursts[i].strong) * one;
        if (bursts[i].left <= 0) continue;
        out[n++] = (FlowPush){ bursts[i].x * one - mist.left - 0.5f, bursts[i].y * one - mist.top - 0.5f, 0, 0, 0.5f,
                               (int)(wide + 0.5f), bursts[i].strong * one * 8 / wide * bursts[i].left / LASTS };
        bursts[i].left--;
    }
    return n;
}

static void near_by(const VapourField *f, FlowStep *s, FlowPush *push) {
    static const int parts[] = { 12, 16, 24, 48 };      /* 4, 5 1/3, 8 and 16 pixels */
    static unsigned char walls[FLOW_MAX_W * FLOW_MAX_H];
    SurfaceTable *table = &mist.table;
    int marginX = (g_viewMargin + CALM - 1) / CALM * CALM, marginY = (g_viewMarginY + CALM - 1) / CALM * CALM;
    int w = 0, h = 0, i, x, y, left, top;
    for (i = 0; i < 3 && !fits(parts[i], VIEW_W + 2 * marginX, VIEW_H + 16 + 2 * marginY, &w, &h); i++) { }
    if (i == 3) fits(parts[i], VIEW_W + 2 * marginX, VIEW_H + 16 + 2 * marginY, &w, &h);
    if (w > FLOW_MAX_W) w = FLOW_MAX_W;
    if (h > FLOW_MAX_H) h = FLOW_MAX_H;
    if (table->w != w || table->h != h || spacing != parts[i] / 3.0f) {
        table->w = w;
        table->h = h;
        spacing = parts[i] / 3.0f;
        ready = 0;
    }
    left = (int)floorf((f->x - marginX - AROUND) / spacing);
    top = (int)floorf((f->y - marginY - AROUND) / spacing);
    if (!ready || f->time != step) {
        int fresh = !ready || f->time != step + 1 || left != mist.left || top != mist.top;
        if (ground_step(f->time)) fresh = 1;
        s->windX = f->windX / (256 * spacing);
        s->windY = f->windY / (256 * spacing);
        if (!ready || f->time != step + 1) flow_start(w, h, s->windX, s->windY);
        else flow_move(left - mist.left, top - mist.top);
        mist.left = left;
        mist.top = top;
        if (fresh) {
            for (y = 0; y < h; y++) for (x = 0; x < w; x++)
                walls[y * w + x] = (unsigned char)ground_blocked((int)floorf((left + x + 0.5f) * spacing), (int)floorf((top + y + 0.5f) * spacing));
            flow_walls(walls);
        }
        s->hold = 0.98f;
        s->curl = f->place->wind.swirl * 0.01f;
        s->count = stir_near(f, push, w, h);
        flow_step(s);
    }
    mist.cell = spacing;
    mist.offX = (f->x + VIEW_W / 2) / spacing - mist.left - 0.5f - w / 2.0f;
    mist.offY = (f->y + VIEW_H / 2) / spacing - mist.top - 0.5f - h / 2.0f;
}

int mist_camera(int *x, int *y) {
    *x = camX;
    *y = camY;
    return ready && among;
}

void mist_area(int *l, int *t, int *r, int *b) {
    *l = (int)floorf(mist.left * spacing) + 1;
    *t = (int)floorf(mist.top * spacing) + 1;
    *r = (int)floorf((mist.left + mist.table.w) * spacing) - 1;
    *b = (int)floorf((mist.top + mist.table.h) * spacing) - 1;
}

static float look(const float *c, float x, float y, int row) {
    int l = (int)x, t = (int)y;
    x -= l;
    y -= t;
    c += (t * row + l) * 4;
    return (c[0] + (c[4] - c[0]) * x) * (1 - y) + (c[row * 4] + (c[row * 4 + 4] - c[row * 4]) * x) * y;
}

int mist_speed(float x, float y, float *dx, float *dy) {
    const float *c = flow_cells();
    int w = mist.table.w, h = mist.table.h;
    *dx = *dy = 0;
    if (!ready || !among) return 0;
    x = x / spacing - mist.left - 0.5f;
    y = y / spacing - mist.top - 0.5f;
    if (!(x >= 0.5f && y >= 0.5f && x < w - 1 && y < h - 1)) return 0;
    /* What goes to the right is known at a cell's right side, what goes down at its bottom. */
    *dx = look(c, x - 0.5f, y, w) * spacing;
    *dy = look(c + 1, x, y - 0.5f, w) * spacing;
    return 1;
}

Mist *mist_flow(const VapourField *f) {
    FlowPush push[MAX_PUFFS * 2 + BURSTS];
    FlowStep s = { .curl = mist_settings.curl * 0.01f, .keep = mist_settings.fade * 0.01f,
                   .passes = mist_settings.passes, .push = push };
    if (among != f->place->among) ready = 0;
    if (!ready) memset(bursts, 0, sizeof bursts);
    among = f->place->among;
    camX = f->x;
    camY = f->y;
    if (among) near_by(f, &s, push);
    else far_away(f, &s, push);
    if (!ready || step != f->time) mist.table.changed = 1;
    mist.table.bend = flow_cells();
    ready = 1;
    step = f->time;
    return &mist;
}
