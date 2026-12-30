/* joiner.c  --  platforms of any width. See joiner.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "joiner.h"
#include "port_runtime.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;
typedef long long S64;

enum { H = JOIN_ROWS * 16, BAND = 5, FAR = 160, MOST = 1600, INSIDE = 420, LAYERS = 4, NEVER = 30000, WHOLE = 0x10000 };

typedef struct Strip {
    U8 px[H][16][4];
    U16 cell[LAYERS][JOIN_ROWS];
    U8 kind[JOIN_ROWS];
    U8 inside, left, right;                 /* one can stand on it, so high at its two sides */
    U8 first, last;                         /* of its run: nothing before, nothing after */
    int bad;                                /* cut off above or below */
    int number;                             /* among those inside */
    int slice;                              /* so many pixels end above or below at the edge of a tile, and went on there */
    U8 flat[2];                             /* with JOIN_ENDS: so many lines of its floor end straight at the left, right */
    short stump;                            /* and so many pixels below it end in a straight line */
    U8 open[2][H], near[2][H];              /* left, right: it went on there; there is something within 8 pixels */
} Strip;

struct Joiner {
    Strip *strips;
    int count, layers, layer[LAYERS];
    int inside[INSIDE * 2], insideCount, plainCount;        /* the first plainCount are as on the disc; then come those without what would be cut */
    short *cost;                            /* insideCount squared */
    struct Next { int to, more, neat; } *next;    /* the few pairs that can stand side by side, and what that costs */
    int nextOf[INSIDE * 2 + 1];
    JoinWall wall;
};

/* ---- what is on the disc ---------------------------------------------------- */

static U32 get32(const U8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (U32)p[3] << 24; }

/* A tile over what is there already. */
static void put_tile(const Stage *s, const StageLayer *l, int cell, U8 (*to)[16][4]) {
    const U8 *pixels = stage_asset(s->tileFile, 300, NULL), *which = stage_asset(s->tileFile, 301, NULL), *list = stage_asset(s->tileFile, 400, NULL);
    const U8 *tint = l->colours[cell >> 12], *palette;
    int t = (cell & 0xFFF) - 1, big = s->header.bigTiles, x, y, k;
    if (t < 0 || t >= big + s->header.smallTiles || !pixels || !which || !list) return;
    palette = list + get32(list + 12 + which[t] * 12);
    for (y = 0; y < 16; y++) for (x = 0; x < 16; x++) {
        int c = t < big ? pixels[t * 256 + y * 16 + x] : pixels[big * 256 + (t - big) * 128 + y * 8 + x / 2] >> (x & 1) * 4 & 15;
        c = palette[c * 2] | palette[c * 2 + 1] << 8;
        if (!c) continue;
        for (k = 0; k < 3; k++) {
            int v = (c >> k * 5 & 31) * 8 * tint[k] / 64;
            to[y][x][k] = (U8)(v > 255 ? 255 : v);
        }
        to[y][x][3] = 255;
    }
}
static int floor_at(const Stage *s, int x, int y) {
    int kind = stage_kind_at(s, x, y);
    return (kind == 0x65 || (kind && kind < 0x3C)) && !stage_kind_at(s, x, y - 1) && !stage_kind_at(s, x, y - 2) ? kind : 0;
}
static int height(int kind, int x) { return kind == 0x65 ? 16 : port_editor_slope(kind, x); }
static int cell_of(const Stage *s, int layer, int x, int y) {
    const StageLayer *l = &s->layers[layer];
    x -= l->l;
    y -= l->t;
    return x < 0 || y < 0 || x >= l->r || y >= l->b ? 0 : s->cells[layer][y * l->r + x];
}
static int walls(const Stage *s, int i) {
    const StageLayer *l = &s->layers[i];
    return l->scrollX == WHOLE && l->scrollY == WHOLE && !l->repeatX && !l->stretchX && !l->repeatY && l->kind != 3 && !l->skip && l->z >= 800 && l->z < 1300;
}

/* What does not hang together with the floor is not part of it. */
static void only_joined(Strip *run, int n, int from, int to) {
    static U8 on[JOIN_WIDE * 2][JOIN_ROWS];
    static short todo[JOIN_WIDE * 2 * JOIN_ROWS][2];
    int x, y, i, k, left = 0, any;
    memset(on, 0, sizeof(on));
    for (x = from; x < to; x++) { on[x][JOIN_UP] = 1; todo[left][0] = (short)x; todo[left++][1] = JOIN_UP; }
    while (left) {
        static const signed char k_way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        x = todo[--left][0];
        y = todo[left][1];
        for (k = 0; k < 4; k++) {
            int nx = x + k_way[k][0], ny = y + k_way[k][1];
            if (nx < 0 || nx >= n || ny < 0 || ny >= JOIN_ROWS || on[nx][ny]) continue;
            for (any = i = 0; i < 16 && !any; i++) {
                int ax = k == 0 ? 15 : k == 1 ? 0 : i, ay = k == 2 ? 15 : k == 3 ? 0 : i, bx = k == 0 ? 0 : k == 1 ? 15 : i, by = k == 2 ? 0 : k == 3 ? 15 : i;
                any = run[x].px[y * 16 + ay][ax][3] && run[nx].px[ny * 16 + by][bx][3];
            }
            if (any) { on[nx][ny] = 1; todo[left][0] = (short)nx; todo[left++][1] = (short)ny; }
        }
    }
    for (x = 0; x < n; x++) for (y = 0; y < JOIN_ROWS; y++) if (!on[x][y]) {
        memset(run[x].px[y * 16], 0, 16 * 16 * 4);
        for (i = 0; i < LAYERS; i++) run[x].cell[i][y] = 0;
        run[x].kind[y] = 0;
    }
}
/* One or two solid tiles by themselves were a corner of something else: an unseen step in the air. */
static void no_crumbs(Strip *run, int n) {
    int x, y, i, k;
    for (x = 0; x < n; x++) for (y = 0; y < JOIN_ROWS; y++) {
        static const signed char k_way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        int at[3][2] = { { x, y } }, count = 1;
        if (!run[x].kind[y] || (run[x].inside && y == JOIN_UP)) continue;
        for (i = 0; i < count && count < 3; i++) for (k = 0; k < 4 && count < 3; k++) {
            int nx = at[i][0] + k_way[k][0], ny = at[i][1] + k_way[k][1];
            if (nx < 0 || nx >= n || ny < 0 || ny >= JOIN_ROWS || !run[nx].kind[ny] || (nx == x && ny == y)) continue;
            if (count == 2 && at[1][0] == nx && at[1][1] == ny) continue;
            if (run[nx].inside && ny == JOIN_UP) { count = 3; break; }
            at[count][0] = nx;
            at[count++][1] = ny;
        }
        if (count < 3) for (i = 0; i < count; i++) run[at[i][0]].kind[at[i][1]] = 0;
    }
}
/* The same thing, and not another one that touches it. */
static int goes_on(const U8 *a, const U8 *b) { return b[3] && abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]) <= 96; }
typedef U8 Column[H][16][4];
/* The same place on the disc, with whatever is at the same distance there. */
static Column *all_there(const Stage *s, int n, int left, int top) {
    Column *full = calloc((size_t)n, sizeof(*full));
    int i, r, k;
    for (i = 0; i < n; i++) for (r = 0; r < JOIN_ROWS; r++) for (k = 0; k < s->layerCount; k++) {
        const StageLayer *l = &s->layers[k];
        if (l->scrollX != WHOLE || l->scrollY != WHOLE || l->repeatX || l->stretchX || l->repeatY || l->kind == 3 || l->kind == 1 || l->skip) continue;
        put_tile(s, l, cell_of(s, k, left + i, top + r), full[i] + r * 16);
    }
    return full;
}
/* Does this side of it stand free in the stage? Where mostly something follows, the others are no ends: that was hidden, or left out. */
static int ends_there(const Joiner *j, const Stage *s, const Strip *t, int right) {
    int x, y, r, k, any = 0, alone = 0, all = 0;
    for (r = JOIN_UP; r <= JOIN_UP + 1; r++) for (k = 0; k < j->layers; k++) any |= t->cell[k][r];
    if (!any) return 0;
    for (y = 0; y < s->header.height - 1; y++) for (x = 0; x < s->header.width; x++) {
        int bx = x + (right ? 1 : -1), same = 1, beside = 0;
        for (r = 0; same && r < 2; r++) for (k = 0; same && k < j->layers; k++) {
            int own = t->cell[k][JOIN_UP + r];
            if (own && cell_of(s, j->layer[k], x, y + r) != own) same = 0;
        }
        for (r = 0; same && r < 2; r++) for (k = 0; k < s->layerCount; k++)     /* also what is before or behind it there */
            if (s->layers[k].scrollX == WHOLE && s->layers[k].scrollY == WHOLE && !s->layers[k].skip) beside |= cell_of(s, k, bx, y + r) & 0xFFF;
        if (!same || bx < 0 || bx >= s->header.width) continue;
        all++;
        alone += !beside;
    }
    return alone * 2 > all;
}
/* A side that is straight and no end, also where something of another colour was beside it, or the stage was over there. And what is cut off flat below it, such as a trunk that stood in something. */
static void find_flats(const Joiner *j, const Stage *s, Strip *run, int n) {
    int i, k, r, x, y;
    for (i = 0; i < n; i++) {
        Strip *t = &run[i];
        for (k = 0; k < 2; k++) {
            int flat = 0;
            t->flat[k] = 0;
            for (y = JOIN_UP * 16; y < JOIN_UP * 16 + 32; y++) flat += t->px[y][k ? 15 : 0][3] != 0;
            if (flat >= 8 && !ends_there(j, s, t, k)) t->flat[k] = (U8)flat;
        }
        t->stump = 0;
        for (r = JOIN_UP + 3; r <= JOIN_ROWS; r++) {
            int end = 0;
            for (x = 0; x < 16; x++) end += t->px[r * 16 - 1][x][3] && (r == JOIN_ROWS || !t->px[r * 16][x][3]);
            if (end >= 12) t->stump = (short)(t->stump + end);
        }
    }
}
/* Where the strips end and the disc goes on. */
static void find_slices(Strip *run, int n, Column *full) {
    enum { JOINT = 8 };                     /* two stones may be so far apart */
    int i, r, k, x, y;
    for (i = 0; i < n; i++) {
        Strip *t = &run[i];
        t->slice = 0;
        memset(t->near, 0, sizeof(t->near));
        for (r = 1; r < JOIN_ROWS; r++) for (x = 0; x < 16; x++) {
            int above = r * 16 - 1, below = r * 16, a = t->px[above][x][3] != 0, b = t->px[below][x][3] != 0, there = 0;
            if (a == b || (b && r == JOIN_UP) || !goes_on(t->px[a ? above : below][x], full[i][a ? below : above][x])) continue;
            for (k = 0; k < JOINT; k++) there |= t->px[a ? below + k : above - k][x][3];
            t->slice += !there;
        }
        /* The floor itself, straight through all of a tile: something stood before it, and its rest was not drawn. */
        for (r = JOIN_UP + 1; r <= JOIN_UP + 2; r++) {
            int hidden = 0, drawn = 0, beside = 0;
            for (x = 0; x < 16; x++) {
                int up = t->px[r * 16 - 1][x][3] && !t->px[r * 16][x][3];
                hidden += up && !goes_on(t->px[r * 16 - 1][x], full[i][r * 16][x]);
                drawn += up && full[i][r * 16][x][3];
            }
            /* The next one has the lower edge of the stone, which this one lacks. A pipe that ends with its tile is whole. */
            for (k = -1; k <= 1; k += 2) {
                int high = 0;
                if (i + k < 0 || i + k >= n) continue;
                for (y = 0; y < 16 && run[i + k].px[r * 16 + y][k < 0 ? 15 : 0][3]; y++) high++;
                beside |= high >= 4 && high <= 13;
            }
            if (hidden >= 15 && (drawn >= 15 || beside)) t->slice += hidden * 2;
        }
        for (y = 0; y < H; y++) {
            t->open[0][y] = t->px[y][0][3] && (!i || goes_on(t->px[y][0], full[i - 1][y][15]));
            t->open[1][y] = t->px[y][15][3] && (i == n - 1 || goes_on(t->px[y][15], full[i + 1][y][0]));
            for (x = 0; x < JOINT; x++) { t->near[0][y] |= t->px[y][x][3]; t->near[1][y] |= t->px[y][15 - x][3]; }
        }
    }
}
/* Lines that end between these two. NULL = there is nothing. */
static int open_lines(const Strip *a, const Strip *b) {
    int y, n = 0;
    for (y = 0; y < H; y++) n += (a && a->open[1][y] && !(b && b->near[0][y])) + (b && b->open[0][y] && !(a && a->near[1][y]));
    return n;
}
static int can_stand(const Strip *s) {
    int x, y, n = 0;
    for (x = 0; x < 16; x += 3) {
        for (y = 0; y < 18 && !s->px[JOIN_UP * 16 - 3 + y][x][3]; y++) { }
        if (y == 18) return 0;
        for (y = 2; y < 16; y += 2) n += s->px[JOIN_UP * 16 + y][x][3] != 0;
    }
    return n >= 12;
}

/* ---- joins ------------------------------------------------------------------- */

/* The columns at one edge of a strip. Many strips have the same, so each different one gets a number, and two
 * numbers are compared once: this is most of the work of a joiner. */
typedef struct Edges { int count, room; U8 (*px)[H][BAND][4]; } Edges;
static int edge_of(Edges *e, const Strip *s, int right) {
    U8 px[H][BAND][4];
    int x, y, i;
    memset(px, 0, sizeof(px));
    for (y = 0; y < H; y++) for (x = 0; x < BAND; x++) {
        const U8 *from = s->px[y][right ? 15 - x : x];
        if (from[3]) memcpy(px[y][x], from, 4);
    }
    for (i = 0; i < e->count; i++) if (!memcmp(e->px[i], px, sizeof(px))) return i;
    if (e->count == e->room) e->px = realloc(e->px, sizeof(px) * (size_t)(e->room = e->room * 2 + 64));
    memcpy(e->px[e->count], px, sizeof(px));
    return e->count++;
}
static int apart(const U8 *a, const U8 *b) {
    int r = a[0] - b[0], g = a[1] - b[1], l = a[2] - b[2], v;
    if (a[3] != b[3]) return FAR;
    v = (r < 0 ? -r : r) + (g < 0 ? -g : g) + (l < 0 ? -l : l);
    return v < FAR ? v : FAR;
}
/* One beside the other instead of what was there: of all that one sees, and of the worst 12 lines. */
static int edge_cost(const Edges *e, int a, int b) {
    int x, y, sum = 0, seen = 0, worst = 0, last[12] = { 0 }, some = 0;
    if (a == b) { for (y = 0; y < H; y++) for (x = 0; x < BAND; x++) if (e->px[a][y][x][3]) return 0; return 2 * FAR; }
    for (y = 0; y < H; y++) {
        int line = 0;
        for (x = 0; x < BAND; x++) {
            const U8 *n = e->px[a][y][x], *m = e->px[b][y][x];
            if (!(n[3] | m[3])) continue;
            line += (BAND - x) * apart(n, m);
            seen += BAND - x;
        }
        sum += line;
        some += line - last[y % 12];
        last[y % 12] = line;
        if (some > worst) worst = some;
    }
    return seen ? sum / seen + worst / (12 * 15) : 2 * FAR;
}
/* The costs of all pairs of edges, both ways round the same. */
static int *edge_costs(const Edges *e) {
    int a, b, *to = malloc(sizeof(int) * (size_t)(e->count * e->count + 1));
    for (a = 0; a < e->count; a++) for (b = a; b < e->count; b++) to[a * e->count + b] = to[b * e->count + a] = edge_cost(e, a, b);
    return to;
}
/* b beside a: what a stood beside against b, and a against what b stood beside. */
static int join_cost(S64 left, S64 right) {
    if (!left || !right) return 0;          /* they stood so somewhere */
    return (int)(2 * left * right / (left + right));
}
/* So many lines are cut through if nothing stands beside it. */
static int cut(const Strip *s, int right) {
    const Strip *n = right ? s + 1 : s - 1;
    int y, sum = 0;
    for (y = 0; y < H; y++) sum += s->px[y][right ? 15 : 0][3] && n->px[y][right ? 0 : 15][3];
    return sum;
}
static S64 weight(S64 v) { return v * v * 2 + v * 20; }

enum { SLICE = 800 };                       /* a tile of 16 is worth as much as two tiles of width */
static S64 open_end(const Strip *s, int right) { return weight(open_lines(right ? s : NULL, right ? NULL : s) * 4); }
/* ---- the same floor without what would be cut -------------------------------- */

static int whole_cost(const Strip *run, int n) {
    int i, sum = 0;
    for (i = 0; i < n; i++) sum += run[i].slice + run[i].bad / 60 + (i ? open_lines(&run[i - 1], &run[i]) : 0);
    return sum;
}
/* So many pixels of that tile end at one of its sides, where it went on. */
static int tile_sliced(const Strip *run, int n, const Column *full, int i, int r) {
    const Strip *t = &run[i];
    int x, y, sum = 0;
    for (x = 0; x < 16; x++) {
        const U8 *a = t->px[r * 16][x], *b = t->px[r * 16 + 15][x];
        if (a[3]) sum += !r || (!run[i].px[r * 16 - 1][x][3] && goes_on(a, full[i][r * 16 - 1][x]));
        if (b[3]) sum += r == JOIN_ROWS - 1 || (!run[i].px[r * 16 + 16][x][3] && goes_on(b, full[i][r * 16 + 16][x]));
    }
    for (y = r * 16; y < r * 16 + 16; y++) sum += (t->open[0][y] && (!i || !run[i - 1].near[1][y])) + (t->open[1][y] && (i == n - 1 || !run[i + 1].near[0][y]));
    return sum;
}
/* A thing that has lost a part goes as a whole, if the floor is no part of it. It ends where the next has another colour. */
static int without_sliced(Strip *run, int n, Column *full) {
    static const signed char k_way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    short (*todo)[2] = malloc((size_t)(n * JOIN_ROWS) * sizeof(*todo));
    U8 *on = malloc((size_t)(n * JOIN_ROWS));
    int round, i, r, k, q, gone = 0, any = 1, was = whole_cost(run, n);
    for (round = 0; round < 8 && any; round++) {
        any = 0;
        for (i = 0; i < n; i++) for (r = 0; r < JOIN_ROWS; r++) {
            int count = 1, floor = 0, at;
            if ((run[i].inside && r == JOIN_UP) || tile_sliced(run, n, full, i, r) < 5) continue;
            memset(on, 0, (size_t)(n * JOIN_ROWS));
            todo[0][0] = (short)i; todo[0][1] = (short)r;
            on[i * JOIN_ROWS + r] = 1;
            for (at = 0; at < count && !floor; at++) for (k = 0; k < 4; k++) {
                int x = todo[at][0], y = todo[at][1], nx = x + k_way[k][0], ny = y + k_way[k][1], same = 0;
                if (nx < 0 || ny < 0 || nx >= n || ny >= JOIN_ROWS || on[nx * JOIN_ROWS + ny]) continue;
                for (q = 0; q < 16; q++) {
                    int ax = k == 0 ? 15 : k == 1 ? 0 : q, ay = k == 2 ? 15 : k == 3 ? 0 : q, bx = k == 0 ? 0 : k == 1 ? 15 : q, by = k == 2 ? 0 : k == 3 ? 15 : q;
                    const U8 *a = run[x].px[y * 16 + ay][ax];
                    same += a[3] && goes_on(a, run[nx].px[ny * 16 + by][bx]);
                }
                if (same < 4) continue;
                on[nx * JOIN_ROWS + ny] = 1;
                floor |= run[nx].inside && ny == JOIN_UP;
                todo[count][0] = (short)nx; todo[count++][1] = (short)ny;
            }
            if (floor) continue;
            for (at = 0; at < count; at++) {
                Strip *t = &run[todo[at][0]];
                memset(t->px[todo[at][1] * 16], 0, 16 * 16 * 4);
                for (k = 0; k < LAYERS; k++) t->cell[k][todo[at][1]] = 0;
                t->kind[todo[at][1]] = 0;
            }
            gone += count;
            any = 1;
            find_slices(run, n, full);
        }
    }
    free(todo); free(on);
    if (!gone) return 0;
    no_crumbs(run, n);
    for (i = 0; i < n; i++) {
        run[i].bad = 0;
        for (k = 0; k < 16; k++) run[i].bad += (run[i].px[0][k][3] != 0) * 400 + (run[i].px[H - 1][k][3] != 0) * 60;
        if (run[i].inside && !can_stand(&run[i])) return 0;
    }
    return whole_cost(run, n) * 10 < was * 8;
}

/* The cheapest end: so many strips beyond the floor. */
static int end_of(const Strip *s, int right, int neat, int ends, S64 *cost) {
    int way = right ? 1 : -1, k, best = 0;
    S64 sum = 0;
    *cost = neat ? open_end(s, right) + (ends ? weight(s->flat[right] * 5) : 0) : weight(cut(s, right) * 4);
    for (k = 1; k <= JOIN_BESIDE; k++) {
        const Strip *n = s + way * k;
        S64 c;
        if (n->inside || (right ? n[-1].last : n[1].first)) break;
        sum += (S64)n->slice * SLICE + (neat ? weight(open_lines(right ? n - 1 : n, right ? n : n + 1) * 4) : 0);
        c = (neat ? open_end(n, right) + (ends ? weight(n->flat[right] * 5) : 0) + sum : weight(cut(n, right) * 4)) + k * 40 + n->bad;
        if (c < *cost) { *cost = c; best = k; }
    }
    return best;
}

/* ---- the inside of a wall ------------------------------------------------------ */

typedef struct Square { U16 cell[LAYERS]; U8 whole, px[16][16][4]; } Square;     /* the layers over each other at one place */
static int square_of(const Stage *s, const int *layer, int layers, int x, int y, Square *all, int *count, int *first, int *next) {
    enum { SQUARES = 6000 };
    U16 cell[LAYERS] = { 0 };
    int k, i, at = 0, px, py;
    Square *q;
    for (k = 0; k < layers; k++) { cell[k] = (U16)cell_of(s, layer[k], x, y); at = (at * 31 + cell[k]) & 1023; }
    for (i = first[at]; i >= 0; i = next[i]) if (!memcmp(all[i].cell, cell, sizeof(cell))) return i;
    if (*count == SQUARES) return -1;
    q = &all[i = (*count)++];
    memset(q, 0, sizeof(*q));
    memcpy(q->cell, cell, sizeof(cell));
    for (k = 0; k < layers; k++) if ((cell[k] & 0xFFF) <= s->header.bigTiles + s->header.smallTiles) put_tile(s, &s->layers[layer[k]], cell[k], q->px);
    q->whole = 1;
    for (py = 0; py < 16; py++) for (px = 0; px < 16; px++) q->whole &= q->px[py][px][3] != 0;
    for (k = 0; k < layers; k++) if ((cell[k] & 0xFFF) > s->header.bigTiles + s->header.smallTiles) q->whole = 0;      /* one that moves */
    next[i] = first[at];
    first[at] = i;
    return i;
}
static void find_wall(Joiner *j, const Stage *s) {
    static const signed char size[][2] = { { 8, 8 }, { 8, 6 }, { 6, 8 }, { 6, 6 }, { 8, 4 }, { 6, 4 }, { 4, 6 }, { 5, 5 }, { 4, 4 }, { 4, 3 }, { 3, 4 }, { 3, 3 }, { 4, 2 }, { 2, 4 }, { 3, 2 }, { 2, 3 }, { 2, 2 }, { 2, 1 }, { 1, 2 }, { 1, 1 } };
    enum { SQUARES = 6000, SEAM = 45 };
    int w = s->header.width, h = s->header.height, count = 0, x, y, k, i, n, cx, cy, first[1024];
    Square *all = malloc(SQUARES * sizeof(*all));
    int *next = malloc(SQUARES * sizeof(int));
    short *at = malloc((size_t)(w * h) * 2 + 2);
    int *in = calloc((size_t)(w + 1) * (size_t)(h + 1), sizeof(int));
    int best = 1 << 30, thick = 0;
    memset(first, -1, sizeof(first));
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) at[y * w + x] = (short)square_of(s, j->layer, j->layers, x, y, all, &count, first, next);
#define WHOLE_AT(x, y) ((x) >= 0 && (y) >= 0 && (x) < w && (y) < h && at[(y) * w + (x)] >= 0 && all[at[(y) * w + (x)]].whole)
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int kind = stage_kind_at(s, x, y), inside = WHOLE_AT(x, y) && WHOLE_AT(x - 1, y) && WHOLE_AT(x + 1, y) && WHOLE_AT(x, y - 1) && WHOLE_AT(x, y + 1) && (!kind || kind == 0x65);
        thick += inside && kind == 0x65 && stage_kind_at(s, x, y - 1) == 0x65;
        in[(y + 1) * (w + 1) + x + 1] = !inside + in[y * (w + 1) + x + 1] + in[(y + 1) * (w + 1) + x] - in[y * (w + 1) + x];
    }
    for (n = 0; n < (int)(sizeof(size) / sizeof(size[0])); n++) {
        int pw = size[n][0], ph = size[n][1];
        for (y = 0; y + ph <= h; y++) for (x = 0; x + pw <= w; x++) {
            int cost = 0, other = 0, low = 1 << 30, high = 0;
            if (in[(y + ph) * (w + 1) + x + pw] - in[y * (w + 1) + x + pw] - in[(y + ph) * (w + 1) + x] + in[y * (w + 1) + x]) continue;
            for (cy = 0; cy < ph; cy++) {
                const Square *l = &all[at[(y + cy) * w + x]], *r = &all[at[(y + cy) * w + x + pw - 1]];
                for (i = 0; i < 16; i++) cost += apart(r->px[i][15], l->px[i][0]);
            }
            for (cx = 0; cx < pw; cx++) {
                const Square *t = &all[at[y * w + x + cx]], *b = &all[at[(y + ph - 1) * w + x + cx]];
                for (i = 0; i < 16; i++) cost += apart(b->px[15][i], t->px[0][i]);
            }
            cost /= pw + ph;                                /* 16 times what one sees */
            for (cy = 0; cy < ph; cy++) for (cx = 0; cx < pw; cx++) {
                int a = at[(y + cy) * w + x + cx], sum = 0;
                for (i = 0; i < cy * pw + cx && at[(y + i / pw) * w + x + i % pw] != a; i++) { }
                other += i == cy * pw + cx;
                for (i = 0; i < 16; i++) sum += all[a].px[i][i][0] + all[a].px[i][i][1] + all[a].px[i][i][2];
                if (sum < low) low = sum;
                if (sum > high) high = sum;
            }
            if (cost > 16 * SEAM) continue;                 /* one would see where it begins again */
            cost += 16 * 80 / other + (high - low) / 8;     /* rather many different ones, and none that stands out */
            if (cost >= best) continue;
            best = cost;
            j->wall.w = pw;
            j->wall.h = ph;
            for (k = 0; k < j->layers; k++) for (i = 0; i < pw * ph; i++) j->wall.cell[k][i] = all[at[(y + i / pw) * w + x + i % pw]].cell[k];
        }
    }
#undef WHOLE_AT
    if (!thick || j->wall.w * j->wall.h < 2) j->wall.w = j->wall.h = 0;     /* this level has no walls */
    j->wall.layers = j->layers;
    for (k = 0; k < j->layers; k++) j->wall.layer[k] = j->layer[k];
    free(all); free(next); free(at); free(in);
}

/* Is that layer the other half of what the used ones draw above the floor? It fills just what they leave open, as in the clouds. */
static int other_half(const Joiner *j, const Stage *s, const int *use, int layer, int from, int n, int y) {
    int i, r, k, q, wide = 0, both = 0, own = 0;
    for (i = 0; i < n; i++) {
        int any = 0;
        for (r = y - JOIN_UP; r <= y; r++) {
            U8 a[16][16][4], b[16][16][4];
            int cell = cell_of(s, j->layer[layer], from + i, r);
            if (!(cell & 0xFFF)) continue;
            memset(a, 0, sizeof(a));
            memset(b, 0, sizeof(b));
            put_tile(s, &s->layers[j->layer[layer]], cell, a);
            for (k = 0; k < j->layers; k++) if (use[k] == 1) put_tile(s, &s->layers[j->layer[k]], cell_of(s, j->layer[k], from + i, r), b);
            for (q = 0; q < 256; q++) if (b[q / 16][q % 16][3]) { own++; both += a[q / 16][q % 16][3] != 0; }
            any = 1;
        }
        wide += any;
    }
    return wide * 3 >= n && own && both * 50 <= own;
}

Joiner *joiner_new(const Stage *s) {
    Joiner *j = calloc(1, sizeof(*j));
    int x, y, i, k, r, order[LAYERS], extras = 0;
    Strip *extra = calloc(MOST, sizeof(Strip));      /* the cleaned ones */
    for (i = 0; i < s->layerCount; i++) if (walls(s, i) && j->layers < LAYERS) {
        for (k = j->layers++; k > 0 && s->layers[order[k - 1]].z > s->layers[i].z; k--) order[k] = order[k - 1];
        order[k] = i;
    }
    memcpy(j->layer, order, sizeof(order));
    j->strips = calloc(MOST * 2, sizeof(Strip));
    for (y = 2; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        int from = x, n, use[LAYERS], good = 0;
        Strip *run;
        if (!floor_at(s, x, y)) continue;
        while (x + 1 < s->header.width && x + 1 - from < JOIN_WIDE / 2 && floor_at(s, x + 1, y) &&
               abs(height(floor_at(s, x, y), 15) - height(floor_at(s, x + 1, y), 0)) <= 3) x++;
        n = x + 1 - from;
        if (n < 3) continue;
        if (j->count + n + 2 * JOIN_BESIDE + 2 > MOST) break;
        run = j->strips + j->count;
        for (k = 0; k < j->layers; k++) {   /* what only stands behind or before it is no part of it */
            int there = 0;
            for (i = 0; i < n; i++) there += (cell_of(s, j->layer[k], from + i, y) & 0xFFF) != 0;
            use[k] = there * 3 >= n;
        }
        for (k = 0; k < j->layers; k++) if (!use[k] && other_half(j, s, use, k, from, n, y)) use[k] = 2;
        n += 2 * JOIN_BESIDE + 2;
        memset(run, 0, sizeof(*run) * (size_t)n);
        for (i = 0; i < n; i++) for (r = 0; r < JOIN_ROWS; r++) {
            int cx = from - JOIN_BESIDE - 1 + i, cy = y - JOIN_UP + r, kind = stage_kind_at(s, cx, cy);
            run[i].kind[r] = (U8)(kind == 0x5B ? 0 : kind);
            for (k = 0; k < j->layers; k++) if (use[k]) {
                int cell = cell_of(s, j->layer[k], cx, cy);
                if (!(cell & 0xFFF)) continue;
                run[i].cell[k][r] = (U16)cell;
                put_tile(s, &s->layers[j->layer[k]], cell, run[i].px + r * 16);
            }
        }
        only_joined(run, n, JOIN_BESIDE + 1, n - JOIN_BESIDE - 1);
        for (i = 0; i < n; i++) {
            int c = i - JOIN_BESIDE - 1, kind = c >= 0 && c < n - 2 * JOIN_BESIDE - 2 ? floor_at(s, from + c, y) : 0;
            for (k = 0; k < 16; k++) run[i].bad += (run[i].px[0][k][3] != 0) * 400 + (run[i].px[H - 1][k][3] != 0) * 60;
            run[i].inside = kind && can_stand(&run[i]);
            if (!run[i].inside) for (r = 0; r < JOIN_UP; r++) run[i].kind[r] = 0;      /* a step up to what stood beside it, which does not now */
            if (run[i].inside) { run[i].left = (U8)height(kind, 0); run[i].right = (U8)height(kind, 15); }
            good += run[i].inside;
        }
        no_crumbs(run, n);
        for (i = 0; i < j->count; i += 1) if (j->strips[i].first && !memcmp(j->strips[i].cell, run->cell, sizeof(run->cell)) && i + n <= j->count) {
            for (k = 0; k < n && !memcmp(j->strips[i + k].cell, run[k].cell, sizeof(run->cell)); k++) { }
            if (k == n) break;              /* the same piece again */
        }
        if (i < j->count || good < 2) continue;
        run[0].first = run[n - 1].last = 1;
        j->count += n;
        {
            Column *full = all_there(s, n, from - JOIN_BESIDE - 1, y - JOIN_UP);
            find_slices(run, n, full);
            find_flats(j, s, run, n);
            if (extras + n <= MOST) {
                memcpy(extra + extras, run, sizeof(*run) * (size_t)n);
                if (without_sliced(extra + extras, n, full)) extras += n;
            }
            free(full);
        }
    }
    for (i = 0; i < j->count && j->insideCount < INSIDE; i++) if (j->strips[i].inside) {
        j->strips[i].number = j->insideCount;
        j->inside[j->insideCount++] = i;
    }
    for (; i < j->count; i++) j->strips[i].inside = 0;
    j->plainCount = j->insideCount;
    memcpy(j->strips + j->count, extra, sizeof(*extra) * (size_t)extras);
    free(extra);
    for (j->count += extras; i < j->count; i++) {
        if (j->insideCount == INSIDE * 2) j->strips[i].inside = 0;
        if (!j->strips[i].inside) continue;
        j->strips[i].number = j->insideCount;
        j->inside[j->insideCount++] = i;
    }
    if (!j->insideCount) { joiner_free(j); return NULL; }
    j->cost = malloc(sizeof(short) * (size_t)(j->insideCount * j->insideCount));
    {
        Edges left = { 0 }, right = { 0 };
        int (*at)[4] = malloc(sizeof(*at) * (size_t)j->insideCount), *lefts, *rights;
        for (i = 0; i < j->insideCount; i++) {
            const Strip *own = &j->strips[j->inside[i]];
            at[i][0] = edge_of(&left, own, 0); at[i][1] = edge_of(&left, own + 1, 0);
            at[i][2] = edge_of(&right, own, 1); at[i][3] = edge_of(&right, own - 1, 1);
        }
        lefts = edge_costs(&left);
        rights = edge_costs(&right);
        for (i = 0; i < j->insideCount; i++) for (k = 0; k < j->insideCount; k++) {
            int c = j->inside[k] == j->inside[i] + 1 ? 0 : abs(j->strips[j->inside[i]].right - j->strips[j->inside[k]].left) > 2 ? NEVER
                  : join_cost(lefts[at[i][1] * left.count + at[k][0]], rights[at[i][2] * right.count + at[k][3]]);
            j->cost[i * j->insideCount + k] = (short)(c > JOIN_SEEN ? NEVER : c);
        }
        free(left.px); free(right.px); free(lefts); free(rights); free(at);
    }
    for (i = r = 0; i < j->insideCount * j->insideCount; i++) r += j->cost[i] != NEVER;
    j->next = malloc(sizeof(*j->next) * (size_t)(r + 1));
    for (i = r = 0; i < j->insideCount; i++) for (j->nextOf[i] = r, k = 0; k < j->insideCount; k++) {
        int c = j->cost[i * j->insideCount + k];
        if (c == NEVER) continue;
        j->next[r].to = k;
        j->next[r].neat = (int)weight(open_lines(&j->strips[j->inside[i]], &j->strips[j->inside[k]]) * 4);
        j->next[r++].more = (j->inside[k] == j->inside[i] + 1 ? 0 : (int)weight(c) + 200) + (i == k ? 500 : 0);
    }
    j->nextOf[i] = r;
    find_wall(j, s);
    return j;
}
void joiner_free(Joiner *j) {
    if (!j) return;
    free(j->strips);
    free(j->cost);
    free(j->next);
    free(j);
}

/* ---- the best row of them ---------------------------------------------------- */

static U32 s_seed;
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return (int)((s_seed >> 16 & 0x7FFF) * (U32)n >> 15); }

static int own_slice(const Strip *s, int ends) { return s->slice + (ends ? s->stump / 4 + s->bad / 250 : 0); }
int joiner_make(Joiner *j, int width, int look, Platform *out) {
    int neat = look > 0 && look & JOIN_NEAT, ends = neat && look & JOIN_ENDS, n = neat ? j->insideCount : j->plainCount, reach, x, i, k, w, bestW = 0, bestI = -1, *back, *lend, *rend;
    S64 *now, *next, *lcost, *rcost, *all, bestCost = 0;
    const S64 NONE = (S64)1 << 50;
    if (width < 2) width = 2;
    if (width > JOIN_WIDE - 30) width = JOIN_WIDE - 30;
    reach = width + 24;                     /* it may have to be longer */
    back = malloc(sizeof(int) * (size_t)(n * reach));
    all = malloc(sizeof(S64) * (size_t)(n * reach));
    lend = malloc(sizeof(int) * (size_t)n * 2);
    rend = lend + n;
    lcost = malloc(sizeof(S64) * (size_t)n * 2);
    rcost = lcost + n;
    s_seed = (U32)look * 7919u + 1;
    for (i = 0; i < n; i++) {
        lend[i] = end_of(&j->strips[j->inside[i]], 0, neat, ends, &lcost[i]);
        rend[i] = end_of(&j->strips[j->inside[i]], 1, neat, ends, &rcost[i]);
        all[i] = lcost[i] + (neat ? (S64)own_slice(&j->strips[j->inside[i]], ends) * SLICE : 0) + j->strips[j->inside[i]].bad + roll(1500);
    }
    for (x = 1; x < reach; x++) {
        now = all + (x - 1) * n;
        next = all + x * n;
        for (k = 0; k < n; k++) next[k] = NONE;
        for (i = 0; i < n; i++) for (k = j->nextOf[i]; k < j->nextOf[i + 1]; k++) {
            const struct Next *to = &j->next[k];
            S64 sum = now[i] + to->more + (neat ? to->neat : 0);
            if (to->to >= n) break;         /* they are in order */
            if (sum < next[to->to]) { next[to->to] = sum; back[x * n + to->to] = i; }
        }
        for (k = 0; k < n; k++) if (next[k] < NONE) next[k] += (neat ? (S64)own_slice(&j->strips[j->inside[k]], ends) * SLICE : 0) + j->strips[j->inside[k]].bad + roll(neat ? 3500 : 1500);
    }
    for (w = 1; w <= reach; w++) for (i = 0; i < n; i++) {
        S64 sum = all[(w - 1) * n + i];
        if (sum >= NONE) continue;
        sum += rcost[i] + (S64)abs(w - width) * 6000;
        if (bestI < 0 || sum < bestCost) { bestCost = sum; bestI = i; bestW = w; }
    }
    memset(out, 0, sizeof(*out));
    out->width = bestW;
    out->before = 0;
    for (x = bestW - 1, i = bestI; ; i = back[x * n + i], x--) {
        out->strip[JOIN_BESIDE + x] = j->inside[i];
        if (!x) break;
    }
    out->before = lend[i];
    out->count = lend[i] + bestW + rend[bestI];
    for (k = 0; k < lend[i]; k++) out->strip[k] = j->inside[i] - lend[i] + k;
    memmove(out->strip + lend[i], out->strip + JOIN_BESIDE, sizeof(int) * (size_t)bestW);
    for (k = 0; k < rend[bestI]; k++) out->strip[lend[i] + bestW + k] = j->inside[bestI] + 1 + k;
    out->cut = cut(&j->strips[out->strip[0]], 0) > 2 || cut(&j->strips[out->strip[out->count - 1]], 1) > 2;
    if (neat) {
        out->sliced = open_lines(NULL, &j->strips[out->strip[0]]) + open_lines(&j->strips[out->strip[out->count - 1]], NULL);
        if (ends) out->sliced += j->strips[out->strip[0]].flat[0] + j->strips[out->strip[out->count - 1]].flat[1];
        out->cut = out->sliced > 4;
        for (k = 0; k < out->count; k++) out->sliced += own_slice(&j->strips[out->strip[k]], ends) + (k ? open_lines(&j->strips[out->strip[k - 1]], &j->strips[out->strip[k]]) : 0);
    }
    out->ends = ends != 0;
    for (k = 0; k < out->count; k++) out->stump += ends ? j->strips[out->strip[k]].stump : 0;
    for (k = 0; k < out->count; k++) out->torn += j->strips[out->strip[k]].bad > 0;
    for (k = lend[i] + 1; k < lend[i] + bestW; k++) {
        int a = out->strip[k - 1], b = out->strip[k], c = j->cost[j->strips[a].number * j->insideCount + j->strips[b].number];
        if (b != a + 1) out->joins++;
        if (b != a + 1 && c > out->worst) out->worst = c;
    }
    free(back); free(all); free(lend); free(lcost);
    return bestW;
}

int joiner_fit(const Joiner *j, int width, const U8 (*high)[2], const U8 *deep, int after, int ends, int look, Platform *out) {
    int n = j->plainCount, all_n = j->insideCount, x, i, k, m, b, best = -1, *back;
    const S64 NONE = (S64)1 << 50;
    S64 *all, bestCost = NONE, c;
    static U8 cutAt[INSIDE][JOIN_ROWS + 1];     /* how much of it would be cut off square there, 0 to 16 */
    if (width < 1 || width > JOIN_WIDE) return 0;
    back = malloc(sizeof(int) * (size_t)(n * width));
    all = malloc(sizeof(S64) * (size_t)(n * width));
    s_seed = (U32)look * 7919u + 1;
    memset(out, 0, sizeof(*out));
    memset(cutAt, 0, sizeof(cutAt));
    for (k = 0; k < n; k++) for (i = 1; i < JOIN_ROWS; i++) {
        const Strip *s = &j->strips[j->inside[k]];
        for (x = 0; x < 16; x++) cutAt[k][i] = (U8)(cutAt[k][i] + (s->px[i * 16 - 1][x][3] && s->px[i * 16][x][3]));
    }
    for (x = 0; x < width; x++) for (k = 0; k < n; k++) {
        const Strip *s = &j->strips[j->inside[k]];
        int l = s->left - high[x][0], r = s->right - high[x][1];
        S64 own = s->bad + roll(2500) + 500 * (S64)(l * l + r * r) + 120 * cutAt[k][JOIN_UP + 1 + deep[x]], sum = NONE;
        if (x == 0) {
            sum = 0;
            if (after >= 0) { i = j->cost[j->strips[after].number * all_n + k]; sum = j->inside[k] == after + 1 ? 0 : i == NEVER ? 200000 : weight(i) + 200; }
            else if (ends & 1) end_of(s, 0, 0, 0, &sum);
        } else for (i = 0; i < n; i++) {
            int join = j->cost[i * all_n + k];
            /* Rather a join that is seen than ground without a floor. */
            c = all[(x - 1) * n + i] + (j->inside[k] == j->inside[i] + 1 ? 0 : join == NEVER ? 60000 : weight(join) + 200);
            if (c >= sum) continue;
            /* Not the same few again: how long ago was it on the way to there? */
            for (m = x - 1, b = i; m > x - 14; b = back[m * n + b], m--) {
                if (b == k) { c += 260 * (15 - (x - m)); break; }
                if (!m) break;
            }
            if (c < sum) { sum = c; back[x * n + k] = i; }
        }
        all[x * n + k] = sum + own;
    }
    for (k = 0; k < n; k++) {
        c = 0;
        if (ends & 2) end_of(&j->strips[j->inside[k]], 1, 0, 0, &c);
        c += all[(width - 1) * n + k];
        if (c < bestCost) { bestCost = c; best = k; }
    }
    out->width = width;
    for (x = width - 1, i = best; ; i = back[x * n + i], x--) { out->strip[JOIN_BESIDE + x] = j->inside[i]; if (!x) break; }
    k = ends & 1 ? end_of(&j->strips[j->inside[i]], 0, 0, 0, &c) : 0;
    memmove(out->strip + k, out->strip + JOIN_BESIDE, sizeof(int) * (size_t)width);
    out->before = k;
    for (x = 0; x < k; x++) out->strip[x] = j->inside[i] - k + x;
    k = ends & 2 ? end_of(&j->strips[j->inside[best]], 1, 0, 0, &c) : 0;
    for (x = 0; x < k; x++) out->strip[out->before + width + x] = j->inside[best] + 1 + x;
    out->count = out->before + width + k;
    free(back); free(all);
    return 1;
}
const JoinWall *joiner_wall(const Joiner *j) { return &j->wall; }

/* A map leaves out some layers of its base. */
static int layer_in(const Stage *s, int layer) {
    int i;
    if (!s->map.on) return layer;
    for (i = 0; i < s->layerCount; i++) if (s->map.layerOf[i] == layer) return i;
    return -1;
}
static U16 *cell_in(Stage *s, int layer, int x, int y) {
    int n = layer_in(s, layer);
    const StageLayer *l = n < 0 ? NULL : &s->layers[n];
    if (!l || x < l->l || y < l->t || x >= l->l + l->r || y >= l->t + l->b) return NULL;
    return &s->cells[n][(y - l->t) * l->r + x - l->l];
}
static int in_stage(const Stage *s, int x, int y) { return x >= 0 && y >= 0 && x < s->header.width && y < s->header.height; }

void joiner_depth(const Joiner *j, const Platform *p, int *solid, int *seen) {
    int i, k, r;
    *solid = *seen = 1;
    for (i = 0; i < p->count; i++) for (r = JOIN_UP; r < JOIN_ROWS; r++) {
        const Strip *s = &j->strips[p->strip[i]];
        if (s->kind[r] && r - JOIN_UP + 1 > *solid) *solid = r - JOIN_UP + 1;
        for (k = 0; k < j->layers; k++) if (s->cell[k][r] && r - JOIN_UP + 1 > *seen) *seen = r - JOIN_UP + 1;
    }
}
int joiner_clash(const Joiner *j, const Platform *p, const Stage *to, int x, int y) {
    int i, k, r, n = 0;
    for (i = 0; i < p->count; i++) for (r = 0; r < JOIN_ROWS; r++) {
        const Strip *s = &j->strips[p->strip[i]];
        int cx = x - p->before + i, cy = y - JOIN_UP + r, mine = s->kind[r] != 0, there;
        if (!in_stage(to, cx, cy)) continue;
        for (k = 0; k < j->layers; k++) mine |= s->cell[k][r] != 0;
        if (!mine) continue;
        there = stage_kind_at(to, cx, cy) != 0;
        for (k = 0; k < j->layers && !there; k++) {
            const U16 *cell = cell_in((Stage *)to, j->layer[k], cx, cy);
            there = cell && *cell;
        }
        n += there;
    }
    return n;
}

/* What is solid there. A wall that nobody sees was a part of something that is not copied with it. */
static int kind_in(const Platform *p, const Strip *s, int r) {
    int i, n = 0;
    if (!p->ends || s->kind[r] != 0x65 || (s->inside && r == JOIN_UP)) return s->kind[r];
    for (i = 0; i < 256; i++) n += s->px[r * 16 + i / 16][i % 16][3] != 0;
    return n >= 32 ? 0x65 : 0;
}
void joiner_take(const Joiner *j, const Platform *p, Stage *from, int x, int y, U8 *gone) {
    int i, k, r;
    for (i = 0; i < p->count; i++) for (r = 0; r < JOIN_ROWS; r++) {
        const Strip *s = &j->strips[p->strip[i]];
        int cx = x - p->before + i, cy = y - JOIN_UP + r;
        if (!in_stage(from, cx, cy)) continue;
        for (k = 0; k < j->layers; k++) {
            U16 *cell = s->cell[k][r] ? cell_in(from, j->layer[k], cx, cy) : NULL;
            if (cell && *cell == s->cell[k][r]) { *cell = 0; gone[cy * from->header.width + cx] = 1; }
        }
        if (kind_in(p, s, r) && stage_kind_at(from, cx, cy) == kind_in(p, s, r)) { stage_set_kind(from, cx, cy, 0); gone[cy * from->header.width + cx] = 1; }
    }
}
static void put(const Joiner *j, const Platform *p, Stage *to, int x, int y, const U8 *only) {
    int i, k, r;
    for (i = 0; i < p->count; i++) {
        const Strip *s = &j->strips[p->strip[i]];
        int cx = x - p->before + i;
        for (r = 0; r < JOIN_ROWS; r++) {
            int cy = y - JOIN_UP + r, deep = r > JOIN_UP + 1;
            int kind;
            if (!in_stage(to, cx, cy)) continue;
            kind = stage_kind_at(to, cx, cy);
            /* What hangs down goes behind what is there already. */
            if (deep && kind && !(only && kind == kind_in(p, s, r))) break;
            if (only && !only[cy * to->header.width + cx]) continue;
            for (k = 0; k < j->layers; k++) {
                U16 *cell = s->cell[k][r] ? cell_in(to, j->layer[k], cx, cy) : NULL;
                if (cell && (!deep || !*cell)) *cell = s->cell[k][r];
            }
            if (kind_in(p, s, r)) stage_set_kind(to, cx, cy, kind_in(p, s, r));
        }
    }
}
void joiner_put(const Joiner *j, const Platform *p, Stage *to, int x, int y) { put(j, p, to, x, y, NULL); }
void joiner_put_back(const Joiner *j, const Platform *p, Stage *to, int x, int y, const U8 *gone) { put(j, p, to, x, y, gone); }

void joiner_each(const Joiner *j, const Platform *p, void (*got)(void *, int, int, int, int), void *with) {
    int i, k, r;
    for (k = 0; k < j->layers; k++) for (i = 0; i < p->count; i++) for (r = 0; r < JOIN_ROWS; r++) {
        int cell = j->strips[p->strip[i]].cell[k][r];
        if (cell) got(with, j->layer[k], i - p->before, r - JOIN_UP, cell);
    }
}

void joiner_test(const char *folder) {
    static const struct { int width, row, column; } k_try[7] = { { 5, 0, 10 }, { 9, 0, 34 }, { 14, 0, 62 }, { 24, 1, 10 }, { 8, 1, 56 }, { 40, 2, 10 }, { 3, 2, 72 } };
    enum { W = 96 * 16 };
    StageLevel levels[32];
    U8 *px = malloc((size_t)(W * H * 3 * 3));
    char name[1200];
    int i, k, n, count = stage_levels(levels, 32), x, y, line;
    for (i = 0; i < count; i++) for (k = 1; k <= levels[i].stages; k++) {
        Stage *s = stage_open(i, k);
        Joiner *j = s ? joiner_new(s) : NULL;
        FILE *f;
        for (x = 0; x < W * H * 3; x++) { px[x * 3] = 70; px[x * 3 + 1] = 90; px[x * 3 + 2] = 120; }
        if (!j) port_log("joiner: %s %d has no floor", levels[i].id, k);
        for (n = 0; j && n < 7; n++) {
            Platform p;
            joiner_make(j, k_try[n].width, n, &p);
            port_log("joiner: %s %d width %d: %d, %d joins, worst %d%s", levels[i].id, k, k_try[n].width, p.width, p.joins, p.worst, p.cut ? ", cut" : "");
            for (x = 0; x < p.count * 16; x++) for (y = 0; y < H; y++) {
                const U8 *c = j->strips[p.strip[x / 16]].px[y][x & 15];
                int at = (k_try[n].column - p.before) * 16 + x;
                line = k_try[n].row * H + y;
                if (c[3] && at >= 0 && at < W) memcpy(px + (line * W + at) * 3, c, 3);
            }
        }
        snprintf(name, sizeof(name), "%s/%s-%d.ppm", folder, levels[i].id, k);
        f = j ? fopen(name, "wb") : NULL;
        if (f) { fprintf(f, "P6\n%d %d\n255\n", W, H * 3); fwrite(px, 3, (size_t)(W * H * 3), f); fclose(f); }
        joiner_free(j);
        stage_close(s);
    }
    free(px);
}
