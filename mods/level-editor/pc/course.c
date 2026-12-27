/* =============================================================================
 * course.c  --  maps in which he runs by himself on Drivey, as in the level RUNN
 * =============================================================================
 * The road of that level is one long picture without pieces that repeat. But some of its
 * columns are the same as others in every tile, and there one can go on from the other: so
 * a course is a walk along the disc's own road that now and then goes on somewhere else, and
 * no join can be seen, because each column has the neighbours it has on the disc. The gaps, what hangs
 * above the road and the things on it come along.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crc32.h"
#include "editor.h"
#include "maps.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;

enum { OUT = 99, LEAVE = 0, LEAVE_QS = 45, BOMB = 43, CLAY = 2, SCREEN = 24, ALONE = 14, NEW = 40 };

int course_map(const Stage *s) { return s->map.on && map_play_of(s->map.base) == MAP_RUN; }
static int is_road(int kind) { return kind && kind < 0x3C; }
static int same_layer(const StageLayer *l) { return l->scrollX == 0x10000 && l->scrollY == 0x10000 && !l->repeatX && !l->repeatY; }

/* All that a column of the road has: its tiles in each layer that goes with it, and the ground. */
static U32 column(const Stage *s, int x) {
    U32 sum = 0;
    int i, y;
    for (i = 0; i < s->layerCount; i++) {
        const StageLayer *l = &s->layers[i];
        if (!same_layer(l)) continue;
        for (y = 0; y < s->header.height; y++) {
            U16 v[3] = { (U16)(s->map.on ? s->map.layerOf[i] : i), (U16)y, 0 };
            if (x >= l->l && y >= l->t && x < l->l + l->r && y < l->t + l->b) v[2] = s->cells[i][(y - l->t) * l->r + x - l->l];
            if (v[2]) sum = crc32_more(sum, (const U8 *)v, sizeof(v));
        }
    }
    for (y = 0; y < s->header.height; y++) {
        U8 v[3] = { 255, (U8)y, (U8)stage_kind_at(s, x, y) };
        if (v[2]) sum = crc32_more(sum, v, sizeof(v));
    }
    return sum;
}
static int has_road(const Stage *s, int x) {
    int y;
    for (y = 0; y < s->header.height; y++) if (is_road(stage_kind_at(s, x, y))) return 1;
    return 0;
}

static U32 s_seed;
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return n > 0 ? (int)((s_seed >> 16 & 0x7FFF) * (U32)n >> 15) : 0; }

/* Which column of the base stands at each place, from `x` on, the first of them being `at`. The width
 * that it gets: the nearest one that comes out even. 0 = there is no such way. */
static int walk(const Stage *base, const U32 *sum, int end, const MapRecipe *r, int x, int at, short *road) {
    int n = base->header.width, wide = r->width, i, k, d, since = 0, *twin = malloc(sizeof(int) * (size_t)n), *used = calloc((size_t)n, sizeof(int));
    U8 *can;                                /* [left][column]: from there it is possible to come out at the end with so many to go */
    int most = MAP_WIDE - x;
    for (i = 0; i < n; i++) {               /* the next one that is the same, round and round */
        twin[i] = i;
        if (!has_road(base, i)) continue;
        for (k = (i + 1) % n; k != i; k = (k + 1) % n) if (sum[k] == sum[i] && k > 0 && i > 0 && has_road(base, k)) { twin[i] = k; break; }
    }
    can = calloc((size_t)(most + 1), (size_t)n);
    for (i = end; i < n; i++) if (n - i <= most) can[(n - i) * n + i] = 1;     /* the last stretch is that of the disc */
    for (k = 1; k <= most; k++) {
        for (i = 0; i < end; i++) if (can[(k - 1) * n + i + 1]) can[k * n + i] = 1;
        for (i = 0; i < end; i++) if (!can[k * n + i]) {
            int t;
            for (t = twin[i]; t != i; t = twin[t]) if (t < end && can[(k - 1) * n + t + 1]) { can[k * n + i] = 1; break; }
        }
    }
    for (d = 0; d < MAP_WIDE; d = d > 0 ? -d : 1 - d) {
        k = r->width + d - x;
        if (k > 0 && k <= most && can[k * n + at]) break;
    }
    wide = r->width + d;
    if (d >= MAP_WIDE) { free(can); free(twin); free(used); return 0; }
    for (i = at; ; x++) {
        int left = wide - x, best = -1, bestCost = 0, t = i;
        road[x] = (short)i;
        used[i]++;
        since++;
        if (left == 1) break;
        /* On from this one, or from one that is the same: not back and forth, not the same stretch again. */
        do {
            if ((t == i || (i < end && t < end)) && t + 1 < n && can[(left - 1) * n + t + 1]) {
                int cost = roll(60), gap = 0;
                for (k = 1; k < NEW && t + k < n; k++) { cost += used[t + k] * 12; gap += !has_road(base, t + k); }
                cost -= gap * (r->rough - 1) * 25;
                if (t == i) cost -= since < ALONE ? 4000 : 0;
                if (best < 0 || cost < bestCost) { best = t; bestCost = cost; }
            }
            t = twin[t];
        } while (t != i);
        if (best < 0) { free(can); free(twin); free(used); return 0; }
        if (best != i) since = 0;
        i = best + 1;
    }
    free(can); free(twin); free(used);
    return wide;
}

int course_thing(const StageObject *o) {
    int layer = o->layer & 15;
    return (layer == 3 && o->type == 43) || (layer == 2 && (o->type == CLAY || o->type == 9 || o->type == 24 || (o->type >= 201 && o->type <= 228)));
}
static void add_zone(Stage *s, StageZone z, int by) {
    if (s->zoneCount >= STAGE_ZONES) return;
    z.l = (short)(z.l + by * 16);
    z.r = (short)(z.r + by * 16);
    if (z.kind == LEAVE_QS) z.kind = LEAVE;         /* three swirly Qs lead nowhere else here */
    if (z.kind == LEAVE) z.arg = OUT;
    s->zones[s->zoneCount] = z;
    s->zoneFrom[s->zoneCount++] = -1;
}
/* What stands over this column of the base. */
static void bring(Stage *s, const Stage *base, int from, int x, int clay, int foes) {
    int i;
    for (i = 0; i < base->objectCount; i++) {
        StageObject o = base->objects[i];
        int by = (x - from) * 16;
        if (o.x / 16 != from || o.x < 0 || !course_thing(&o)) continue;
        if ((o.type == CLAY && !clay) || ((o.layer & 15) == 3 && !foes) || s->objectCount >= MAP_THINGS) continue;
        o.x = (short)(o.x + by); o.l = (short)(o.l + by); o.r = (short)(o.r + by);
        s->from[s->objectCount] = -1;
        s->objects[s->objectCount++] = o;
    }
    for (i = 0; i < base->zoneCount; i++) if (base->zones[i].l / 16 == from) add_zone(s, base->zones[i], x - from);
}

int course_height(const char *id, int part) {
    Stage *base = map_base(id, part);
    int h = base ? base->header.height : MAP_LOW;
    stage_close(base);
    return h;
}
/* From here on it is as on the disc: the exit, and the road that he runs out on. */
static int last_part(const Stage *base) {
    int i, end = base->header.width - 1;
    for (i = 0; i < base->zoneCount; i++) if (base->zones[i].kind == LEAVE || base->zones[i].kind == LEAVE_QS) end = base->zones[i].l / 16 - SCREEN;
    return end < 1 ? 1 : end;
}

/* `old` up to the column `keep`, if there is one, and a new way from there on. */
Stage *course_generate(const MapRecipe *r, const Stage *old, int keep) {
    Stage *base = map_base(r->base, r->part), *s = NULL;
    static short road[MAP_WIDE + 1];
    U32 *sum;
    int i, x, y, n, end, first = 0, at = 0, ok = 0, tries, clay = 1, foes = 1;
    if (!base) return NULL;
    n = base->header.width;
    sum = malloc(sizeof(U32) * (size_t)n);
    for (i = 0; i < n; i++) sum[i] = column(base, i);
    end = last_part(base);
    s_seed = (U32)r->seed * 2654435761u + 7;
    if (old && keep > 0 && course_map(old) && !strcmp(old->map.base, r->base) && old->map.part == r->part && old->header.height == base->header.height) {
        /* Where is that column on the disc? One that is followed by the same ones, if there is a choice. */
        int best = -1, bestLong = 0;
        if (keep > old->header.width - 1) keep = old->header.width - 1;
        for (first = keep; first > 0 && best < 0; first--) {
            U32 here = column(old, first);
            for (i = 0; i < end; i++) if (sum[i] == here && has_road(base, i)) {
                for (x = 1; x < 30 && x <= first && x <= i && column(old, first - x) == sum[i - x]; x++) { }
                if (x > bestLong) { bestLong = x; best = i; }
            }
            if (best >= 0) break;
        }
        at = best < 0 ? 0 : best;
        if (best < 0) first = 0;
    }
    for (tries = 0; tries < 60 && !ok; tries++) {      /* a little less far back each time, if the rest does not come out even */
        ok = walk(base, sum, end, r, first, at, road);
        if (ok || !first) break;
        first--;
        for (i = 0; i < n && sum[i] != column(old, first); i++) { }
        if (i == n) { first = 0; i = 0; }
        at = i;
    }
    s = ok ? map_new(r->base, r->part, ok, base->header.height) : NULL;
    if (!s) { free(sum); stage_close(base); return NULL; }
    for (i = 0; i < s->layerCount; i++) if (s->map.ground[i]) {
        const StageLayer *to = &s->layers[i], *l = &base->layers[s->map.layerOf[i]];
        for (x = 0; x < s->header.width; x++) for (y = 0; y < s->header.height; y++) {
            int from = road[x] - l->l, cell = 0;
            if (x < first) cell = i < old->layerCount && old->layers[i].r == old->header.width ? old->cells[i][y * old->layers[i].r + x] : 0;
            else if (from >= 0 && from < l->r && y >= l->t && y < l->t + l->b) cell = base->cells[s->map.layerOf[i]][(y - l->t) * l->r + from];
            if ((cell & 0xFFF) <= s->header.bigTiles + s->header.smallTiles) s->cells[i][y * to->r + x] = (U16)cell;
        }
    }
    for (x = 0; x < s->header.width; x++) for (y = 0; y < s->header.height; y++) stage_set_kind(s, x, y, x < first ? stage_kind_at(old, x, y) : stage_kind_at(base, road[x], y));
    s->header.startX = base->header.startX;
    s->header.startY = base->header.startY;
    if (first) {
        s->header.startX = old->header.startX;
        s->header.startY = old->header.startY;
        strcpy(s->map.title, old->map.title);
        strcpy(s->map.author, old->map.author);
        s->map.air = old->map.air;
        for (i = 0; i < old->objectCount; i++) if (old->objects[i].x / 16 < first) {
            StageObject o = old->objects[i];
            s->from[s->objectCount] = -1;
            s->objects[s->objectCount++] = o;
        }
        for (i = 0; i < old->zoneCount; i++) if (old->zones[i].l / 16 < first && old->zones[i].kind != LEAVE) add_zone(s, old->zones[i], 0);
        s->map.pathCount = old->map.pathCount;
        memcpy(s->map.paths, old->map.paths, sizeof(s->map.paths));
    }
    for (x = first; x < s->header.width; x++) {
        if (x == first || road[x] != road[x - 1] + 1 || (x - first) % 30 == 0) { clay = roll(3) < r->treats; foes = roll(3) < r->enemies; }
        bring(s, base, road[x], x, clay, foes);
    }
    path_tidy(s);
    free(sum);
    stage_close(base);
    return s;
}

/* ---- can he do it? ----------------------------------------------------------- */

/* As Soar moves without a hand on left and right: 5 pixels in a step. x, y: pixels. */
enum { SPEED = 5, GRAVITY = 0x5000, LIFT = 0x1200, JUMP = 0x60000, FASTEST = 0x80000, TAPPED = 0x48000, LIFTS = 5, KILLS = 0xB5, PIT = 0x5B };
static int kind_px(const Stage *s, int x, int y) {
    x = (x >> 4) - s->kindsX;
    y = (y >> 4) - s->kindsY;
    return (unsigned)x >= (unsigned)s->kindsW || (unsigned)y >= (unsigned)s->kindsH ? 0 : s->kinds[y * s->kindsW + x];
}
static int road_y(int kind, int x, int y) { return (y | 15) - port_editor_slope(kind, x & 15); }
static int hits(const Stage *s, int x, int y, int first) {
    int k;
    for (k = 0; k < 4; k++) if (kind_px(s, x, y - k * 16) == KILLS) return 1;
    return first && kind_px(s, x, y - 15) == KILLS;
}
/* From the step in which he leaves the road until he is on it again: 1, and where. lifts: 0 = he only falls. f: the part
 * of a pixel in y, which he keeps from before. */
static int flight_from(const Stage *s, int *atX, int *atY, int f, int lifts, int jumps, U8 *exits) {
    int x = *atX, y = *atY, v = jumps ? -JUMP : 0, step, k;
    for (step = 0; step < 400; step++) {
        int lift = jumps && step < lifts;           /* in the steps after the one with the button */
        long long to;
        if (jumps && !lift && step < LIFTS && v < -TAPPED) v = -TAPPED;
        x += SPEED;
        if (hits(s, x, y, 0) || x >= s->header.width * 16) return 0;
        if (lift) v -= LIFT;
        else if ((v += GRAVITY) > FASTEST) v = FASTEST;
        to = ((long long)y << 16) + f + v;
        y = (int)(to >> 16);
        f = (int)(to & 0xFFFF);
        *exits |= (U8)course_exit(s, x, y);
        if (v < 0 && kind_px(s, x, y - 64) == KILLS) return 0;
        if (v <= 0) continue;
        if (y > s->header.height * 16 || kind_px(s, x, y) == PIT) return 0;
        for (k = 0; k < 4; k++) {
            int px = x + (k & 2 ? 12 : 0), py = y - (k & 1 ? 8 : 0), kind = kind_px(s, px, py);
            if (!(k & 1) && kind == KILLS) return 0;
            if (is_road(kind) && y - road_y(kind, px, py) >= 0 && y - road_y(kind, px, py) < 10) {
                *atX = px;
                *atY = road_y(kind, k & 2 ? px + 12 : px, py);  /* the game looks 12 too far there */
                return 1;
            }
        }
    }
    return 0;
}
/* What only works with some parts of a pixel is not counted. */
static int flight(const Stage *s, int *atX, int *atY, int lifts, int jumps, U8 *exits) {
    int k, x[3], y[3];
    U8 seen[3] = { 0, 0, 0 };
    for (k = 0; k < 3; k++) {
        x[k] = *atX;
        y[k] = *atY;
        if (!flight_from(s, &x[k], &y[k], k * 0x7FFF, lifts, jumps, &seen[k])) x[k] = -1;
    }
    *exits |= seen[0] & seen[1] & seen[2];
    if (x[0] < 0 || x[0] != x[1] || x[1] != x[2] || y[0] != y[1] || y[1] != y[2]) return 0;
    *atX = x[0];
    *atY = y[0];
    return 1;
}
int course_exit(const Stage *s, int x, int y) {
    int i;
    for (i = 0; i < s->zoneCount; i++) if (s->zones[i].kind == LEAVE && x >= s->zones[i].l && x < s->zones[i].r && y >= s->zones[i].t && y < s->zones[i].b) return 1;
    return 0;
}
/* Every place on the road that he can be at, tried from the left to the right. 1 = he can come to an exit. farthest: a
 * tile. plan: if it is given, when he jumps on one way to there, in steps from
 * the start, and for how many of them; ends with -1. */
int course_run(const Stage *s, int *farthest, int (*plan)[2], int most) {
    int w = s->header.width * 16, h = s->header.height * 16 + 16, x, y, i, k, got = 0, n = 0, at = 0;
    U32 *from = plan ? calloc((size_t)w * (size_t)h, sizeof(U32)) : NULL;        /* the place before it, and how he left that */
    U8 *on = calloc((size_t)w * (size_t)h / 8 + 1, 1), exits = 0;
    x = s->header.startX * 16 + 35;         /* as far as he comes before he runs */
    y = s->header.startY * 16;
    *farthest = s->header.startX;
    for (; y < h - 16 && !is_road(kind_px(s, x, y)); y++) { }
    if (y < h - 16) { i = road_y(kind_px(s, x, y), x, y) * w + x; if (i >= 0) on[i / 8] |= (U8)(1 << i % 8); }
    for (; x < w && !exits; x++) for (y = 0; y < h && !exits; y++) {
        i = y * w + x;
        if (!(on[i / 8] >> i % 8 & 1)) continue;
        got = x;
        at = i;
        exits |= (U8)course_exit(s, x, y);
        for (k = 0; k < 4; k++) {           /* on along the road; a jump, held for as long as possible, half as long, or not */
            int nx = x, ny = y, there;
            if (k) there = flight(s, &nx, &ny, k == 1 ? LIFTS : k == 2 ? 2 : 0, 1, &exits);
            else {
                int kind;
                nx += SPEED;
                there = !hits(s, nx + 2, ny, 1) && kind_px(s, nx + 2, ny - 64) != KILLS;
                if (there && is_road(kind = kind_px(s, nx, ny - 7))) ny = road_y(kind, nx, ny - 7);
                else if (there && (kind = kind_px(s, nx, ny + 2)) == KILLS) there = 0;
                else if (there && is_road(kind)) ny = road_y(kind, nx, ny + 2);
                else if (there && !kind) {
                    if (is_road(kind = kind_px(s, nx, ny + 16))) ny = road_y(kind, nx, ny + 16);
                    else there = flight(s, &nx, &ny, 0, 0, &exits);
                }
            }
            if (!there || nx >= w || ny < 0 || ny >= h) continue;
            i = ny * w + nx;
            if (from && !(on[i / 8] >> i % 8 & 1)) from[i] = (U32)(y * w + x) << 2 | (U32)k;
            on[i / 8] |= (U8)(1 << i % 8);
        }
    }
    *farthest = got / 16;
    if (from) {
        int steps = 0, all;
        for (k = 0; k < 2; k++) for (all = steps, steps = 0, i = at; from[i]; i = (int)(from[i] >> 2)) {
            int how = from[i] & 3, far = i % w - (int)(from[i] >> 2) % w;
            steps += (far % SPEED ? far - 12 : far) / SPEED;    /* some landings bring him 12 pixels on */
            if (k && how && n + 1 < most) { plan[n][0] = all - steps; plan[n++][1] = how == 1 ? LIFTS + 1 : how == 2 ? 3 : 1; }
        }
        for (i = 0; i < n / 2; i++) { int a = plan[i][0], b = plan[i][1]; plan[i][0] = plan[n - 1 - i][0]; plan[i][1] = plan[n - 1 - i][1]; plan[n - 1 - i][0] = a; plan[n - 1 - i][1] = b; }
        plan[n][0] = -1;
        free(from);
    }
    free(on);
    return exits != 0;
}
