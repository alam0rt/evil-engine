/* =============================================================================
 * scenery.c  --  what stands behind the ground of a map
 * =============================================================================
 * Pillars, arches and pipes close behind the ground end where the ground of the disc's stage hid it. A made map has its
 * ground elsewhere, so each piece of such a layer that does not go down to the end of the layer, which is never seen,
 *   - goes on as it does so far, if it repeats itself (the towers of the Evil Engine);
 *   - or is let down until its foot is out of the picture;
 *   - or is left out, if it is cut at its top or in its middle, or there is no place for it.
 * Only when a map is made: what is in a saved map stays as it is.
 * ========================================================================== */
#include <stdlib.h>
#include <string.h>

#include "maps.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;

enum { WHOLE = 0x10000, NEAR = WHOLE * 7 / 10, REPEATS = 26, ASIDE = 3, FOOT = 4, LEAST = 4, NARROW = 24, SCREEN = 15 };

typedef struct Block { int l, r, t, b, count; } Block;      /* r and b are after it */
typedef struct Yard { const Stage *s; U16 *cells; int *of; int w, h; } Yard;

static int at(const Yard *y, int c, int r) { return c < 0 || r < 0 || c >= y->w || r >= y->h ? 0 : y->cells[r * y->w + c]; }
/* Of one piece only, 0 = not there or of another. */
static int own(const Yard *y, int id, int c, int r) { return at(y, c, r) && y->of[r * y->w + c] == id ? at(y, c, r) : 0; }

/* Its colour, 0 = one sees through it. */
static int colour(const Stage *s, int cell, int row, int i) {
    const U8 *px = stage_asset(s->tileFile, 300, NULL), *which = stage_asset(s->tileFile, 301, NULL), *list = stage_asset(s->tileFile, 400, NULL), *palette;
    int big = s->header.bigTiles, tile = (cell & 0xFFF) - 1, v;
    if (tile < 0 || tile >= big + s->header.smallTiles || !px || !which || !list) return 0;
    palette = list + 12 + which[tile] * 12;
    palette = list + (palette[0] | palette[1] << 8 | palette[2] << 16);
    v = tile < big ? px[tile * 256 + row * 16 + i] : px[big * 256 + (tile - big) * 128 + row * 8 + i / 2] >> (i & 1) * 4 & 15;
    return palette[v * 2] | palette[v * 2 + 1] << 8;
}
static int there(const Yard *y, int cell, int row, int i) { return (cell & 0xFFF) && colour(y->s, cell, row, i); }
/* So many pixels side by side that end in a line, not at the end of the layer. */
static int flat(const Yard *y, int id, const Block *p, int up, int most) {
    int c, r, i;
    for (r = p->t; r < p->b; r++) {
        int run = 0;
        if (r == (up ? 0 : y->h - 1)) continue;
        for (c = p->l; c < p->r; c++) for (i = 0; i < 16; i++) {
            run = there(y, own(y, id, c, r), up ? 0 : 15, i) && !there(y, at(y, c, r + (up ? -1 : 1)), up ? 15 : 0, i) ? run + 1 : 0;
            if (run > most) return 1;
        }
    }
    return 0;
}
/* What was built into it on the disc left gaps beside it, over something that goes on: a few of those, and it is not whole. */
static int gaps(const Yard *y, int id, const Block *p) {
    int c, r, way, i, n = 0;
    for (r = p->t; r < p->b - 1; r++) for (c = p->l; c < p->r; c++) for (way = -1; way <= 1; way += 2) {
        int below = own(y, id, c + way, r + 1), any = 0;
        if (!there(y, own(y, id, c, r), 15, way > 0 ? 15 : 0) || there(y, at(y, c + way, r), 15, way > 0 ? 0 : 15)) continue;
        for (i = 0; below && i < 16; i++) any += there(y, below, 0, i);
        /* Narrow: then it goes on behind the gap. */
        for (i = 0; any > 3 && i < NARROW; i++) if (there(y, at(y, c + way * (1 + i / 16), r), 15, way > 0 ? i % 16 : 15 - i % 16)) { n++; break; }
    }
    return n > 1 && (p->r - p->l) * 2 > p->b - p->t;
}
/* Only its highest row: what it carries further down may be flat. */
static int flat_top(const Yard *y, int id, const Block *p) {
    Block first = *p;
    first.b = first.t + 1;
    return flat(y, id, &first, 1, 20);
}
/* Do two tiles beside each other, or corner to corner, touch? A hair between them does not part them. */
static int touch(const Yard *y, int c, int r, int dx, int dy) {
    int a = at(y, c, r), b = at(y, c + dx, r + dy), i, k, in, to;
    if (!a || !b) return 0;
    if (dx && dy) return there(y, a, dy > 0 ? 15 : 0, dx > 0 ? 15 : 0) && there(y, b, dy > 0 ? 0 : 15, dx > 0 ? 0 : 15);
    for (i = 0; i < 16; i++) for (in = 0; in < 2; in++) {
        if (!(dx ? there(y, a, i, dx > 0 ? 15 - in : in) : there(y, a, dy > 0 ? 15 - in : in, i))) continue;
        for (k = i ? i - 1 : 0; k <= i + 1 && k < 16; k++) for (to = 0; to < 2; to++) {
            if (dx ? there(y, b, k, dx > 0 ? to : 15 - to) : there(y, b, dy > 0 ? to : 15 - to, k)) return 1;
        }
    }
    return 0;
}
static void gather(Yard *y, int id, int c, int r, Block *p, int *stack) {
    int n = 0, i, k;
    p->l = p->r = c; p->t = p->b = r; p->count = 0;
    y->of[r * y->w + c] = id;
    stack[n++] = r * y->w + c;
    while (n) {
        int now = stack[--n], x = now % y->w, z = now / y->w;
        p->count++;
        if (x < p->l) p->l = x;
        if (x >= p->r) p->r = x + 1;
        if (z < p->t) p->t = z;
        if (z >= p->b) p->b = z + 1;
        for (i = -1; i <= 1; i++) for (k = -1; k <= 1; k++) if ((i || k) && touch(y, x, z, i, k) && !y->of[(z + k) * y->w + x + i]) { y->of[(z + k) * y->w + x + i] = id; stack[n++] = (z + k) * y->w + x + i; }
    }
}
/* Its last rows, without a foot of a few, are those of so many rows before, maybe a little aside: then it goes on like that.
 * up: the same with its first rows. */
static int goes_on(Yard *y, int id, const Block *p, int up) {
    int foot, high, aside, c, r, way = up ? -1 : 1, last = up ? p->t : p->b - 1, tall = p->b - p->t;
    for (foot = 0; foot <= FOOT; foot++) for (high = 2; high <= REPEATS; high++) for (aside = -ASIDE; aside <= ASIDE; aside++) {
        int end = last - way * foot, rows = high / 2 > 5 ? high / 2 : 5, same = 1, some = 0;
        if (foot + rows + high > tall) continue;
        for (r = 0; same && r < rows; r++) for (c = p->l - ASIDE; same && c < p->r + ASIDE; c++) {
            int a = own(y, id, c, end - way * r), b = own(y, id, c - aside, end - way * (r + high));
            if (a != b) same = 0;
            some += a != 0;
        }
        if (!same || some < rows) continue;
        for (r = end + way; r != last + way; r += way) for (c = p->l; c < p->r; c++) if (own(y, id, c, r)) y->cells[r * y->w + c] = 0;
        for (r = end + way; r >= 0 && r < y->h; r += way) for (c = 0; c < y->w; c++) {
            int more = own(y, id, c - aside, r - way * high);
            if (more && !at(y, c, r)) { y->cells[r * y->w + c] = (U16)more; y->of[r * y->w + c] = id; }
        }
        return 1;
    }
    return 0;
}
static void leave_out(Yard *y, int id) { int i; for (i = 0; i < y->w * y->h; i++) if (y->of[i] == id) y->cells[i] = 0; }
static int let_down(Yard *y, int id, const Block *p) {
    int foot = p->b - p->t > 8 ? 2 : 1, by = y->h - p->b + foot, c, r;
    if (p->b - p->t - foot < LEAST) return 0;
    for (r = p->t; r < p->b && r + by < y->h; r++) for (c = p->l; c < p->r; c++) if (own(y, id, c, r) && at(y, c, r + by) && !own(y, id, c, r + by)) return 0;
    for (r = p->b - 1; r >= p->t; r--) for (c = p->l; c < p->r; c++) {
        int cell = own(y, id, c, r);
        if (!cell) continue;
        y->cells[r * y->w + c] = 0;
        y->of[r * y->w + c] = 0;
        if (r + by < y->h) { y->cells[(r + by) * y->w + c] = (U16)cell; y->of[(r + by) * y->w + c] = id; }
    }
    return 1;
}

static void tidy(Stage *s, int layer) {
    StageLayer *l = &s->layers[layer];
    int c, r, i, count = 0, *stack;
    Block *blocks;
    Yard y;
    memset(&y, 0, sizeof(y));
    y.s = s;
    /* A layer may be smaller than the place it is in: all of that is its own from now on. */
    y.cells = s->cells[layer]; y.w = l->r; y.h = l->b;
    y.of = calloc((size_t)(y.w * y.h) + 1, sizeof(int));
    stack = malloc(((size_t)(y.w * y.h) + 1) * sizeof(int));
    blocks = malloc(((size_t)(y.w * y.h) + 1) * sizeof(Block));
    if (y.of && stack && blocks) {
        for (r = 0; r < y.h; r++) for (c = 0; c < y.w; c++) if (at(&y, c, r) && !y.of[r * y.w + c]) { gather(&y, count + 1, c, r, &blocks[count], stack); count++; }
        for (i = 0; i < count; i++) {
            const Block *p = &blocks[i];
            int top = p->t > 0 && flat_top(&y, i + 1, p);
            if (l->t + l->b < SCREEN) leave_out(&y, i + 1);      /* its end is always in the picture */
            else if (p->b == y.h) { if (top || flat(&y, i + 1, p, 0, 12) || gaps(&y, i + 1, p)) leave_out(&y, i + 1); }
            else if (goes_on(&y, i + 1, p, 0)) { if (top && !goes_on(&y, i + 1, p, 1)) leave_out(&y, i + 1); }
            else if (p->t == 0 || !let_down(&y, i + 1, p)) leave_out(&y, i + 1);
        }
        /* The camera's lowest picture ends where the layer does. */
        if (l->t + l->b < l->h) {
            int high = s->header.height * 16 - 240, most = (l->t + l->b) * 16 - 240;
            if (high > 0 && l->scrollY > (int)((long long)(most > 0 ? most : 0) * WHOLE / high)) l->scrollY = (int)((long long)(most > 0 ? most : 0) * WHOLE / high);
        }
    }
    free(blocks);
    free(stack);
    free(y.of);
}
/* The sky of some begins below the top of the picture, and above it is one colour: then rather that of its first line. */
static void sky(Stage *s) {
    const StageLayer *l = &s->layers[0];
    int sum[3] = { 0 }, n = 0, c, i, k, far = 0;
    if (!s->layerCount || s->map.ground[0] || l->scrollY || l->fromBottom || l->t < 1 || l->t > 8 || l->skip || l->kind == 1 || l->kind == 3) return;
    for (c = 0; c < l->r; c++) for (i = 0; i < 16; i++) {
        int cell = s->cells[0][c], v = colour(s, cell, 0, i);
        if (!v) continue;
        for (k = 0; k < 3; k++) sum[k] += (v >> k * 5 & 31) * 8 * l->colours[cell >> 12][k] / 128;
        n++;
    }
    if (n < l->r * 8) return;
    for (k = 0; k < 3; k++) far += abs(sum[k] / n - s->header.back[k]);
    if (far < 90) for (k = 0; k < 3; k++) s->header.back[k] = (U8)(sum[k] / n > 255 ? 255 : sum[k] / n);
}
void map_scenery(Stage *s) {
    Stage *base = s->map.on && !s->map.copy && s->tileFile ? map_base(s->map.look[0] ? s->map.look : s->map.base, s->map.look[0] ? s->map.lookPart : s->map.part) : NULL;
    int i;
    for (i = 0; base && i < s->layerCount; i++) {
        const StageLayer *l = &s->layers[i];
        if (s->map.ground[i] || l->skip || l->kind == 1 || l->kind == 3 || l->repeatX || l->stretchX || l->z >= 1000 || l->speedX || l->speedY) continue;
        /* What is further away has ends that the disc shows too. */
        if (l->r > 0 && l->b > 0 && base->layers[s->map.layerOf[i]].scrollX >= NEAR) tidy(s, i);
    }
    if (base) sky(s);
    stage_close(base);
}
