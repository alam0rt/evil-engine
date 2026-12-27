/* =============================================================================
 * pieces.c  --  set pieces: towers, windows, statues, all that a level has standing about
 * =============================================================================
 * Cut out of the ground layers of the stage that a map has its tiles from: tiles of one layer
 * that touch each other are a piece, with the small ones of other layers that sit on it (the
 * flame of a torch, the windows of a tower). What a piece is for is seen from where the disc has it:
 *   stands   it has its foot on a floor that is drawn by another layer
 *   inside   other tiles are all around and behind it: a window in a wall
 *   building the rest: it has its own floor, or hangs
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "joiner.h"
#include "maps.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;
enum { TILE = 0xFFF, MOST = 160, WIDE = 100, HIGH = 64, WALL = 0x65 };

static Piece s_pieces[MOST];
static int s_count;
static U8 s_through[TILE + 1];               /* tiles seen through a hole in a wall, and those with the hole */
int piece_window(int cell) { return s_through[cell & TILE]; }

static int cell_of(const Stage *s, int k, int x, int y) {
    const StageLayer *l = &s->layers[k];
    int c;
    x -= l->l; y -= l->t;
    if (x < 0 || y < 0 || x >= l->r || y >= l->b) return 0;
    c = s->cells[k][y * l->r + x];
    return (c & TILE) <= s->header.bigTiles + s->header.smallTiles && (c & TILE) ? c : 0;
}
static int solid(const Stage *s, int x, int y) {
    int k = stage_kind_at(s, x, y);
    return k == WALL || (k && k < 0x3C);
}
static int is_floor(const Stage *s, int x, int y) { return solid(s, x, y) && !solid(s, x, y - 1); }

typedef struct Part { int layer, l, t, r, b, count, *at; } Part;        /* at: y * width + x of each tile */

static int parts_of(const Stage *s, const int *layers, int layerCount, Part *out, int most) {
    int w = s->header.width, h = s->header.height, n = 0, i, k, x, y;
    U8 *seen = malloc((size_t)(w * h) + 1);
    int *todo = malloc(sizeof(int) * (size_t)(w * h + 1));
    for (k = 0; k < layerCount; k++) {
        memset(seen, 0, (size_t)(w * h));
        for (i = 0; i < w * h && n < most; i++) {
            int have = 0, done = 0;
            Part *p = &out[n];
            if (seen[i] || !cell_of(s, layers[k], i % w, i / w)) continue;
            *p = (Part){ layers[k], w, h, 0, 0, 0, NULL };
            todo[have++] = i;
            seen[i] = 1;
            while (done < have) {
                int at = todo[done++], ax = at % w, ay = at / w;
                if (ax < p->l) p->l = ax;
                if (ay < p->t) p->t = ay;
                if (ax >= p->r) p->r = ax + 1;
                if (ay >= p->b) p->b = ay + 1;
                for (y = ay - 1; y <= ay + 1; y++) for (x = ax - 1; x <= ax + 1; x++) {
                    if (x < 0 || y < 0 || x >= w || y >= h || seen[y * w + x] || !cell_of(s, layers[k], x, y)) continue;
                    seen[y * w + x] = 1;
                    todo[have++] = y * w + x;
                }
            }
            p->count = have;
            p->at = malloc(sizeof(int) * (size_t)have);
            memcpy(p->at, todo, sizeof(int) * (size_t)have);
            n++;
        }
    }
    free(seen);
    free(todo);
    return n;
}

static int layer_place(Piece *p, int layer) {
    int i;
    for (i = 0; i < p->layers; i++) if (p->layer[i] == layer) return i;
    if (p->layers == PIECE_LAYERS) return -1;
    p->layer[p->layers] = layer;
    p->cells[p->layers] = calloc((size_t)(p->w * p->h) + 1, 2);
    return p->layers++;
}
static void take(const Stage *s, Piece *p, int layer, int x, int y) {
    int k, cell = cell_of(s, layer, x, y);
    x -= p->x; y -= p->y;
    if (!cell || x < 0 || y < 0 || x >= p->w || y >= p->h || (k = layer_place(p, layer)) < 0) return;
    p->cells[k][y * p->w + x] = (U16)cell;
}
static void piece_free(Piece *p) {
    int i;
    for (i = 0; i < p->layers; i++) free(p->cells[i]);
    free(p->kinds);
    memset(p, 0, sizeof(*p));
}
static int same(const Piece *a, const Piece *b) {
    int i;
    if (a->w != b->w || a->h != b->h || a->layers != b->layers) return 0;
    for (i = 0; i < a->layers; i++) if (a->layer[i] != b->layer[i] || memcmp(a->cells[i], b->cells[i], (size_t)(a->w * a->h) * 2)) return 0;
    return 1;
}
/* How much of it has tiles of other layers in the same place, in percent. */
static int covered(const Stage *s, const Part *p, const int *layers, int count) {
    int w = s->header.width, i, k, n = 0;
    for (i = 0; i < p->count; i++) for (k = 0; k < count; k++) {
        if (layers[k] != p->layer && cell_of(s, layers[k], p->at[i] % w, p->at[i] / w)) { n++; break; }
    }
    return n * 100 / p->count;
}
/* The row of the floor it has its foot on, drawn by other layers; -1 = none. */
static int foot(const Stage *s, const Part *p, const int *layers, int count) {
    int x, y, k, row = -1, columns = 0, behind = 0;
    for (x = p->l; x < p->r; x++) {
        for (y = p->t + 1; y <= p->b && !is_floor(s, x, y); y++) { }
        if (y > p->b) continue;
        columns++;
        if (row >= 0 && abs(row - y) > 1) return -1;
        if (row < 0 || y < row) row = y;
        for (k = 0; k < count; k++) if (layers[k] != p->layer && cell_of(s, layers[k], x, y)) { behind++; break; }
    }
    return columns * 4 >= (p->r - p->l) * 3 && behind * 10 >= columns * 9 && row - p->t >= 2 ? row : -1;
}

static void cut(const Stage *s, const int *layers, int layerCount) {
    enum { PARTS = 1200 };
    Part *parts = calloc(PARTS, sizeof(*parts));
    int n = parts_of(s, layers, layerCount, parts, PARTS), w = s->header.width, i, k, q, x, y;
    for (i = 0; i < n && s_count < MOST; i++) {
        const Part *a = &parts[i];
        Piece *p = &s_pieces[s_count], piece = { 0 };
        int all = covered(s, a, layers, layerCount), row;
        if (a->count < 4 || a->r - a->l > WIDE || a->b - a->t > HIGH) continue;
        row = foot(s, a, layers, layerCount);
        piece.x = a->l; piece.y = a->t; piece.w = a->r - a->l; piece.h = a->b - a->t; piece.foot = piece.h;
        piece.how = all >= 90 && piece.w <= 8 && piece.h <= 8 ? PIECE_INSIDE : row >= 0 ? PIECE_STANDS : PIECE_BUILDING;
        if (piece.how == PIECE_STANDS) { piece.foot = row - a->t; if (piece.h > piece.foot + 1) piece.h = piece.foot + 1; }
        if (all >= 90 && piece.how != PIECE_INSIDE) continue;       /* a part of something else */
        for (q = 0; q < a->count; q++) take(s, &piece, a->layer, a->at[q] % w, a->at[q] / w);
        if (piece.how == PIECE_INSIDE) {                            /* with the hole in the wall that it is seen through */
            for (k = 0; k < layerCount; k++) for (y = a->t; y < a->b; y++) for (x = a->l; x < a->r; x++) take(s, &piece, layers[k], x, y);
        } else for (k = 0; k < n; k++) {
            const Part *b = &parts[k];
            int in = 0;
            if (k == i || b->layer == a->layer || b->count > (piece.how == PIECE_STANDS ? 12 : a->count / 3)) continue;
            for (q = 0; q < b->count; q++) {
                x = b->at[q] % w; y = b->at[q] / w;
                in += x >= a->l && x < a->r && y >= a->t && y < a->b && cell_of(s, a->layer, x, y);
            }
            if (in * (piece.how == PIECE_STANDS ? 8 : 2) < b->count || !in) continue;
            for (q = 0; q < b->count; q++) take(s, &piece, b->layer, b->at[q] % w, b->at[q] / w);
        }
        piece.kinds = calloc((size_t)(piece.w * piece.h) + 1, 1);
        for (y = 0; y < piece.h; y++) for (x = 0; x < piece.w; x++) {
            for (k = 0; k < piece.layers && !piece.cells[k][y * piece.w + x]; k++) { }
            if (k < piece.layers && piece.how == PIECE_BUILDING) piece.kinds[y * piece.w + x] = (U8)stage_kind_at(s, piece.x + x, piece.y + y);
        }
        for (k = 0; k < s_count && !same(&s_pieces[k], &piece); k++) { }
        if (k < s_count) { piece_free(&piece); continue; }
        *p = piece;
        s_count++;
    }
    for (i = 0; i < n; i++) free(parts[i].at);
    free(parts);
}
static void find_windows(const Stage *s, const int *layers, int count) {
    static const signed char beside[5][2] = { { 0, 0 }, { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    int x, y, k, i, tiles[5];
    for (y = 1; y < s->header.height - 1; y++) for (x = 1; x < s->header.width - 1; x++) {
        for (i = 0; i < 5; i++) for (tiles[i] = k = 0; k < count; k++) tiles[i] += cell_of(s, layers[k], x + beside[i][0], y + beside[i][1]) != 0;
        if (tiles[0] < 2 || !tiles[1] || !tiles[2] || !tiles[3] || !tiles[4]) continue;
        for (k = 0; k < count; k++) s_through[cell_of(s, layers[k], x, y) & TILE] = 1;
    }
    s_through[0] = 0;
}
static int by_kind(const void *a, const void *b) {
    const Piece *p = a, *q = b;
    if (p->how != q->how) return p->how - q->how;
    if (p->w * p->h != q->w * q->h) return p->w * p->h - q->w * q->h;
    return p->x != q->x ? p->x - q->x : p->y - q->y;
}

const Piece *pieces_of(const Stage *map, int *count) {
    static char id[8];
    static int part;
    const char *want = map->map.look[0] ? map->map.look : map->map.base;
    int wantPart = map->map.look[0] ? map->map.lookPart : map->map.part, i, n = 0, layers[STAGE_LAYERS];
    *count = 0;
    if (!map->map.on || map_play_of(want) != MAP_FOOT) return NULL;
    if (strcmp(id, want) || part != wantPart) {
        Stage *s = map_base(want, wantPart);
        memset(s_through, 0, sizeof(s_through));
        while (s_count) piece_free(&s_pieces[--s_count]);
        snprintf(id, sizeof(id), "%s", want);
        part = wantPart;
        for (i = 0; i < map->layerCount; i++) if (map->map.ground[i]) layers[n++] = map->map.layerOf[i];
        if (s) {
            for (i = 0; i < n && layers[i] < s->layerCount && layers[i] >= 0; i++) { }
            if (i == n) { cut(s, layers, n); find_windows(s, layers, n); }
        }
        stage_close(s);
        qsort(s_pieces, (size_t)s_count, sizeof(s_pieces[0]), by_kind);
    }
    *count = s_count;
    return s_pieces;
}

int piece_layer(const Stage *map, int layer) {
    int i;
    for (i = 0; i < map->layerCount; i++) if (map->map.ground[i] && map->map.layerOf[i] == layer) return i;
    return -1;
}
void piece_put(Stage *s, const Piece *p, int x, int y, int ground) {
    int i, k, cx, cy;
    for (cy = 0; cy < p->h; cy++) for (cx = 0; cx < p->w; cx++) {
        int tx = x + cx, ty = y + cy, at = cy * p->w + cx;
        if (tx < 0 || ty < 0 || tx >= s->header.width || ty >= s->header.height) continue;
        if (p->how == PIECE_INSIDE) for (i = 0; i < s->layerCount; i++) if (s->map.ground[i]) s->cells[i][ty * s->layers[i].r + tx] = 0;
        for (i = 0; i < p->layers; i++) {
            if (p->cells[i][at] && (k = piece_layer(s, p->layer[i])) >= 0) s->cells[k][ty * s->layers[k].r + tx] = p->cells[i][at];
        }
        if (ground && p->kinds[at]) stage_set_kind(s, tx, ty, p->kinds[at]);
    }
}

/* ---- some by themselves, for look.c ------------------------------------------- */

static unsigned s_dice;
static int roll(int n) { s_dice = s_dice * 1103515245u + 12345u; return (int)(s_dice >> 16) % n; }

static int near_one(const int (*put)[2], int count, int x, int y, int far) {
    int i;
    for (i = 0; i < count; i++) if (abs(put[i][0] - x) < far && abs(put[i][1] - y) < far * 2 / 3) return 1;
    return 0;
}
/* Is there only the filling of a wall, one tile around too? */
static int in_wall(const Stage *s, const Piece *p, int x, int y, const JoinWall *wall) {
    int cx, cy, i, k;
    if (x < 1 || y < 1 || x + p->w >= s->header.width || y + p->h >= s->header.height) return 0;
    for (cy = y - 1; cy <= y + p->h; cy++) for (cx = x - 1; cx <= x + p->w; cx++) for (i = 0; i < wall->layers; i++) {
        if ((k = piece_layer(s, wall->layer[i])) >= 0 && s->cells[k][cy * s->layers[k].r + cx] != wall->cell[i][cy % wall->h * wall->w + cx % wall->w]) return 0;
    }
    return 1;
}
static int on_floor(const Stage *s, const Piece *p, int x, int y) {
    int cx, cy;
    if (x < 1 || y - p->foot < 0 || x + p->w >= s->header.width) return 0;
    for (cx = x - 1; cx <= x + p->w; cx++) {
        if (!is_floor(s, cx, y) || stage_kind_at(s, cx, y) != stage_kind_at(s, x, y)) return 0;
        for (cy = y - p->foot; cy < y; cy++) if (stage_kind_at(s, cx, cy)) return 0;
    }
    return 1;
}
void pieces_strew(Stage *s, const JoinWall *wall) {
    enum { PUT = 400 };
    static int put[2][PUT][2];
    int have[2] = { 0, 0 }, count, how, x, y, i, k;
    const Piece *all = pieces_of(s, &count);
    s_dice = (unsigned)(s->header.width * 31 + s->header.height);
    for (y = 1; y < s->header.height; y++) for (x = 1; x < s->header.width; x++) for (how = 0; how < 2; how++) {
        const Piece *p;
        int kinds = 0, first = -1;
        for (i = 0; i < count; i++) if (all[i].how == how) { if (first < 0) first = i; kinds++; }
        if (!kinds || have[how] == PUT || roll(how == PIECE_INSIDE ? 3 : 5)) continue;
        k = first + roll(kinds);
        p = &all[k];
        if (near_one((const int (*)[2])put[how], have[how], x, y, how == PIECE_INSIDE ? 14 : 20 + p->w)) continue;
        if (how == PIECE_INSIDE ? !wall->w || !in_wall(s, p, x, y, wall) : !on_floor(s, p, x, y)) continue;
        put[how][have[how]][0] = x;
        put[how][have[how]++][1] = y;
        piece_put(s, p, x, how == PIECE_INSIDE ? y : y - p->foot, 0);
    }
}
