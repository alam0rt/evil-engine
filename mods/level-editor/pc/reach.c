/* =============================================================================
 * reach.c  --  where can Klaymen get to in a map? See reach.h.
 * ========================================================================== */
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "maps.h"
#include "reach.h"
#include "stage.h"

typedef unsigned long long U64;
typedef unsigned char U8;

enum { TILE = 16, PIT = 0x5B, WALL = 0x65, POLE = 0x7D, SHAFT = 0x53, NONE = -1000, WAY = 300 };
/* The ways to leave a place; after them those of the things that throw him up, and of the shafts. */
enum { RUN, TAP, FALL, BUMP, OFF_POLE, OWN };
enum { MOVES = OWN + LAB_LIFTS + LAB_THINGS * LAB_BOUNCES };

typedef struct Spot { short l, r, y; int thing; const LabThing *is; U8 used; } Spot;      /* something that carries him or throws him up, at one place of its way */
typedef struct Search {
    const Stage *s;
    const Lab *lab;
    const LabArc *arc[MOVES];
    int w, h, words, flags, part;           /* pixels; 64 of them in a word */
    int rows;
    U64 *wall, *dead, *flat, *slope, *pole, *thin, *beside;  /* for each row of tiles; thin: open from below; beside: not on a floor, but he gets hold of it */
    U64 **want[MOVES], **done[MOVES];       /* [move][y]: from where; made when needed */
    int *todo, todoFirst, todoCount, todoRoom;      /* move, y: a ring. A row waits there once, and gathers all that is to leave from it. */
    U8 *waits[MOVES];                       /* [y] */
    U64 *air, *stand;                       /* [y / REACH_CELL]; [row of tiles] */
    int *walk, walkCount, walkRoom;
    U64 **down;                             /* [y]: from there he has fallen already, as fast as he gets */
    int steady[MOVES], fastest;             /* from which step on he falls like that; so many pixels in a step */
    Spot *spots;
    int spotCount, spotRoom, *spotAt, deep; /* spotAt[y]: the first that is not higher; how deep the deepest is */
    U8 *things, *poles;                     /* he has been on it; [row][tile] */
} Search;

static int has(const U64 *a, int x) { return (int)(a[x >> 6] >> (x & 63) & 1); }
static void put(U64 *a, int x) { a[x >> 6] |= 1ull << (x & 63); }
static int kind(const Search *q, int x, int row) { return x < 0 || row < 0 || x >= q->w || row >= q->rows ? 0 : stage_kind_at(q->s, x / TILE, row); }
/* The pixel where his feet are on that tile, or NONE. */
static int floor_of(const Search *q, int x, int row) {
    int k = kind(q, x, row);
    if (k == WALL) return row * TILE - 1;
    if (k <= 0 || !q->lab->solid[k]) return NONE;
    return row * TILE + 15 - port_editor_slope(k, x & 15);
}
/* Is there room for him with his feet at y? */
static int blocked(const Search *q, int x, int y) {
    int row;
    if (x < 0 || x >= q->w) return 1;
    for (row = (y - 1) >> 4; row >= 0 && row >= (y - q->lab->body + 1) >> 4; row--) if (has(q->wall + row * q->words, x)) return 1;
    return 0;
}
static void go(Search *q, int move, int x, int y) {
    int i;
    if (!q->arc[move] || !q->arc[move]->count || y < 0 || y >= q->h || x < 0 || x >= q->w) return;
    if (!q->want[move]) { q->want[move] = calloc((size_t)q->h, sizeof(U64 *)); q->done[move] = calloc((size_t)q->h, sizeof(U64 *)); q->waits[move] = calloc((size_t)q->h, 1); }
    if (!q->want[move][y]) { q->want[move][y] = calloc((size_t)q->words, 8); q->done[move][y] = calloc((size_t)q->words, 8); }
    if (has(q->want[move][y], x) || has(q->done[move][y], x)) return;
    put(q->want[move][y], x);
    if (q->waits[move][y]) return;
    q->waits[move][y] = 1;
    if (q->todoCount == q->todoRoom) {
        int i, room = q->todoRoom * 2 + 256, *more = malloc(sizeof(int) * 2 * (size_t)room);
        for (i = 0; i < q->todoCount; i++) memcpy(more + i * 2, q->todo + (q->todoFirst + i) % q->todoRoom * 2, sizeof(int) * 2);
        free(q->todo);
        q->todo = more; q->todoRoom = room; q->todoFirst = 0;
    }
    i = (q->todoFirst + q->todoCount++) % q->todoRoom;
    q->todo[i * 2] = move;
    q->todo[i * 2 + 1] = y;
}
static void jump(Search *q, int x, int y) { if (!(q->flags & REACH_NO_JUMP)) { go(q, RUN, x, y); go(q, TAP, x, y); } }
static void land(Search *q, int x, int row) {
    if (row < 0 || row >= q->rows || x < 0 || x >= q->w || has(q->stand + row * q->words, x)) return;
    put(q->stand + row * q->words, x);
    if (q->walkCount == q->walkRoom) q->walk = realloc(q->walk, sizeof(int) * 2 * (size_t)(q->walkRoom = q->walkRoom * 2 + 1024));
    q->walk[q->walkCount * 2] = x;
    q->walk[q->walkCount++ * 2 + 1] = row;
}
/* On foot as far as the floor goes; from everywhere he can jump, and at its end he falls. */
static void walk(Search *q) {
    while (q->walkCount) {
        int x = q->walk[--q->walkCount * 2], row = q->walk[q->walkCount * 2 + 1], y = floor_of(q, x, row), side, i;
        if (y == NONE) continue;
        jump(q, x, y);
        if (kind(q, x, (y - 7) >> 4) == SHAFT || kind(q, x, row - 1) == SHAFT) for (i = row - 1; i >= 0; i--) if (kind(q, x, i) != SHAFT) {
            int high = row - 1 - i > LAB_TALLEST ? LAB_TALLEST : row - 1 - i, k;      /* thrown out at its top */
            for (k = 0; k < q->lab->liftCount; k++) if (q->lab->liftRows[k] == high) go(q, OWN + k, x, (i + 1) * TILE - 1);
            break;
        }
        for (side = -1; side <= 1; side += 2) {
            static const signed char k_try[3] = { 0, -1, 1 };
            int to = x + side, best = NONE, bestRow = 0;
            for (i = 0; i < 3; i++) {
                int f = floor_of(q, to, row + k_try[i]);
                if (f != NONE && f >= y - 8 && f <= y + TILE && (best == NONE || abs(f - y) < abs(best - y))) { best = f; bestRow = row + k_try[i]; }
            }
            if (to < 0 || to >= q->w) continue;
            if (best != NONE) { if (!blocked(q, to, best)) land(q, to, bestRow); }
            else if (!blocked(q, to, y)) {
                int late = (q->flags & REACH_NO_RUN ? q->lab->lateWalk : q->lab->late) * q->part / 100;
                go(q, FALL, to, y);
                for (i = 0; i < late && !blocked(q, to + side * i, y); i++) jump(q, to + side * i, y);      /* he runs on before he takes off */
            }
        }
    }
}
static void ride(Search *q, int thing) {        /* he goes along with it, and gets off anywhere */
    int i, x;
    if (q->things[thing]) return;
    q->things[thing] = 1;
    for (i = 0; i < q->spotCount; i++) {
        const Spot *o = &q->spots[i];
        if (o->thing != thing) continue;
        for (x = o->l; x <= o->r; x++) if (x >= 0 && x < q->w && o->y > 0 && !blocked(q, x, o->y)) jump(q, x, o->y);
        go(q, FALL, o->l - 1, o->y);
        go(q, FALL, o->r + 1, o->y);
    }
}
static const LabThing *asked(const Search *q, int i) { return lab_thing(q->lab, q->s->objects[i].layer, q->s->objects[i].type); }

static int part_of(const Search *q, const LabArc *a, int i) {
    int last = a->count - 1, step = last ? a->x[last] - a->x[last - 1] : 0;
    int far = i <= last ? a->x[i] : a->x[last] + step * (i - last);
    /* No faster than without the run button. */
    if (q->flags & REACH_NO_RUN && a != &q->lab->walk && a != &q->lab->step) {
        const LabArc *w = &q->lab->walk;
        int slow = i < w->count ? w->x[i] : w->count ? w->x[w->count - 1] + (w->x[w->count - 1] - w->x[0]) * (i - w->count + 1) / w->count : far;
        if (slow < far) far = slow;
    }
    return far * q->part / 100;
}
static int down_of(const LabArc *a, int i) {
    int last = a->count - 1, step = last ? a->y[last] - a->y[last - 1] : 8;
    return i <= last ? a->y[i] : a->y[last] + (step < 1 ? 1 : step) * (i - last);
}
/* As wide as he can be in the next step. to: with room for it; first, last: words that are in use. */
static void spread(U64 *a, U64 *tmp, int by, int words, int *first, int *last) {
    int i;
    if (*first > 0) --*first;
    if (*last < words - 1) ++*last;
    while (by > 0) {
        for (i = *first; i <= *last; i++) tmp[i] = a[i] | a[i] << 1 | a[i] >> 1 | (i > *first ? a[i - 1] >> 63 : 0) | (i < *last ? a[i + 1] << 63 : 0);
        for (i = *first; i <= *last; i++) a[i] = tmp[i];
        by--;
    }
}
/* The word i of a row, moved so that bit x is what was at x + by; by is less than 64. */
static U64 moved(const U64 *a, int i, int by, int words) {
    if (by > 0) return a[i] >> by | (i < words - 1 ? a[i + 1] << (64 - by) : 0);
    return a[i] << -by | (i > 0 ? a[i - 1] >> (64 + by) : 0);
}
/* The end of a fall is always the same: from which step on is this arc like that? */
static int steady(const LabArc *a, int by) {
    int i = a->count - 1, k;
    if (i < 20 || a->y[i] - a->y[i - 1] != by) return 1 << 30;
    while (i > 0 && a->y[i] - a->y[i - 1] == by) i--;
    k = a->x[a->count - 1] - a->x[i];               /* and to the side as fast as at the end */
    while (i < a->count - 1 && abs((a->x[a->count - 1] - a->x[i]) * 20 - (a->x[a->count - 1] - a->x[a->count - 21]) * (a->count - 1 - i)) > 40) i++;
    return k < 0 ? 1 << 30 : i;
}
static void fly(Search *q, int move, int from) {
    const LabArc *a = q->arc[move];
    int first = q->words, last = -1, i, k, step, y = from, was, x;
    U64 *cur = calloc((size_t)q->words * 2, 8), *tmp = cur + q->words;
    for (i = 0; i < q->words; i++) {
        cur[i] = q->want[move][from][i] & ~q->done[move][from][i];
        q->done[move][from][i] |= cur[i];
        q->want[move][from][i] = 0;
        if (cur[i]) { if (i < first) first = i; last = i; }
    }
    for (step = 0; last >= first; step++) {
        int row, any = 0;
        was = y;
        spread(cur, tmp, part_of(q, a, step) - (step ? part_of(q, a, step - 1) : 0), q->words, &first, &last);
        /* What is beside him, at the height where he still is. */
        for (row = (was - 1) >> 4; row >= 0 && row >= (was - q->lab->body + 1) >> 4; row--) for (i = first; i <= last; i++) cur[i] &= ~q->wall[row * q->words + i];
        y = from + down_of(a, step);
        if (y >= q->h + 200) break;
        for (row = y >> 4; row >= 0 && row >= (y - q->lab->body + 1) >> 4; row--) if (row < q->rows) for (i = first; i <= last; i++) cur[i] &= ~q->dead[row * q->words + i];
        if (y < was) {                      /* does his head hit something? */
            for (row = (was - q->lab->head) >> 4; row >= 0 && row >= (y - q->lab->head) >> 4; row--) for (i = first; i <= last; i++) {
                U64 hit = cur[i] & q->wall[row * q->words + i];
                if (!hit) continue;
                cur[i] &= ~hit;
                for (; hit; hit &= hit - 1) go(q, BUMP, i * 64 + __builtin_ctzll(hit), (row + 1) * TILE - 1 + (q->lab->body > q->lab->head ? q->lab->body : q->lab->head));     /* with all of him below it */
            }
        } else {                            /* also at the very top, where things throw him up already */
            /* Things first: they are above the floor that they stand on. */
            for (k = q->spotAt[was - q->deep < -1 ? 0 : was - q->deep + 1]; k < q->spotCount && q->spots[k].y <= y; k++) {
                Spot *o = &q->spots[k];
                int hit = 0;
                if (o->y + o->is->deep < was + !o->is->deep) continue;
                if (o->r < first * 64 || o->l > last * 64 + 63) continue;
                for (i = o->l < first * 64 ? first : o->l >> 6; i <= last && i <= o->r >> 6; i++) {
                    U64 on = cur[i];
                    const LabThing *t = o->is;
                    if (i == o->l >> 6) on &= ~0ull << (o->l & 63);
                    if (i == o->r >> 6) on &= ~0ull >> (63 - (o->r & 63));
                    if (!on) continue;
                    hit = 1;
                    cur[i] &= ~on;
                    if (t->how == LAB_BOUNCES_HIM && !(q->flags & REACH_ONCE)) {
                        int at = o->y >= was ? o->y : o->y + (was - o->y + 7) / 8 * 8;     /* a few heights will do, and none too high */
                        int b, n = OWN + LAB_LIFTS + (int)(t - q->lab->thing) * LAB_BOUNCES;
                        for (; on; on &= on - 1) for (b = t->up[1].count != 0; b < LAB_BOUNCES; b++) if (t->up[b].count) go(q, n + b, i * 64 + __builtin_ctzll(on), at);
                    }
                }
                if (!hit) continue;
                o->used = 1;
                if (o->is->how == LAB_CARRIES_HIM && !(q->flags & REACH_ONCE)) ride(q, o->thing);
            }
            for (row = (was - q->lab->grabDeep) >> 4; row <= y >> 4 && row < q->rows; row++) {
                if (row < 0) continue;
                for (i = first; i <= last; i++) {
                    int g;
                    U64 on = 0, slope = cur[i] & q->slope[row * q->words + i], pole = cur[i] & q->pole[row * q->words + i];
                    if (row * TILE - 1 > was - 1 && row * TILE - 1 <= y) {
                        on = cur[i] & q->flat[row * q->words + i];
                        cur[i] &= ~on;
                        for (; on; on &= on - 1) land(q, i * 64 + __builtin_ctzll(on), row);
                    }
                    /* Beside it, but near enough; also with his feet a little below it, where he was before this step to the side. */
                    if (row * TILE - 1 <= y && was - (row * TILE - 1) <= q->lab->grabDeep) {
                        for (g = -q->lab->grab; cur[i] & q->beside[row * q->words + i] && q->part >= 100 && q->lab->grab && g <= q->lab->grab; g += 2 * q->lab->grab)
                            for (on = cur[i] & q->beside[row * q->words + i] & moved(q->flat + row * q->words, i, g, q->words); on; on &= on - 1) {
                                int at = i * 64 + __builtin_ctzll(on) + g;
                                if (at >= 0 && at < q->w && !has(q->stand + row * q->words, at) && !blocked(q, at, row * TILE - 1)) land(q, at, row);
                            }
                    }
                    if (y >= row * TILE && y - (row * TILE - 1) <= q->lab->sink) {      /* in from the side or from below */
                        on = cur[i] & q->thin[row * q->words + i];
                        cur[i] &= ~on;
                        for (; on; on &= on - 1) land(q, i * 64 + __builtin_ctzll(on), row);
                    }
                    for (; slope; slope &= slope - 1) {
                        int f;
                        x = i * 64 + __builtin_ctzll(slope);
                        f = floor_of(q, x, row);
                        if (f == NONE || f > y || (f < was && (y >> 4 != row || y - f > q->lab->sink))) continue;
                        cur[i] &= ~(1ull << (x & 63));
                        land(q, x, row);
                    }
                    if (q->flags & REACH_NO_JUMP) pole = 0;
                    for (; pole; pole &= pole - 1) {        /* up and down all of it */
                        int px, up;
                        x = i * 64 + __builtin_ctzll(pole);
                        for (px = x / TILE - 1; px <= x / TILE + 1; px++) if (kind(q, px * TILE, row) == POLE && !q->poles[row * (q->w / TILE) + px]) {
                            for (up = row; kind(q, px * TILE, up) == POLE; up--) q->poles[up * (q->w / TILE) + px] = 1;
                            for (up = row; kind(q, px * TILE, up) == POLE; up++) q->poles[up * (q->w / TILE) + px] = 1;
                            for (up = row; kind(q, px * TILE, up) == POLE; up--) go(q, OFF_POLE, px * TILE + 8, up * TILE + 8);
                            for (up = row; kind(q, px * TILE, up) == POLE; up++) go(q, OFF_POLE, px * TILE + 8, up * TILE + 8);
                        }
                    }
                }
            }
        }
        if (step > q->steady[move] && y >= 0 && y < q->h) {
            if (!q->down[y]) q->down[y] = calloc((size_t)q->words, 8);
            for (i = first; i <= last; i++) { U64 is = cur[i]; cur[i] &= ~q->down[y][i]; q->down[y][i] |= is; }
        }
        for (i = first; i <= last; i++) any |= cur[i] != 0;
        if (!any) break;
        for (k = (y < was ? y : was) / REACH_CELL; k <= (y > was ? y : was) / REACH_CELL; k++)
            if (k >= 0 && k * REACH_CELL < q->h) for (i = first; i <= last; i++) q->air[k * q->words + i] |= cur[i];
        while (first < last && !cur[first]) first++;
        while (last > first && !cur[last]) last--;
    }
    free(cur);
}
static void next(Search *q) {
    int move = q->todo[q->todoFirst * 2], y = q->todo[q->todoFirst * 2 + 1];
    q->todoFirst = (q->todoFirst + 1) % q->todoRoom;
    q->todoCount--;
    q->waits[move][y] = 0;
    fly(q, move, y);
}
static void spot(Search *q, int thing, int x, int y, const LabThing *t) {
    if (q->spotCount == q->spotRoom) q->spots = realloc(q->spots, sizeof(Spot) * (size_t)(q->spotRoom = q->spotRoom * 2 + 256));
    q->spots[q->spotCount++] = (Spot){ (short)(x + t->l), (short)(x + t->r), (short)(y + t->y), thing, t, 0 };
}
static int by_height(const void *a, const void *b) { return ((const Spot *)a)->y - ((const Spot *)b)->y; }
static void prepare(Search *q) {
    static short way[WAY][2];
    int x, row, i, k, n;
    size_t rows = (size_t)q->rows * (size_t)q->words;
    q->wall = calloc(rows * 7, 8);
    q->dead = q->wall + rows; q->flat = q->dead + rows; q->slope = q->flat + rows; q->pole = q->slope + rows; q->thin = q->pole + rows; q->beside = q->thin + rows;
    for (row = 0; row < q->rows; row++) for (x = 0; x < q->s->header.width; x++) {
        int v = stage_kind_at(q->s, x, row), flat = v == WALL, level = 1;
        if (v <= 0) continue;
        if (v != WALL && q->lab->solid[v]) {
            for (i = 0; i < 16; i++) level &= port_editor_slope(v, i) >= 15;
            flat = level;
        }
        for (i = 0; i < 16; i++) {
            int at = row * q->words, px = x * TILE + i;
            if (v == WALL) put(q->wall + at, px);
            if (q->lab->deadly[v] || v == PIT) put(q->dead + at, px);
            if (flat) put(q->flat + at, px);
            if (flat && v != WALL) put(q->thin + at, px);
            else if (v != WALL && q->lab->solid[v]) put(q->slope + at, px);
            if (v == POLE) for (k = -TILE; k <= TILE; k += TILE) if (px + k >= 0 && px + k < q->w) put(q->pole + at, px + k);
        }
    }
    for (i = 0; i < q->s->objectCount; i++) {
        const StageObject *o = &q->s->objects[i];
        const LabThing *t = asked(q, i);
        if (!t || t->how == LAB_NOTHING || t->how == LAB_TAKES_HIM || (t->how == LAB_BOUNCES_HIM && q->flags & REACH_NO_BOUNCE)) continue;
        if (t->deep > q->deep) q->deep = t->deep;
        n = path_seen(q->s, o, way, WAY);
        if (!n) spot(q, i, o->x, o->y, t);
        for (k = 0; k < n; k++) spot(q, i, o->x + way[k][0], o->y + way[k][1], t);
    }
    if (q->spotCount) qsort(q->spots, (size_t)q->spotCount, sizeof(Spot), by_height);
    q->spotAt = malloc(sizeof(int) * (size_t)(q->h + 1200));
    for (i = k = 0; i < q->h + 1200; i++) { while (k < q->spotCount && q->spots[k].y < i) k++; q->spotAt[i] = k; }
}
static void begin(Search *q, const Stage *map, const Lab *lab, int part, int flags) {
    int i, k;
    memset(q, 0, sizeof(*q));
    q->s = map; q->lab = lab; q->flags = flags; q->part = part;
    q->rows = map->header.height;
    q->w = map->header.width * TILE;
    q->h = q->rows * TILE;
    q->words = (q->w + 63) / 64;
    q->arc[RUN] = flags & REACH_NO_RUN ? &lab->walk : &lab->run;
    q->arc[TAP] = &lab->tap;
    q->arc[FALL] = flags & REACH_NO_RUN ? &lab->step : &lab->fall;
    q->arc[BUMP] = &lab->bump;
    q->arc[OFF_POLE] = &lab->pole;
    for (i = 0; i < lab->liftCount; i++) q->arc[OWN + i] = &lab->lift[i];
    for (i = 0; i < lab->thingCount; i++) for (k = 0; k < LAB_BOUNCES; k++) q->arc[OWN + LAB_LIFTS + i * LAB_BOUNCES + k] = &lab->thing[i].up[k];
    q->fastest = lab->fall.count > 1 ? lab->fall.y[lab->fall.count - 1] - lab->fall.y[lab->fall.count - 2] : 0;
    for (i = 0; i < MOVES; i++) if (q->arc[i]) q->steady[i] = steady(q->arc[i], q->fastest);
    q->down = calloc((size_t)q->h, sizeof(U64 *));
    q->air = calloc((size_t)(q->h / REACH_CELL + 1) * (size_t)q->words, 8);
    q->stand = calloc((size_t)q->rows * (size_t)q->words, 8);
    q->things = calloc((size_t)map->objectCount + 1, 1);
    q->poles = calloc((size_t)q->rows * (size_t)map->header.width + 1, 1);
    prepare(q);
    for (i = 0; lab->grab && i < q->rows; i++) for (k = 0; k < q->words; k++) {
        const U64 *flat = q->flat + i * q->words;
        q->beside[i * q->words + k] = (moved(flat, k, lab->grab, q->words) | moved(flat, k, -lab->grab, q->words)) & ~flat[k];
    }
}
static void run(Search *q) {
    while (q->todoCount || q->walkCount) {
        walk(q);
        if (q->todoCount) next(q);
    }
}
static void mark(const Search *q, Reach *r) {
    int i, k, row;
    for (k = 0; k < r->h; k++) for (i = 0; i < r->w; i++) if (q->air[k * q->words + i * REACH_CELL / 64] >> (i * REACH_CELL & 63) & 15) r->at[k * r->w + i] |= REACH_AIR;
    for (row = 0; row < q->rows; row++) for (i = 0; i < q->w; i++) if (has(q->stand + row * q->words, i)) {
        int f = floor_of(q, i, row);
        if (f >= 0 && f < q->h) r->at[f / REACH_CELL * r->w + i / REACH_CELL] |= REACH_FLOOR;
    }
    for (k = 0; k < q->spotCount; k++) if (q->spots[k].used || (q->spots[k].is->how == LAB_CARRIES_HIM && q->things[q->spots[k].thing]))
        for (i = q->spots[k].l; i <= q->spots[k].r; i++) if (i >= 0 && i < q->w && q->spots[k].y >= 0 && q->spots[k].y < q->h) r->at[q->spots[k].y / REACH_CELL * r->w + i / REACH_CELL] |= REACH_PLACE;
}
static void end(Search *q) {
    int i, k;
    for (i = 0; i < MOVES; i++) if (q->want[i]) {
        for (k = 0; k < q->h; k++) { free(q->want[i][k]); free(q->done[i][k]); }
        free(q->want[i]);
        free(q->done[i]);
        free(q->waits[i]);
    }
    for (k = 0; k < q->h; k++) free(q->down[k]);
    free(q->down); free(q->wall); free(q->air); free(q->stand); free(q->things); free(q->poles); free(q->spots); free(q->spotAt); free(q->todo); free(q->walk);
}
/* A place in that box where he has been, in the air or on foot. */
static int been(const Search *q, int l, int t, int right, int b, int *x, int *y) {
    int row;
    for (*x = l < 0 ? 0 : l; *x <= right && *x < q->w; ++*x) {
        for (*y = t < 0 ? 0 : t; *y <= b && *y < q->h; *y += REACH_CELL) if (has(q->air + *y / REACH_CELL * q->words, *x)) return 1;
        for (row = t < 0 ? 0 : t >> 4; row <= b >> 4 && row < q->rows; row++) if (has(q->stand + row * q->words, *x)) {
            *y = floor_of(q, *x, row);
            if (*y >= t && *y <= b) return 1;
        }
    }
    return 0;
}
Reach *reach_from(const Stage *map, const Lab *lab, int x, int y, int part, int flags) {
    Search q[LAB_FORMS];
    Reach *r;
    U8 *taken;
    int i, k, row, more = 1, on[LAB_FORMS];
    if (!lab || !lab->ok) return NULL;
    for (k = 0; k < LAB_FORMS; k++) {
        const Lab *as = k == LAB_PLAIN ? lab : lab->as[k];
        on[k] = as && as->ok && (k == LAB_PLAIN || !(flags & REACH_ONCE));
        if (on[k]) begin(&q[k], map, as, part, flags);
    }
    /* He may begin with his head in a low roof: the game puts him on the floor. */
    for (i = 0; i < 6 * TILE && !(flags & REACH_ONCE) && blocked(&q[0], x, y); i++) y++;
    if (flags & REACH_ONCE) {               /* from anywhere on the floor below, and then no further */
        for (row = y >> 4; row < q[0].rows && (row < 0 || floor_of(&q[0], x, row) == NONE || floor_of(&q[0], x, row) < y - TILE); row++) { }
        if (row < q[0].rows) {
            land(&q[0], x, row);
            walk(&q[0]);
            while (q[0].todoCount) next(&q[0]);
        }
    } else go(&q[0], FALL, x, y);
    taken = calloc((size_t)map->objectCount + 1, 1);
    while (more && !(flags & REACH_ONCE)) {
        more = 0;
        for (k = 0; k < LAB_FORMS; k++) if (on[k]) {
            run(&q[k]);
            for (i = 0; i < map->objectCount; i++) {        /* what turns him into something else: from there on with that one's jumps */
                const StageObject *o = &map->objects[i];
                const LabThing *t = lab_thing(q[k].lab, o->layer, o->type);
                int to = !t || !t->turns ? k : t->turns == k ? LAB_PLAIN : t->turns;
                if (to == k || !on[to] || taken[i] & 1 << k || !been(&q[k], o->x + t->gl, o->y + t->gy, o->x + t->gr, o->y + t->gy + q[k].lab->head, &x, &y)) continue;
                taken[i] |= (U8)(1 << k);
                go(&q[to], FALL, x, y);
                more = 1;
            }
        }
    }
    free(taken);
    r = calloc(1, sizeof(*r));
    r->w = (q[0].w + REACH_CELL - 1) / REACH_CELL;
    r->h = (q[0].h + REACH_CELL - 1) / REACH_CELL;
    r->at = calloc((size_t)r->w * (size_t)r->h, 1);
    for (k = 0; k < LAB_FORMS; k++) if (on[k]) { mark(&q[k], r); end(&q[k]); }
    return r;
}
int reach_all(ReachAll *all, const Stage *map, const Lab *lab, int x, int y, int part) {
    static const int k_flags[REACH_LEVELS] = { 0, REACH_NO_JUMP | REACH_NO_RUN | REACH_NO_BOUNCE, REACH_NO_RUN | REACH_NO_BOUNCE, REACH_NO_BOUNCE, 0 };
    int i;
    memset(all, 0, sizeof(*all));
    if (!lab || !lab->ok) return 0;
    for (i = 1; i < REACH_LEVELS; i++) all->by[i] = reach_from(map, lab, x, y, part, k_flags[i]);
    return 1;
}
void reach_all_free(ReachAll *all) { int i; for (i = 0; i < REACH_LEVELS; i++) { reach_free(all->by[i]); all->by[i] = NULL; } }
const char *reach_word(int level) {
    static const char *const k_word[REACH_LEVELS] = { "NOT", "WALKING ONLY", "JUMPING, WITHOUT RUNNING", "RUNNING AND JUMPING", "BOUNCING OFF THINGS" };
    return k_word[level > 0 && level < REACH_LEVELS ? level : 0];
}
static int least(const ReachAll *all, int l, int t, int r, int b, int what) {
    int i;
    for (i = 1; i < REACH_LEVELS; i++) if (all->by[i] && reach_box(all->by[i], l, t, r, b, what)) return i;
    return 0;
}
int reach_thing(const ReachAll *all, const Stage *map, const Lab *lab, int i) {
    const StageObject *o = &map->objects[i];
    const LabThing *t = lab_thing(lab, o->layer, o->type);
    if (!t || !t->gives || (o->layer & 15) != 2) return -1;
    /* From where his feet are just low enough to where it is at his head. */
    return least(all, o->x + t->gl, o->y + t->gy, o->x + t->gr, o->y + t->gy + lab->head, REACH_AIR | REACH_FLOOR | REACH_PLACE);
}
int reach_leaves(const Reach *r, const Stage *map, const Lab *lab, int i) {
    const StageObject *o = &map->objects[i];
    const LabThing *t = lab_thing(lab, o->layer, o->type);
    return r && t && t->how == LAB_TAKES_HIM && reach_box(r, o->x + t->l, o->y + t->y, o->x + t->r, o->y + t->y + t->deep, REACH_AIR | REACH_FLOOR | REACH_PLACE);
}
int reach_exit(const ReachAll *all, const Stage *map, const Lab *lab, int i) {
    int k;
    for (k = 1; k < REACH_LEVELS; k++) if (reach_leaves(all->by[k], map, lab, i)) return k;
    return 0;
}
void reach_free(Reach *r) { if (r) { free(r->at); free(r); } }
int reach_box(const Reach *r, int l, int t, int right, int b, int what) {
    int x, y;
    for (y = t < 0 ? 0 : t / REACH_CELL; y <= b / REACH_CELL && y < r->h; y++)
        for (x = l < 0 ? 0 : l / REACH_CELL; x <= right / REACH_CELL && x < r->w; x++) if (r->at[y * r->w + x] & what) return 1;
    return 0;
}
int reach_gap(const Lab *lab, int up, int part) {
    int i, best = 0, floor = -up * TILE + (part >= 100 ? lab->grabDeep : 0);
    for (i = 1; i < lab->run.count; i++) if (lab->run.y[i] > lab->run.y[i - 1] && lab->run.y[i - 1] <= floor && lab->run.x[i] > best) best = part >= 100 || lab->run.y[i] <= floor ? lab->run.x[i] : lab->run.x[i - 1];
    return ((best + lab->late) * part / 100 + (part >= 100 ? lab->grab : 0)) / TILE;      /* with ease = without the edge that he just gets hold of */
}
int reach_rise(const Lab *lab, int part) {
    int i, top = 0;
    for (i = 0; i < lab->run.count; i++) if (-lab->run.y[i] > top) top = -lab->run.y[i];
    return top * part / 100 / TILE;
}
