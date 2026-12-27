/*
 * How much more than the original's 320x240 pixels is shown. See port/include/view.h.
 */
#include "game.hh"
#include "wide_view.h"
#include "events.h"
#include "screen.hh"

extern "C" void port_log(const char *fmt, ...);
extern "C" char *getenv(const char *name);
static s32 s_full;

extern "C" void port_view_full() { s_full++; }
/* Soar Head has a glaring blue there, which the original's picture never showed: beside it, it does show. The night instead. */
extern "C" void port_view_back(u8 *colour) {
    if (colour[0] || colour[1] || colour[2] != 255) return;
    colour[2] = 20;
}

/* The game fades a sound out over the 160 pixels beside its picture. At the end of
 * a level the player can be further out than that here, and still be shown. */
extern "C" int port_view_pan(int x) {
    int m = g_viewMargin;
    if (x < -m) return x + m;
    if (x > VIEW_W + m) return x - m;
    return (x + m) * VIEW_W / (VIEW_W + 2 * m);
}

/* Foreground scenery can stop abruptly just beyond the original 240 lines.
 * Look for a broad, flat end: four neighbouring tiles with another row behind
 * them and empty space beyond. This ignores lone spikes and small holes. */
static int FlatEnd(const u16 *map, int cols, int rows, int row, int outward, int first, int last) {
    int inside = row - outward, outside = row + outward;
    if (inside < 0 || inside >= rows) return 0;
    int run = 0;
    for (int x = first; x < last; x++) {
        if (map[row * cols + x] && map[inside * cols + x] &&
            (outside < 0 || outside >= rows || !map[outside * cols + x])) {
            if (++run >= 4) return 1;
        } else run = 0;
    }
    return 0;
}

/* Use the layer's own coordinates, as in BigLayer::Scroll. Check the extra
 * strips of the requested view even while close, so it cannot oscillate. */
static int Exposed(GameState *g, int mx, int my, int ahead) {
    int count = g->level.LayerCount();
    for (int i = 0; i < count; i++) {
        LayerDef *d = g->level.Layer(i);
        if (d->skip || d->kind == 3 || d->repeatX || d->stretchX || d->repeatY ||
            d->scrollX < 0 || d->scrollY < 0 || (d->scrollX <= 0x10000 && d->scrollY <= 0x10000)) continue;
        int x = (long long)g->camX * d->scrollX >> 16;
        int y = (long long)g->camY * d->scrollY >> 16;
        if (d->fromRight) x = d->w * 16 - VIEW_W - x;
        if (d->fromBottom) y = d->h * 16 - VIEW_H - y;
        int cols = d->area.r, rows = d->area.b;
        int first = ((x - mx - ahead) >> 4) - d->area.l;
        int last = ((x + VIEW_W + mx + ahead + 15) >> 4) - d->area.l;
        if (first < 0) first = 0;
        if (last > cols) last = cols;
        if (last - first < 4) continue;
        const u16 *map = g->level.Tilemap(i);
        if (!map) continue;
        for (int side = -1; side <= 1; side += 2) {
            /* Count the top of a tile above and its bottom below. Allow
             * one row inside the normal picture for camera shake. */
            int start = side < 0 ? y - my - 24 : y + VIEW_H - 16;
            int end = side < 0 ? y + 16 : y + VIEW_H + my + 24;
            int base = d->area.t + (side > 0);
            int low = ((start + 15) >> 4) - base, high = (end >> 4) - base;
            if (low < 0) low = 0;
            if (high >= rows) high = rows - 1;
            for (int row = low; row <= high; row++)
                if (FlatEnd(map, cols, rows, row, side, first, last)) return 1;
        }
    }
    return 0;
}

extern "C" int camera_wanted(void) __attribute__((weak));

static void FrameView(GameState *g, int normal, int &x, int &y) {
    enum { STEPS = 24, HOLD = 16 };
    static int step, wait;
    static Entity *who;
    static u32 last;
    if (who != g->player || last != g->frame) {
        /* Allow six foreground pixels of travel per step in either direction.
         * Hold briefly through gaps between neighbouring structures. */
        int close = Exposed(g, x, y, STEPS * 6);
        if (who != g->player || g->frame - last != 1) {
            step = close ? 0 : STEPS;
            wait = 0;
        }
        if (close) {
            wait = HOLD;
            if (step) step--;
        } else if (wait) wait--;
        else if (step < STEPS) step++;
        who = g->player;
        last = g->frame;
    }
    /* Ease at both ends. Zero is the normal wide view, even on a display
     * where whole pixels leave bars above and below it. */
    int part = step * step * (3 * STEPS - 2 * step);
    int whole = STEPS * STEPS * STEPS;
    x = normal + ((x - normal) * part + whole / 2) / whole;
    y = (y * part + whole / 2) / whole;
    g_viewTransition = step > 0 && step < STEPS;
}

/* The menus, the results and the recorded demos stay as they were: their pages
 * are 320 pixels wide, and a demo only works out if everything is made when it
 * was in the original. A small level is shown no wider than it is, but one of just
 * a screen is: port/cxx/extra/wide_layers.cc mirrors it. */
extern "C" void port_view_update() {
    static const char *log = getenv("PORT_LOG_MEMORY");
    if (log && g_pGameState && g_pGameState->frame % 100 == 0)
    {
        int now, most, all;
        port_more_used(&now, &most, &all);
        port_log("memory: %d free, %d at the least; %d textures refused; %d more lent; extra texture memory %d, %d at the most, of %d",
                 g_pScreen->unitsLeft * 16, g_pScreen->lowest * 16, s_full, g_heapSpare * 16, now, most, all);
    }
    int x = 0, y = 0, normal = 0;
    g_viewAdaptive = g_viewTransition = 0;
    u8 room = 0;
    GameState *g = g_pGameState;
    if (g && g->level.tileHeader && !evil_demo_plain(g->demo) && (g->player || g_viewFree)
        && !(g->level.Flags() & (LEVEL_MENU | LEVEL_RESULTS))) {
        s32 wide = g->limitLeft || g->limitRight || g_viewFree ? g->levelRight : 0;
        s32 high = g->limitTop || g->limitBottom || g_viewFree ? g->levelBottom - 10 : 0;     /* the camera stays 5 away */
        room = g->levelRight == VIEW_W;
        if (room) wide = 0;
        port_gpu_view_margin(wide, high, &normal, &x, &y);
        if (wide && x > (wide - VIEW_W) / 2) x = (wide - VIEW_W) / 2;
        if (high && y > (high - VIEW_H) / 2) y = (high - VIEW_H) / 2;
        if (y > 0 && x >= normal && !room && !g_viewFree && port_view_wide() && camera_wanted && camera_wanted()
            && g->subject == g->player && !(g->level.Flags() & (LEVEL_FINN | LEVEL_RUNN | LEVEL_SOAR | LEVEL_GLIDE))) {
            g_viewAdaptive = 1;
            if (!g_viewKept) FrameView(g, normal, x, y);
        }
    }
    g_viewMargin = x > 0 ? x : 0;
    g_viewMarginY = y > 0 ? y : 0;
    g_viewEdge = room ? 0 : g_viewMargin;
    if (g_viewKept) {
        if (g_viewMargin > g_playMargin) g_viewMargin = g_playMargin;
        if (g_viewMarginY > g_playMarginY) g_viewMarginY = g_playMarginY;
        /* A replay already contains every intermediate camera bound. */
        g_viewTransition = g_viewAdaptive && (g_viewMargin > normal || g_viewMarginY > 0)
                           && (g_viewMargin < x || g_viewMarginY < y);
        g_viewEdge = g_playEdge;
        return;
    }
    if (g && g->demo) {                     /* it has to stay the same game: only what is drawn is wider */
        g_playMargin = g_playMarginY = g_playEdge = 0;
        return;
    }
    g_playMargin = g_viewMargin;
    g_playMarginY = g_viewMarginY;
    g_playEdge = g_viewEdge;
}
