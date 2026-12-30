/* =============================================================================
 * paths.c  --  the ways of what flies, and of platforms that move
 * =============================================================================
 * The game goes from point to point in 8 steps each, and from the last one back to the
 * first, so how far they are apart is how fast it flies. Here a path is a shape with a size and
 * a speed, or a line that was drawn; the points are made when the game needs them.
 * ========================================================================== */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "maps.h"
#include "play_mode.h"
#include "stage.h"

typedef unsigned char U8;
enum { POINTS = 240, FINE = 600, STEPS = 8, REACH = 2000 };

int path_kind(const StageObject *o) {
    int layer = o->layer & 15;
    if (layer == 1) switch (o->type) {
    case 22: case 23: case 24: case 33: case 34: case 102: return PATH_FLIES;
    case 64: return PATH_CAN;
    default: return PATH_NEVER;
    }
    if (layer == 3 && o->type >= PLAY_THING) return PATH_CAN;
    if (layer == 3) return o->type == 7 || o->type == 27 || o->type == 47 || o->type == 15 || o->type == 35 || o->type == 55 ? PATH_FLIES : PATH_CAN;
    return layer == 2 && (o->type <= 26 || (o->type >= 27 && o->type <= 31)) ? PATH_CAN : PATH_NEVER;
}
int thing_wait(const StageObject *o) {
    if ((o->layer & 15) != 1) return 0;
    switch (o->type) {
    case 21: case 45: case 29: case 82: case 83: case 84: case 85: case 86: case 87: return 128;
    case 30: return 76;
    case 81: return 80;
    case 88: case 89: return 256;
    }
    return 0;
}
int path_most(const Stage *s) {
    unsigned size = 0, n = 0;
    const U8 *of = stage_asset(s->mapFile, 503, &size);
    if (of && size >= 4) memcpy(&n, of, 4);
    return n < 500 && 4 + n * 12 <= size ? (int)n : 0;
}
MapPath *path_of(Stage *s, const StageObject *o) {
    int i = o->group - PATH_OWN;
    return s->map.on && path_kind(o) && i >= 0 && i < s->map.pathCount ? &s->map.paths[i] : NULL;
}
static short within(int v, int low, int high) { return (short)(v < low ? low : v > high ? high : v); }
void path_limit(MapPath *p) {
    int i;
    p->shape = within(p->shape, 0, PATH_SHAPES - 1);
    p->w = within(p->w, 0, REACH);
    p->h = within(p->h, 0, REACH);
    p->speed = within(p->speed, 1, 24);
    p->nodes = within(p->nodes, 0, PATH_NODES);
    for (i = 0; i < p->nodes; i++) { p->node[i][0] = within(p->node[i][0], -REACH, REACH); p->node[i][1] = within(p->node[i][1], -REACH, REACH); }
}
MapPath *path_new(Stage *s, StageObject *o, const MapPath *like) {
    MapPath p = { PATH_ACROSS, 96, 48, 4, 0, { { 0 } } };
    if (like) p = *like;
    if (s->map.pathCount == STAGE_PATHS) path_tidy(s);
    if (s->map.pathCount == STAGE_PATHS || !path_kind(o)) return NULL;
    path_limit(&p);
    o->group = PATH_OWN + s->map.pathCount;
    s->map.paths[s->map.pathCount] = p;
    return &s->map.paths[s->map.pathCount++];
}
void path_tidy(Stage *s) {
    static MapPath was[STAGE_PATHS];
    int i, n = s->map.pathCount;
    memcpy(was, s->map.paths, sizeof(was[0]) * (size_t)n);
    s->map.pathCount = 0;
    for (i = 0; i < s->objectCount; i++) {
        StageObject *o = &s->objects[i];
        int k = o->group - PATH_OWN;
        if (!path_kind(o) || k < 0) continue;
        if (k >= n || s->map.pathCount == STAGE_PATHS) { o->group = 0; continue; }
        s->map.paths[s->map.pathCount] = was[k];
        o->group = PATH_OWN + s->map.pathCount++;
    }
}

/* Through four points, from the second to the third. */
static double curve(double a, double b, double c, double d, double t) {
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t * t * t);
}
/* Where it is at t, 0 to 1 for all of it. */
static void place(const MapPath *p, double t, double *x, double *y) {
    const double turn = 6.283185307179586;
    double a = turn * t, w = p->w, h = p->h;
    *x = *y = 0;
    switch (p->shape) {
    case PATH_ACROSS: *x = w * (0.5 - 0.5 * cos(a)); return;
    case PATH_DOWN: *y = h * (0.5 - 0.5 * cos(a)); return;
    case PATH_CIRCLE: *x = w * (0.5 - 0.5 * cos(a)); *y = h * -0.5 * sin(a); return;
    case PATH_EIGHT: *x = w * 0.5 * sin(a); *y = h * 0.5 * sin(2 * a); return;
    case PATH_SWOOP: *x = w * (0.5 - 0.5 * cos(a)); *y = h * 0.5 * (1 - cos(2 * a)); return;       /* down in the middle */
    }
    if (p->nodes < 2) return;
    {
        int ring = p->shape == PATH_RING, n = p->nodes, legs = ring ? n : n - 1, i, k, at[4];
        double way = ring ? t * n : (t < 0.5 ? t : 1 - t) * 2 * legs, part;
        i = (int)way;
        if (i > legs - 1) i = legs - 1;
        part = way - i;
        for (k = 0; k < 4; k++) {
            at[k] = i + k - 1;
            if (ring) at[k] = (at[k] + n) % n;
            else at[k] = at[k] < 0 ? 0 : at[k] > n - 1 ? n - 1 : at[k];
        }
        *x = curve(p->node[at[0]][0], p->node[at[1]][0], p->node[at[2]][0], p->node[at[3]][0], part);
        *y = curve(p->node[at[0]][1], p->node[at[1]][1], p->node[at[2]][1], p->node[at[3]][1], part);
    }
}
int path_points(const MapPath *p, short (*to)[2], int most) {
    static double far[FINE + 1];
    double lx, ly, x, y;
    int i, k, n, drawn = p->shape >= PATH_LINE;
    place(p, 0, &lx, &ly);
    far[0] = 0;
    for (i = 1; i <= FINE; i++) {
        place(p, (double)i / FINE, &x, &y);
        far[i] = far[i - 1] + sqrt((x - lx) * (x - lx) + (y - ly) * (y - ly));
        lx = x;
        ly = y;
    }
    n = (int)(far[FINE] / (p->speed * 0.5 * STEPS) + 0.5);
    if (n > most) n = most;
    if (n > POINTS) n = POINTS;
    if (n < 2) n = 2;
    for (i = k = 0; i < n; i++) {
        double t = (double)i / n;
        if (drawn) {                        /* always as fast; the shapes slow down where they turn */
            while (k < FINE && far[k + 1] < t * far[FINE]) k++;
            t = far[k + 1] > far[k] ? (k + (t * far[FINE] - far[k]) / (far[k + 1] - far[k])) / FINE : (double)k / FINE;
        }
        place(p, t, &x, &y);
        to[i][0] = (short)floor(x + 0.5);
        to[i][1] = (short)floor(y + 0.5);
    }
    /* The game takes one that ends where it began for a ring, and leaves out the last step of it. */
    if (n > 2 && to[n - 1][0] == to[0][0] && to[n - 1][1] == to[0][1]) n--;
    if (to[n - 1][0] == to[0][0] && to[n - 1][1] == to[0][1]) to[n - 1][0]++;
    return n;
}

static const U8 *of_level(const Stage *s, int number, int *count) {
    unsigned size = 0, item[3];
    const U8 *of = stage_asset(s->mapFile, 503, &size);
    if (number < 1 || number > path_most(s)) return NULL;
    memcpy(item, of + 4 + (number - 1) * 12, 12);
    if (item[2] + 6 > size) return NULL;
    *count = of[item[2] + 4] | of[item[2] + 5] << 8;
    return item[2] + 6 + (unsigned)*count * 4 <= size ? of + item[2] + 6 : NULL;
}
int path_seen(const Stage *s, const StageObject *o, short (*to)[2], int most) {
    int i = o->group - PATH_OWN, n = 0;
    const U8 *from;
    if (!path_kind(o)) return 0;
    if (s->map.on && i >= 0 && i < s->map.pathCount) return path_points(&s->map.paths[i], to, most);
    from = of_level(s, o->group, &n);
    if (!from) return 0;
    if (n > most) n = most;
    memcpy(to, from, (size_t)n * 4);
    return n;
}

int path_first_line(const Stage *s) { return path_most(s) + s->map.pathCount + 1; }
void *path_list(const Stage *s, StageObject *things) {
    static short points[STAGE_PATHS][POINTS][2];
    static int counts[STAGE_PATHS];
    unsigned size = 0, had = (unsigned)path_most(s), n = had + (unsigned)s->map.pathCount, lines = canal_map(s) ? CANAL_LINES : 0, line = n, all, at;
    const U8 *of = stage_asset(s->mapFile, 503, &size);
    U8 *list;
    unsigned i, old = had ? size - 4 - had * 12 : 0;
    int k;
    n += lines;
    all = 4 + n * 12 + ((old + 3) & ~3u) + lines * 16;
    for (i = 0; i < (unsigned)s->map.pathCount; i++) {
        counts[i] = path_points(&s->map.paths[i], points[i], POINTS);
        all += 8 + (unsigned)counts[i] * 4;
    }
    list = port_lend(all);
    memcpy(list, &n, 4);
    for (i = 0; i < had; i++) {             /* the list before them is longer now */
        unsigned item[3];
        memcpy(item, of + 4 + i * 12, 12);
        item[2] += (n - had) * 12;
        memcpy(list + 4 + i * 12, item, 12);
    }
    at = 4 + n * 12;
    if (had) memcpy(list + at, of + 4 + had * 12, old);
    at += (old + 3) & ~3u;
    for (i = 0; i < (unsigned)s->map.pathCount; i++) {
        unsigned item[3] = { had + i, 6 + (unsigned)counts[i] * 4, at };
        unsigned short count = (unsigned short)counts[i];
        memcpy(list + 4 + (had + i) * 12, item, 12);
        memcpy(list + at + 4, &count, 2);   /* before it: where a platform's beam ends, 0 = it has none */
        memcpy(list + at + 6, points[i], (size_t)count * 4);
        at += 8 + (unsigned)count * 4;
    }
    for (i = 0; i < lines; i++, at += 16) {
        unsigned item[3] = { line + i, 14, at };
        unsigned short count = 2;
        memcpy(list + 4 + (line + i) * 12, item, 12);
        memcpy(list + at + 4, &count, 2);
        memcpy(list + at + 6, k_canalLines[i], 8);
    }
    for (k = 0; k < s->objectCount; k++) {
        StageObject *o = &things[k];
        int own = o->group - PATH_OWN, p;
        if (!path_kind(o) || o->group <= (int)had) continue;
        if (own < 0 || own >= s->map.pathCount) { o->group = 0; continue; }
        o->group = (int)had + own + 1;
        for (p = 0; p < counts[own]; p++) { /* it is made as soon as any of its way is seen */
            int x = o->x + points[own][p][0], y = o->y + points[own][p][1];
            if (x - 32 < o->l) o->l = within(x - 32, -32000, 32000);
            if (x + 32 > o->r) o->r = within(x + 32, -32000, 32000);
            if (y - 32 < o->t) o->t = within(y - 32, -32000, 32000);
            if (y + 32 > o->b) o->b = within(y + 32, -32000, 32000);
        }
    }
    return list;
}
