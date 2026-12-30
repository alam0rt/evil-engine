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

/* A lift takes the air along to its own speed, and steam with it; who is in it is in its way. */
enum { LIFT_PARTS = 60 };
#define LIFT_SPEED 1.6f                 /* pixels per step */
static int raise(const VapourField *f, FlowPush *out, int w, int h) {
    int i, y, n = 0, r = (int)(f->liftWide / spacing + 0.5f);
    float one = 1 / spacing;
    if (r < 2) r = 2;
    for (i = 0; i < f->liftCount; i++) {
        float x = (f->lifts[i] + f->x) * one - mist.left - 0.5f;
        int parts = 0;
        if (x < r || x >= w - r) continue;
        for (y = r; y < h - r && parts < LIFT_PARTS; y += r, parts++) {
            float dx, dy;
            mist_speed((x + 0.5f + mist.left) * spacing, (y + 0.5f + mist.top) * spacing, &dx, &dy);
            out[n++] = (FlowPush){ x, y, -dx * 0.03f * one, dy > -LIFT_SPEED ? -(LIFT_SPEED + dy) * 0.10f * one : 0, 0.10f, r };
        }
    }
    for (i = 0; i < f->insideCount; i++) {
        const Inside *in = &f->inside[i];
        float wide = (in->w < in->h ? in->w : in->h) * 0.40f * one;
        for (y = 0; y < 2; y++)
            out[n++] = (FlowPush){ (in->x + in->w * 0.5f + f->x) * one - mist.left - 0.5f, (in->y + in->h * (0.3f + 0.4f * y) + f->y) * one - mist.top - 0.5f,
                                   0, 0, 0, (int)(wide + 1), 0.10f };
    }
    return n;
}

static int stir_near(const VapourField *f, FlowPush *out, int w, int h) {
    int i, n = 0, r = (int)(14 / spacing + 0.5f);
    float one = 1 / spacing, carried = f->foggy ? 0.55f : 0.30f;       /* fog shows more of it */
    if (r < 2) r = 2;
    for (i = 0; i < f->count; i++) {
        const Puff *p = &f->puffs[i];
        float x = (p->x + f->x) * one - mist.left - 0.5f, y = (p->y + f->y) * one - mist.top - 0.5f;
        if (x < -r || x >= w + r || y < -r || y >= h + r) continue;
        if (p->dx || p->dy) out[n++] = (FlowPush){ x, y, p->dx * carried * one, p->dy * carried * one, 0.10f, r };
        if (p->flap) out[n++] = (FlowPush){ x, y, 0, p->flap * 0.8f * one, 0.5f, r };
        if (p->burst) burst(p->x + f->x, p->y + f->y, p->burst);
    }
    for (i = 0; i < BURSTS; i++) {
        /* So many pixels per step at its edge. */
        float wide = (12 + 2 * bursts[i].strong) * one;
        if (bursts[i].left <= 0) continue;
        out[n++] = (FlowPush){ bursts[i].x * one - mist.left - 0.5f, bursts[i].y * one - mist.top - 0.5f, 0, 0, f->foggy ? 0.15f : 0.5f,
                               (int)(wide + 0.5f), bursts[i].strong * one * 8 / wide * bursts[i].left / LASTS };
        bursts[i].left--;
    }
    return n;
}

/* So many pixels of it are on the grid. */
static int stoke(const VapourField *f, FlowFire *out) {
    int i, n = 0;
    float one = 1 / spacing, x0 = f->x * one - mist.left, y0 = f->y * one - mist.top;
    for (i = 0; i < f->fireCount; i++) {
        const Fire *p = &f->fires[i];
        out[n++] = (FlowFire){ p->x * one + x0, p->y * one + y0, (p->x + p->w) * one + x0, (p->y + p->h) * one + y0,
                               p->heat * 0.01f, p->up * one, p->soot * 0.01f, p->part * 0.01f };
    }
    return n;
}

static int in_sight(const VapourField *f) {
    int i, x = g_viewMargin + AROUND, y = g_viewMarginY + AROUND;
    for (i = 0; i < f->fireCount; i++) {
        const Fire *p = &f->fires[i];
        if (p->x + p->w > -x && p->x < VIEW_W + x && p->y + p->h > -y && p->y < VIEW_H + y) return 1;
    }
    return 0;
}

/* Which cells have a wall. After the camera has moved (right, down), only the ones that are new are asked for. */
static void look_at_walls(int w, int h, int right, int down, int all) {
    static unsigned char walls[2][FLOW_MAX_W * FLOW_MAX_H];
    static int now;
    const unsigned char *old = walls[now];
    unsigned char *to = walls[now ^= 1];
    int x, y;
    for (y = 0; y < h; y++) {
        int from = y + down, l = right < 0 ? -right : 0, r = right > 0 ? w - right : w;     /* known: l to r */
        if (all || from < 0 || from >= h || l >= r) l = r = 0;
        else memcpy(to + y * w + l, old + from * w + l + right, r - l);
        for (x = 0; x < w; x++) {
            if (x == l && l < r) x = r;
            if (x < w) to[y * w + x] = (unsigned char)ground_blocked((int)floorf((mist.left + x + 0.5f) * spacing),
                                                                     (int)floorf((mist.top + y + 0.5f) * spacing));
        }
    }
    flow_walls(to);
}

static void near_by(const VapourField *f, FlowStep *s, FlowPush *push) {
    static const int parts[] = { 12, 16, 24, 48 };      /* 4, 5 1/3, 8 and 16 pixels */
    FlowFire fires[MAX_FIRES];
    SurfaceTable *table = &mist.table;
    int marginX = (g_viewMargin + CALM - 1) / CALM * CALM, marginY = (g_viewMarginY + CALM - 1) / CALM * CALM;
    int w = 0, h = 0, i, left, top;
    int high = VIEW_H + 16 + 2 * marginY + (f->foggy ? f->place->fogHigh : 0);    /* the floor of fog that is to be seen */
    FlowFog fog;
    for (i = 0; i < 3 && !fits(parts[i], VIEW_W + 2 * marginX, high, &w, &h); i++) { }
    if (i == 3) fits(parts[i], VIEW_W + 2 * marginX, high, &w, &h);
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
        int anew = !ready || f->time != step + 1, right = left - mist.left, down = top - mist.top;
        int other = ground_step(f->time);
        s->windX = f->windX / (256 * spacing);
        s->windY = f->windY / (256 * spacing);
        if (anew) flow_start(w, h, s->windX, s->windY);
        else flow_move(right, down);
        mist.left = left;
        mist.top = top;
        if (anew || other || right || down) look_at_walls(w, h, right, down, anew || other);
        s->hold = 0.98f;
        s->curl = f->place->wind.swirl * 0.01f;
        s->count = stir_near(f, push, w, h);
        s->count += raise(f, push + s->count, w, h);
        s->fires = fires;
        s->fireCount = f->burning ? stoke(f, fires) : 0;
        s->lift = 0.06f / spacing;
        s->cool = 0.90f;
        s->thin = SMOKE_GOES;
        s->hang = 0.50f;
        if (f->foggy) {
            fog = (FlowFog){ .amount = f->place->fog * 0.01f, .high = f->place->fogHigh / spacing, .cell = spacing, .left = left,
                             .weight = 0.14f / spacing, .drag = 0.05f, .back = 0.03f, .gone = 0.015f, .dry = 0.15f };
            s->fog = &fog;
            s->keep = 1;
            s->rest = 0.05f;
        }
        if (f->foggy && f->place->wind.every == VAPOUR_WEATHER) {      /* what is blown off a floor is to be seen as it falls */
            fog.gone = 0.006f;
            fog.weight *= 2.5f;
        }
        flow_step(s);
        mist.fumes.changed = 1;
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

SurfaceTable *mist_fumes(int *l, int *t, int *r, int *b) {
    int box[4];
    const float *cells = ready && among ? flow_fumes(box) : 0;
    if (!cells) return 0;
    mist.fumes.bend = cells;
    mist.fumes.w = mist.table.w;
    mist.fumes.h = mist.table.h;
    *l = (int)floorf((mist.left + box[0] - 1) * spacing) - camX;
    *t = (int)floorf((mist.top + box[1] - 1) * spacing) - camY;
    *r = (int)floorf((mist.left + box[2] + 1) * spacing) - camX;
    *b = (int)floorf((mist.top + box[3] + 1) * spacing) - camY;
    return &mist.fumes;
}
int mist_foggy(SheetBox *out) {
    const float *c = flow_cells() + 2;
    int x, y, w = mist.table.w, h = mist.table.h, l = w, t = h, r = -1, b = -1;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++, c += 4) if (*c > 0.02f) {     /* less is nothing to k_fog in vapour_pc.c */
        if (x < l) l = x;
        if (x > r) r = x;
        if (y < t) t = y;
        b = y;
    }
    *out = (SheetBox){ (int)floorf((mist.left + l - 1) * spacing) - camX, (int)floorf((mist.top + t - 1) * spacing) - camY,
                       (int)ceilf((mist.left + r + 2) * spacing) - camX, (int)ceilf((mist.top + b + 2) * spacing) - camY };
    return r >= 0;
}
float mist_heat(float x, float y) {
    int box[4], cx = (int)floorf(x / spacing) - mist.left, cy = (int)floorf(y / spacing) - mist.top;
    const float *cells = ready && among ? flow_fumes(box) : 0;
    return cells && cx >= 0 && cy >= 0 && cx < mist.table.w && cy < mist.table.h ? cells[(cy * mist.table.w + cx) * 4] : 0;
}

/* Only a fire can be what is computed for. */
static int nothing(const VapourField *f) {
    const VapourPlace *p = f->place;
    int box[4];
    return p->among && p->fires && !f->liftCount && !(f->r | f->g | f->b) && !(p->grains && p->grainCount) && !p->wind.x && !p->wind.y
        && !in_sight(f) && !(ready && flow_fumes(box));
}

Mist *mist_flow(const VapourField *f) {
    FlowPush push[MAX_PUFFS * 2 + BURSTS + MAX_LIFTS * LIFT_PARTS + MAX_INSIDE * 2];
    FlowStep s = { .curl = mist_settings.curl * 0.01f, .keep = mist_settings.fade * 0.01f,
                   .passes = mist_settings.passes, .push = push };
    if (nothing(f)) {
        ready = 0;
        return 0;
    }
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
