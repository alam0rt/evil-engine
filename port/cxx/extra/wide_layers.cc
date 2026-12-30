/* =============================================================================
 * wide_layers.cc  --  tile layers in a picture wider than 320 pixels
 * =============================================================================
 * - Layers that repeat (SmallGrid, MidGrid) hold every tile once. The renderer
 *   is told how far apart the copies are (SetRepeat).
 * - Large layers (BigGrid) hold 21 columns of packets. With a margin their
 *   packets are made anew each frame instead, for all the columns shown. So
 *   they are with g_viewAround.
 * - Fixed backdrops are 320 pixels wide in 53 stages. They are continued to
 *   both sides as mirror images, so that no edge shows.
 * - Zoomed out, all that lies behind the level (it moves slower than the camera) is
 *   made bigger instead, see fit_layer.
 *
 * - A level of one screen's width (three of the bosses) has nothing beside it, so
 *   all its layers are continued like that.
 *
 * The packets come from host memory: the game's heap keeps its layout. It is written like
 * src/cxx, for the names of the fields; the functions are in view.h.
 * ========================================================================== */
#include "game.hh"
#include "view.h"
#include "port_hooks.h"
#include "port_runtime.h"

extern "C" {
char *getenv(const char *name);
int g_viewMargin, g_viewMarginY, g_viewEdge, g_viewAround, g_viewFree;
int g_viewAdaptive, g_viewTransition, g_viewTied, g_viewWhole;
int g_playMargin, g_playMarginY, g_playEdge, g_viewKept;
int (*g_viewFar)(void);
}

typedef struct {
    void *grid;
    s32   stepX, stepY;     /* in pixels; 0 = does not repeat */
    u8    mirror;
    u8    room;             /* of a level of one screen's width */
    u8    wrapX, wrapY;     /* it does repeat, and that was to be seen */
    s32   scrollX, scrollY, speedX, speedY, levelW, levelH;
    s32   firstX, columns, repeatX;             /* for the log */
} LayerNote;

static LayerNote *find_note(void *grid);
static LayerNote s_notes[64];
static u32       s_next;

void port_view_note_layer(void *grid, int firstColumn, int columns, int w, int h,
                          int wrapX, int wrapY, int scrollX, int speedX, int levelWidth) {
    LayerNote *n = 0;
    u32 i;
    if (g_portHooks.layer_made) g_portHooks.layer_made(grid);
    /* A new layer can get the memory of one from an earlier level. */
    for (i = 0; i < 64 && !n; i++) {
        if (s_notes[i].grid == grid) n = &s_notes[i];
    }
    if (!n) n = &s_notes[s_next++ % 64];
    n->grid = grid;
    /* What never moves was only ever seen as far as 320 pixels. Some have one more column, with anything in it. */
    if (firstColumn == 0 && scrollX == 0 && speedX == 0 && columns > 20 && levelWidth > 320) columns = 20;
    n->firstX = firstColumn;
    n->columns = columns;
    n->repeatX = wrapX;
    n->stepX = wrapX ? w * 16 : 0;
    n->stepY = wrapY ? h * 16 : 0;
    n->mirror = n->room = 0;
    n->wrapX = wrapX && (scrollX || speedX);
    n->scrollX = scrollX;
    n->speedX = wrapX ? speedX : 0;
    n->levelW = levelWidth;
    n->levelH = 0;
    /* A backdrop: slower than the level, and in the original its picture always
     * reaches from one side of the screen to the other. One that is said to
     * repeat but never moves was never seen to, and does not fit itself. */
    if ((!wrapX || (scrollX == 0 && speedX == 0)) && scrollX >= 0 && scrollX < 0x10000 && firstColumn == 0) {
        s32 needed = 320 + (s32)(((long long)(levelWidth - 320) * scrollX) >> 16);
        if (levelWidth >= 320 && columns * 16 + 15 >= needed) {
            n->stepX = columns * 16;
            n->mirror = REPEAT_MIRROR_X;
        }
    }
    /* A boss in a room of one screen: all of it is mirrored at the sides of the room. */
    if (levelWidth == 320 && !(wrapX && (scrollX || speedX))) {
        n->stepX = 320;
        n->mirror = REPEAT_MIRROR_X;
        n->room = 1;
    }
}

void port_view_note_rows(void *grid, int firstRow, int rows, int wrapY, int scrollY, int speedY, int levelHeight) {
    LayerNote *n = find_note(grid);
    if (n) {
        n->wrapY = wrapY && (scrollY || speedY);
        n->scrollY = scrollY;
        n->speedY = wrapY ? speedY : 0;
        n->levelH = levelHeight;
        if (getenv("PORT_LOG_LAYERS"))
            port_log("layer: x %d+%d repeats %d scroll %.3f speed %d of %d | y %d+%d repeats %d scroll %.3f speed %d of %d",
                     n->firstX, n->columns, n->repeatX, n->scrollX / 65536.0, n->speedX, n->levelW,
                     firstRow, rows, wrapY, scrollY / 65536.0, speedY, levelHeight);
    }
    /* The Shriney Guard's slime: a strip that runs down behind the curtain, from where
     * it is copied to the falls. It is not to be seen itself. */
    if (n && n->room && wrapY && speedY) n->stepX = n->mirror = 0;
    /* A fixed backdrop in two halves (Soar Head 4): each goes on beside the 320 pixels like a whole one. */
    if (n && !n->stepX && !n->scrollX && !n->speedX && !scrollY && !speedY && n->levelW > 320 && n->columns < 20 && firstRow == 0 && rows >= 15
        && (n->firstX == 0 || n->firstX + n->columns == 20)) {
        n->stepX = 320;
        n->mirror = REPEAT_MIRROR_X;
    }
    if (!n || scrollY < 0 || scrollY >= 0x10000 || firstRow != 0) return;
    if (!wrapY || (scrollY == 0 && speedY == 0)) {
        s32 needed = 240 + (s32)(((long long)(levelHeight - 240) * scrollY) >> 16);
        if (levelHeight >= 240 && rows * 16 + 15 >= needed) {
            n->stepY = rows * 16;
            n->mirror |= REPEAT_MIRROR_Y;
        }
    }
}

static LayerNote *find_note(void *grid) {
    u32 i;
    for (i = 0; i < 64; i++) {
        if (s_notes[i].grid == grid) return &s_notes[i];
    }
    return 0;
}

void port_view_layer_size(void *grid, int *stepX, int *stepY) {
    LayerNote *n = find_note(grid);
    *stepX = n && !(n->mirror & REPEAT_MIRROR_X) ? n->stepX : 0;
    *stepY = n && !(n->mirror & REPEAT_MIRROR_Y) ? n->stepY : 0;
}

/* ---- packets for one frame, one set for each screen buffer --------------- */
#define POOL_BYTES 0x800000    /* zoomed out: 8000 tiles in each of a dozen layers */
static u8  s_pool[2][POOL_BYTES] __attribute__((aligned(8)));
static u32 s_used[2];
static s32 s_poolBuffer = -1;

static u8 *take(u32 bytes) {
    s32 buf = g_pScreen->buffer;
    u8 *p;
    if (buf != s_poolBuffer) {
        s_poolBuffer = buf;
        s_used[buf] = 0;
    }
    if (s_used[buf] + bytes > POOL_BYTES) return 0;
    p = s_pool[buf] + s_used[buf];
    s_used[buf] += bytes;
    return p;
}

void *port_view_packet(unsigned bytes) {
    static u8 spare[256];       /* written to, but never seen */
    u8 *p = take((bytes + 7) & ~7u);
    return p ? p : spare;
}

/* Zoomed out, W pixels are shown where the original showed 320. What is behind the level was made
 * for those 320, and for as far as it moves while the camera crosses the level. It is made so much
 * bigger that this covers the W pixels just as well, at the same speed; and as much in the
 * other direction, so that it keeps its shape. The faster it moves, the less it grows,
 * so that near and far still fit each other. What repeats in both directions fills the picture by itself. */
#define NEAR 0xE000         /* 7/8 of the camera's speed: a wall just behind the level, which has to stay with it */
typedef struct { float size, moveX, moveY; } Fit;

static float share(s32 scroll) { return scroll / 65536.0f; }

/* How far that goes in one direction, in the original and now. */
static float made_for(s32 shown, s32 level, s32 scroll) {
    return shown + (level > shown ? level - shown : 0) * share(scroll);
}

static int fit_layer(const LayerNote *n, s16 drawX, s16 drawY, Fit *f) {
    s32 wide = VIEW_W + 2 * g_viewMargin, high = VIEW_H + 2 * g_viewMarginY;
    float wasX, wasY, isX, isY, x, y;
    if ((!g_viewMarginY && !g_viewAdaptive) || !n || n->room || !n->levelH || (n->wrapX && n->wrapY)) return 0;
    if (n->scrollX < 0 || n->scrollX >= NEAR || n->scrollY < 0 || n->scrollY >= NEAR) return 0;
    /* Tied to the height: as big as ever. Its top is still at the top of the level's picture, and its end at the end. */
    if (g_viewTied && n->wrapX) {
        s32 way = n->levelH - high;
        float at = way > 0 ? (float)(g_pGameState->camY - g_viewMarginY) / way : 0.5f;
        at = at < 0 ? 0 : at > 1 ? 1 : at;
        f->size = 1;
        f->moveX = 0;
        f->moveY = g_viewMarginY * (1.0f - share(n->scrollY)) * (2 * at - 1);
        return 1;
    }
    wasX = made_for(VIEW_W, n->levelW, n->scrollX);
    wasY = made_for(VIEW_H, n->levelH, n->scrollY);
    isX = made_for(wide, n->levelW, n->scrollX);
    isY = made_for(high, n->levelH, n->scrollY);
    x = isX / wasX;
    y = isY / wasY;
    f->size = x > y && !g_viewWhole ? x : y;
    f->moveX = -g_viewMargin * (1.0f - share(n->scrollX)) - (f->size * wasX - isX) / 2;
    f->moveY = -g_viewMarginY * (1.0f - share(n->scrollY)) - (f->size * wasY - isY) / 2;
    /* What it moves by itself grows too, as it starts again after one of its lengths. */
    if (n->speedX) f->moveX += (f->size - 1) * (drawX + (g_pGameState->camX * n->scrollX >> 16));
    if (n->speedY) f->moveY += (f->size - 1) * (drawY + (g_pGameState->camY * n->scrollY >> 16));
    return 1;
}

int port_view_layer_out(void *grid, int firstX, int columns, int firstY, int rows, int wrapX, int wrapY) {
    Drawable *layer = (Drawable *)grid;
    float x = layer->drawX, y = layer->drawY, size = 1.0f;
    s32 beyondX = g_viewMargin + g_viewAround, beyondY = g_viewMarginY + g_viewAround;
    Fit f;
    if (fit_layer(find_note(grid), layer->drawX, layer->drawY, &f)) {
        x += f.moveX;
        y += f.moveY;
        size = f.size;
    }
    if (!wrapX && (x + size * (firstX + columns) * 16 <= -beyondX || x + size * firstX * 16 >= g_pScreen->w + beyondX)) return 1;
    if (!wrapY && (y + size * (firstY + rows) * 16 <= -beyondY || y + size * firstY * 16 >= g_pScreen->h + beyondY)) return 1;
    return 0;
}

int port_view_fit(void *grid, float *size, float *toX, float *toY) {
    Drawable *layer = (Drawable *)grid;
    Fit f;
    *size = 1;
    *toX = *toY = 0;
    if (!grid || !fit_layer(find_note(grid), layer->drawX, layer->drawY, &f)) return 0;
    *size = f.size;
    *toX = f.moveX + (1 - f.size) * layer->drawX;
    *toY = f.moveY + (1 - f.size) * layer->drawY;
    return 1;
}

/* A still picture as wide as the original's screen: in a whole scene it goes on as its mirror image. */
static int goes_on(const LayerNote *n) { return g_viewWhole && !n->wrapX && (n->mirror & REPEAT_MIRROR_X); }

static int add_fit(const LayerNote *n, s16 drawX, s16 drawY, s32 stepX, s32 stepY) {
    Fit f;
    u8 *p;
    if (!fit_layer(n, drawX, drawY, &f)) return 0;
    p = take(REPEAT_PACKET_SIZE);
    if (!p) return 0;
    SetRepeat(p, goes_on(n) ? n->stepX : stepX, stepY, goes_on(n) ? REPEAT_MIRROR_X : 0);
    SetRepeatSize(p, f.size, f.moveX, f.moveY);
    ADD(p);
    return 1;
}

static void add_repeat(LayerNote *n, s32 stepX, s32 stepY) {
    u8 *p;
    if (!stepX && !stepY) return;
    p = take(REPEAT_PACKET_SIZE);
    if (!p) return;
    SetRepeat(p, stepX, stepY, n->mirror);
    ADD(p);
}

void port_view_repeat(void *grid) {
    Drawable *layer = (Drawable *)grid;
    LayerNote *n = find_note(grid);
    if (!n) return;
    if (add_fit(n, layer->drawX, layer->drawY, n->wrapX ? n->stepX : 0, n->wrapY ? n->stepY : 0)) return;
    add_repeat(n, (n->mirror & REPEAT_MIRROR_X) && !g_viewMargin ? 0 : n->stepX,
                  (n->mirror & REPEAT_MIRROR_Y) && !g_viewMarginY ? 0 : n->stepY);
}

static s32 wrapped(s32 v, s32 size) {
    v %= size;
    return v < 0 ? v + size : v;
}

/* Above its first row, where Klaymen comes from, a level has nothing, and a wall at the side of a wide picture would end there.
 * So a wall goes on, as a mirror image: what is as high as this. */
#define WALL 8
static s32 above(const BigGrid *layer, s32 mx, s32 my, s32 cols) {
    s32 k = (-1 - my) % (2 * WALL), y;
    for (y = 0; y < WALL; y++) if (!(layer->map[mx + y * cols] & 0xFFF)) return -1;
    return k < WALL ? k : 2 * WALL - 1 - k;
}

int port_view_wide_grid(void *grid) {
    BigGrid *layer = (BigGrid *)grid;
    LayerNote *n = find_note(grid);
    s16  drawX = layer->drawX, drawY = layer->drawY;
    s16  left = layer->area.l, top = layer->area.t;
    s16  cols = layer->area.r, rows = layer->area.b;        /* how many, here */
    s16  shown = n && n->columns < cols ? n->columns : cols;
    s16  wrapX = layer->wrapW, wrapY = layer->wrapH;
    s32  screenH = g_pScreen->h;
    s32  x0 = (-drawX - g_viewMargin) >> 4, x1 = (-drawX + 320 + g_viewMargin - 1) >> 4;
    s32  y0 = (-drawY - g_viewMarginY) >> 4, y1 = (-drawY + screenH + g_viewMarginY - 1) >> 4;
    int  mirror = g_viewMargin && n && (n->mirror & REPEAT_MIRROR_X);
    int  mirrorY = g_viewMarginY && n && (n->mirror & REPEAT_MIRROR_Y);
    u8  *offset;
    DrMode *head = 0;
    Sprt16 *tail = 0;
    u16  ofs[2];
    s32  x, y;
    Fit  f;
    int  fits = fit_layer(n, drawX, drawY, &f);

    if (!g_viewMargin && !g_viewMarginY && !g_viewAround) return 0;
    x0 -= g_viewAround >> 4; x1 += g_viewAround >> 4;
    y0 -= g_viewAround >> 4; y1 += g_viewAround >> 4;
    if (fits) {
        float left0 = drawX + f.moveX, top0 = drawY + f.moveY;
        s32 around = g_viewAround + 16;
        mirror = mirrorY = 0;
        x0 = (s32)((-g_viewMargin - around - left0) / f.size) / 16 - 1;
        x1 = (s32)((VIEW_W + g_viewMargin + around - left0) / f.size) / 16 + 1;
        y0 = (s32)((-g_viewMarginY - around - top0) / f.size) / 16 - 1;
        y1 = (s32)((VIEW_H + g_viewMarginY + around - top0) / f.size) / 16 + 1;
        /* One that is said to repeat, but was never seen to. */
        if (!n->wrapX) wrapX = 0;
        if (!n->wrapY) wrapY = 0;
        mirror = goes_on(n);
    }
    if (mirror) {               /* the other copies show columns this one does not */
        x0 = left;
        x1 = left + shown - 1;
    }
    if (mirrorY) {
        y0 = top;
        y1 = top + rows - 1;
    }
    for (y = y0; y <= y1; y++) {
        s32 my = (wrapY && !mirrorY ? wrapped(y, wrapY) : y) - top;
        s32 row = my;
        if (my >= rows || (my < 0 && (top || wrapY || rows < WALL || !n || !n->scrollY || !g_viewMargin))) continue;
        for (x = x0; x <= x1; x++) {
            s32 mx = (wrapX && !mirror ? wrapped(x, wrapX) : x) - left;
            u16 cell;
            TileInfo *tile;
            Color *tint;
            DrMode *mode;
            Sprt16 *p;
            if (mx < 0 || mx >= shown) continue;
            if (my < 0 && (row = above(layer, mx, my, cols)) < 0) continue;
            cell = layer->map[mx + row * cols];
            if (!cell) continue;
            mode = (DrMode *)take(sizeof(DrMode) + sizeof(Sprt16));
            if (!mode) break;
            p = (Sprt16 *)(mode + 1);
            tile = layer->tiles + (cell & 0xFFF);
            tint = layer->colors + (cell >> 12);
            SetDrawTPage(mode, 0, 0, tile->tpage | layer->blend << 5);
            SetSprt16(p);
            SetSemiTrans(p, tile->semi);
            SetShadeTex(p, 0);
            p->r0 = tint->r;
            p->g0 = tint->g;
            p->b0 = tint->b;
            p->x0 = (s16)(x << 4);
            p->y0 = (s16)(y << 4);
            p->u0 = tile->u;
            p->v0 = tile->v;
            p->clut = tile->clut;
            CatPrim(mode, p);
            if (tail) CatPrim(tail, mode);
            else head = mode;
            tail = p;
        }
    }
    if (!head) return 1;

    ofs[0] = ofs[1] = 0;
    offset = take(16);
    if (!offset) return 1;
    SetDrawOffset(offset, ofs);
    ADD(offset);
    AddPrims(g_pScreen->frame->ot, head, tail);
    ofs[0] = (u16)drawX;
    ofs[1] = (u16)drawY;
    offset = take(16);
    if (!offset) return 1;
    SetDrawOffset(offset, ofs);
    ADD(offset);
    /* In the other direction all that is shown is there already. */
    if (fits) add_fit(n, drawX, drawY, 0, 0);
    else if (mirror || mirrorY) add_repeat(n, mirror ? n->stepX : 0, mirrorY ? n->stepY : 0);
    return 1;
}
