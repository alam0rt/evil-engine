#include "screen.hh"
#include "drawable.hh"
#include "vapour.h"

#ifdef TARGET_PC
#include "view.h"
#endif

/* Parabolic half waves, period 1024, amplitude 128. */
static int Wave(int phase) {
    int u = phase & 511;
    int h = (u * (512 - u)) >> 9;
    return phase & 512 ? -h : h;
}

/* Two crossing waves focus light where the projected area gets small.
 * A third, slower swell bends the crests and breaks up the grid. */
static int Light(int x, int y, int t) {
    int swell = Wave(2 * x - 3 * y + t);
    int a = 144 - Wave(5 * x + 2 * y + t * 2 + swell);
    int b = 144 - Wave(2 * x - 6 * y - t * 3 - swell);
    return 28 + 9600 / (46 + ((a * b) >> 6));
}

enum { COLS = 10, ROWS = 8, WIDTH = 320 / COLS };

/* A short-lived wake in field space. Spread the moving crest over the
 * four surrounding vertices, preserving the sub-cell part of the motion. */
struct Draft { int x, y; short dx, dy, life; };
static void Wakes(const VapourField *f, int height, short *grid, int cols, int rows, int left, int top) {
    static Draft trail[16];
    static unsigned step, next;
    int i;
    for (i = 0; i < (cols + 1) * (rows + 1); ++i) grid[i] = 0;
    if (step != f->time) {
        for (i = 0; i < 16; ++i) {
            Draft *d = trail + i;
            if (step + 1 != f->time) d->life = 0;
            if (!d->life) continue;
            d->x += d->dx;
            d->y += d->dy;
            --d->life;
        }
        step = f->time;
        for (i = 0; i < (f->place->stir < 0 ? 0 : f->count); ++i) {
            const Puff *p = f->puffs + i;
            if (!p->flap && (step & 7)) continue;
            Draft *d = trail + (next++ & 15);
            d->x = p->x * 8 + f->x;
            d->y = p->y * 8 + f->y;
            d->dx = p->dx * 2;
            d->dy = p->dy * 2 + p->flap;
            d->life = p->flap ? 32 : 12;
        }
    }
    for (i = 0; i < 16; ++i) {
        Draft *d = trail + i;
        if (!d->life) continue;
        int x = (d->x - f->x) >> 3, y = (d->y - f->y) >> 3;
        x -= left;
        y -= top;
        if (x < 0 || x >= cols * WIDTH || y < 0 || y >= rows * height) continue;
        int row = y / height;
        short *g = grid + row * (cols + 1) + x / WIDTH;
        x &= 31;
        y -= row * height;
        g[0] += (32 - x) * (height - y) * d->life >> 8;
        g[1] += x * (height - y) * d->life >> 8;
        g[cols + 1] += (32 - x) * y * d->life >> 8;
        g[cols + 2] += x * y * d->life >> 8;
    }
}

extern "C" void vapour_grid(const VapourField *f, void *ot, int buffer) {
    static DrMode mode[2];
    int height = SCREEN->h / ROWS;  /* 32 on PAL, 30 on NTSC */
#ifdef TARGET_PC
    /* Extend the console grid in whole cells. The centre stays identical.
     * Use private packets so a visual option never touches game memory. */
    enum { MAX_COLS = COLS + 2 * ((VIEW_ZOOM_X + 31) / 32),
           MAX_ROWS = ROWS + 2 * ((VIEW_ZOOM_Y + 29) / 30) };
    static PolyG4 quads[2][MAX_COLS * MAX_ROWS];
    PolyG4 *out = quads[buffer];
    int side = (g_viewMargin + 31) / 32, extra = (g_viewMarginY + height - 1) / height;
    int cols = COLS + 2 * side, rows = ROWS + 2 * extra, left = -side * WIDTH, top = -extra * height;
#else
    enum { MAX_COLS = COLS, MAX_ROWS = ROWS, cols = COLS, rows = ROWS, left = 0, top = 0 };
    if (SCREEN->frame->quadsShaded.used > 100 - COLS * ROWS) return;
#endif
    int light[2][MAX_COLS + 1];
    short grid[(MAX_ROWS + 1) * (MAX_COLS + 1)];
    Wakes(f, height, grid, cols, rows, left, top);
    for (int j = 0; j <= rows; j++) {
        int *now = light[j & 1], *above = light[1 - (j & 1)];
        int y = top + j * height;
        for (int i = 0; i <= cols; i++) {
            int x = left + i * WIDTH;
            now[i] = Light(x + (f->x >> 3), y + (f->y >> 3), f->clock >> 8 & 1023);
            now[i] += grid[j * (cols + 1) + i];
            if (now[i] > 255) now[i] = 255;
            if (!i || !j) continue;
#ifdef TARGET_PC
            PolyG4 *p = out++;
#else
            PolyG4 *p = SCREEN->NewShadedQuad();
#endif
            setlen(p, 8);
            p->code = 0x3A;
            p->x0 = p->x2 = x - WIDTH;
            p->x1 = p->x3 = x;
            p->y0 = p->y1 = y - height;
            p->y2 = p->y3 = y;
#define TINT(n, v) p->r##n = f->r * (v) >> 8; p->g##n = f->g * (v) >> 8; p->b##n = f->b * (v) >> 8
            TINT(0, above[i - 1]);
            TINT(1, above[i]);
            TINT(2, now[i - 1]);
            TINT(3, now[i]);
#undef TINT
            AddPrim(ot, p);
        }
    }
    SetDrawTPage(&mode[buffer], 0, 0, GetTPage(0, 1, 0, 0));
    AddPrim(ot, &mode[buffer]);
}
