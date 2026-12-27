/* flakes.c  --  the snow of Sno 3 far behind the level and close to the eye, see flakes.h
 *
 * The console has two layers of 21 by 16 tiles with a few pictures one after the other. Here their flakes are cut out, start where
 * they were drawn, and then each goes with the wind. Those at Klaymen's distance are grains (grains.c). */
#include "budget.h"
#include <math.h>
#include <string.h>

#include "air.h"
#include "flakes.h"
#include "surface.h"
#include "vapour.h"
#include "view.h"

extern void AddPrim(void *ot, void *p);

enum { SHAPES = 1500, DOTS = 6000, LARGE = 5, TWICE = 2 };      /* TWICE: the picture is laid out so many times both ways */
typedef struct Shape { short from, count, x, y; } Shape;
typedef struct Fly { float x, y, dx, dy, own; short shape; } Fly;
static struct Set {
    FlakeDot dots[DOTS];
    Shape shapes[SHAPES];
    Fly flies[SHAPES * TWICE * TWICE];
    int dotCount, shapeCount, w, h;
    unsigned time;
} sets[2];

void vapour_no_flakes(void) { sets[0].shapeCount = sets[1].shapeCount = 0; }
unsigned *vapour_flakes_room(int dots) {
    static unsigned room[21 * 16 * 16 * 16];
    return dots <= (int)(sizeof room / sizeof room[0]) ? room : 0;
}
int vapour_has_flakes(int near) { return sets[near].shapeCount > 0; }

/* All that hangs together is one flake. rgb: 0 = nothing there. */
void vapour_flakes(int near, unsigned *rgb, int w, int h) {
    struct Set *s = &sets[near];
    int x, y, i, k;
    s->dotCount = s->shapeCount = 0;
    s->w = w * TWICE;
    s->h = h * TWICE;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        short todo[256][2];
        Shape *one = &s->shapes[s->shapeCount];
        int n = 0;
        if (!rgb[y * w + x] || s->shapeCount == SHAPES || s->dotCount > DOTS - 256) continue;
        *one = (Shape){ (short)s->dotCount, 0, (short)x, (short)y };
        todo[n][0] = (short)x;
        todo[n++][1] = (short)y;
        while (n) {
            int cx = todo[--n][0], cy = todo[n][1], dx, dy;
            unsigned c = rgb[cy * w + cx];
            if (!c) continue;
            rgb[cy * w + cx] = 0;
            s->dots[s->dotCount++] = (FlakeDot){ (signed char)(cx - x), (signed char)(cy - y), c & 255, c >> 8 & 255, c >> 16 & 255 };
            one->count++;
            for (dy = -1; dy <= 1; dy++) for (dx = -1; dx <= 1; dx++) {
                int nx = cx + dx, ny = cy + dy;
                if (nx < 0 || ny < 0 || nx >= w || ny >= h || nx - x > LARGE * 2 || x - nx > LARGE * 2 || ny - y > LARGE * 2 || n > 240) continue;
                if (!rgb[ny * w + nx]) continue;
                todo[n][0] = (short)nx;
                todo[n++][1] = (short)ny;
            }
        }
        for (i = k = 0; i < one->count; i++) k += s->dots[one->from + i].y;      /* its first dot is at its top */
        for (i = 0, k /= one->count; i < one->count; i++) s->dots[one->from + i].y -= k;
        one->y += k;
        s->shapeCount++;
    }
    for (i = 0; i < s->shapeCount * TWICE * TWICE; i++) {
        const Shape *one = &s->shapes[i % s->shapeCount];
        k = i / s->shapeCount;
        s->flies[i] = (Fly){ one->x + k % TWICE * w, one->y + k / TWICE * h, 0, 0, (i * 2654435761u >> 24) / 255.0f, (short)(i % s->shapeCount) };
    }
    s->time = 0;
}

int flakes_any(unsigned any, Flake *out) {
    const struct Set *s = &sets[any % 100 < 14];
    const Shape *one;
    if (!sets[0].shapeCount || !sets[1].shapeCount) return 0;
    one = &s->shapes[(any >> 8) % s->shapeCount];
    out->dots = s->dots + one->from;
    out->count = one->count;
    return 1;
}

static float within(float v, float size) { return v - air_whole(v / size) * size; }

/* Air that only goes round: the slope of a noise, turned by a quarter. It repeats, but is larger than any picture. */
enum { NODE = 32, NODES = 32 };
static float whirls[NODES][NODES][2];
void flakes_step(unsigned time) {
    static float high[NODES + 2][NODES + 2];
    static unsigned last = ~0u;
    float t = time * 0.02f;
    int x, y;
    if (time == last) return;
    last = time;
    for (y = 0; y < NODES + 2; y++) for (x = 0; x < NODES + 2; x++)
        high[y][x] = 80 * air_cloud(x * 0.36f + t * 0.35f, y * 0.36f + t * 0.10f) + 22 * air_cloud(x * 0.81f + 31 + t * 0.55f, y * 0.81f - t * 0.25f);
    for (y = 0; y < NODES; y++) for (x = 0; x < NODES; x++) {
        whirls[y][x][0] = (high[y + 2][x + 1] - high[y][x + 1]) / (2 * NODE);
        whirls[y][x][1] = (high[y + 1][x] - high[y + 1][x + 2]) / (2 * NODE);
    }
}
void flakes_whirl(float x, float y, float *dx, float *dy) {
    float fx = air_whole(x / NODE), fy = air_whole(y / NODE), u = x / NODE - fx, v = y / NODE - fy;
    int l = (int)fx & (NODES - 1), t = (int)fy & (NODES - 1), r = (l + 1) % NODES, b = (t + 1) % NODES;
    *dx = (whirls[t][l][0] * (1 - u) + whirls[t][r][0] * u) * (1 - v) + (whirls[b][l][0] * (1 - u) + whirls[b][r][0] * u) * v;
    *dy = (whirls[t][l][1] * (1 - u) + whirls[t][r][1] * u) * (1 - v) + (whirls[b][l][1] * (1 - u) + whirls[b][r][1] * u) * v;
}

/* scroll: how fast its layer goes with the camera, 0x10000 = as the level. */
void vapour_snow(int near, int camX, int camY, int scroll, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    enum { MOST = 16000 };
    static Dot dots[2][2][MOST];
    static DotPacket packets[2][2];
    struct Set *s = &sets[near];
    Dot *out = dots[near][buffer];
    DotPacket *p = &packets[near][buffer];
    int i, k, n = 0, all = s->shapeCount * TWICE * TWICE, step = time != s->time;
    float level = scroll / 65536.0f, x = camX * level, y = camY * level;
    float size = near ? 1.7f : 0.6f, wind = air_wind(time * 0.02f, 160) * 2.6f * size, l, t, r, b;
    if (!all) return;
    flakes_step(time);
    l = -g_viewMargin - 8;
    t = -g_viewMarginY - 8;
    r = VIEW_W + g_viewMargin + 8;
    b = VIEW_H + g_viewMarginY + 8;
    for (i = 0; i < all; i++) {
        Fly *f = &s->flies[i];
        const Shape *one = &s->shapes[f->shape];
        float px, py, ax, ay;
        if (step) {
            flakes_whirl(f->x / size + near * 300, f->y / size, &ax, &ay);
            f->dx += (wind * (0.8f + 0.4f * f->own) + ax * size - f->dx) * 0.22f;
            f->dy += ((0.35f + 0.45f * f->own) * size + ay * size - f->dy) * 0.22f;
            f->x = within(f->x + f->dx, s->w);
            f->y = within(f->y + f->dy, s->h);
        }
        for (py = t + within(f->y - y - t, s->h); py < b; py += s->h) for (px = l + within(f->x - x - l, s->w); px < r; px += s->w) {
            for (k = 0; k < one->count && n < MOST; k++) {
                const FlakeDot *d = &s->dots[one->from + k];
                out[n++] = (Dot){ px + d->x, py + d->y, f->dx, f->dy, 1, d->r, d->g, d->b };
            }
        }
    }
    s->time = time;
    SetDots(p);
    p->dots = out;
    p->count = n;
    p->level = level;
    if (n) AddPrim(ot, p);
}
