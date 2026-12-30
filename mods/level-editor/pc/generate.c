/* =============================================================================
 * generate.c  --  a map out of nothing
 * =============================================================================
 * How far things stand from the floor and how wide a floor they need is as on the disc
 * (measured in all its stages). How far apart they stand comes from the game itself: lab.h has
 * measured what he can do there, and the recipe says how much of that the way may ask for.
 * ========================================================================== */
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "editor.h"
#include "joiner.h"
#include "lab.h"
#include "maps.h"
#include "play_mode.h"
#include "port_runtime.h"
#include "reach.h"
#include "stage.h"

typedef unsigned U32;

enum { EXIT = 42, FLAG = 10, CLAY = 2, BULLETS = 3, LIFE = 9, HALO = 8, SWIRLY = 24, PIT = 0x5B, WALL = 0x65 };

static U32 s_seed;
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return n > 0 ? (int)((s_seed >> 16 & 0x7FFF) * (U32)n >> 15) : 0; }

static int least(int a, int b) { return a < b ? a : b; }
static int most(int a, int b) { return a > b ? a : b; }

static void thing(Stage *s, int layer, int type, int x, int y) {
    StageObject o, probe;
    const ObjectKind *k;
    memset(&probe, 0, sizeof(probe));
    probe.type = (unsigned short)type;
    probe.layer = (unsigned char)layer;
    k = object_kind(&probe);
    if (!k || s->objectCount >= MAP_THINGS || x < 8 || y < 8 || x >= s->header.width * 16 - 8 || y >= s->header.height * 16 - 8) return;
    o = probe;
    o.channel = k->channel;
    o.group = k->group < 0 ? 0 : k->group;
    o.x = (short)x; o.y = (short)y;
    o.l = (short)(x + k->l); o.t = (short)(y + k->t); o.r = (short)(x + k->r); o.b = (short)(y + k->b);
    s->from[s->objectCount] = -1;
    s->objects[s->objectCount++] = o;
}

/* What the level itself has, as it stands there: who walks or shoots on its floors, what there is to take, what one can stand on, what is
 * heard. Of what it has often there are many in the list, so that it comes as often here. */
enum { MODELS = 48 };
typedef struct Model { StageObject o; int above, wide; } Model;     /* so many pixels above a floor that is so wide */
typedef struct Models { Model of[MODELS]; int count, all; } Models;
typedef struct Spot { int l, r, row; } Spot;                /* he stands there; r is the first tile after it */
typedef struct Maker { Stage *s; Joiner *j; const MapRecipe *r; int channel; Models foes, goods, stones, sounds, switched, switches; int moving, sinceSound; int flyers[8], flyerCount, look, sinceFlag, plain; int last[6], lastAt; const Lab *lab; int part; int dir, high, low; unsigned char *room; int movers[12], moverCount, first; Spot spots[400]; int spotCount, stands, far; } Maker;     /* plain: nothing above, and small gaps; part: percent of his jumps */

/* What is a part of the tiles there: fire vents, bubbles, fire balls, and what only looks nice. See fixtures. */
static int fixed(const StageObject *o) {
    int layer = o->layer & 15;
    return layer == 1 ? o->type == 82 || o->type == 85 || o->type == 64 || o->type == 81 : layer == 2 && o->type == 61;
}
static void learn(Models *to, const StageObject *o, int above, int wide) {
    int at = to->count < MODELS ? to->count++ : roll(to->all + 1);      /* each has the same chance to be in it */
    to->all++;
    if (at >= MODELS) return;
    to->of[at].o = *o;
    to->of[at].above = above;
    to->of[at].wide = wide;
}
/* The same thing at another place, with its group (its timing) and all else. */
static int again(Stage *s, const StageObject *like, int x, int y) {
    StageObject o = *like;
    int dx = x - o.x, dy = y - o.y;
    if (s->objectCount >= MAP_THINGS || x < 8 || y < 8 || x >= s->header.width * 16 - 8 || y >= s->header.height * 16 - 8) return 0;
    o.x = (short)x; o.y = (short)y;
    o.l = (short)(o.l + dx); o.r = (short)(o.r + dx); o.t = (short)(o.t + dy); o.b = (short)(o.b + dy);
    if (!map_thing_ok(s, &o)) return 0;
    s->from[s->objectCount] = -1;
    s->objects[s->objectCount++] = o;
    return 1;
}
static int ground_at(const Stage *s, int x, int y) { int k = stage_kind_at(s, x, y); return k > 0 && k != PIT && (k < 0x3C || k == WALL); }
/* Does it go somewhere in the level, and not only bob a little? */
static int goes(const Stage *base, const StageObject *o) {
    static short to[600][2];
    int n;
    for (n = path_seen(base, o, to, 600) - 1; n > 0; n--) if (abs(to[n][0] - to[0][0]) >= 32 || abs(to[n][1] - to[0][1]) >= 32) return 1;
    return 0;
}
/* What the base has: its sprites are there, and it belongs. */
static void look_around(Maker *m, const Stage *base) {
    int i, k;
    for (k = 0; k < base->objectCount; k++) {
        static const unsigned char k_goods[] = { BULLETS, HALO, LIFE, 11, 12, 13, 14, 16, SWIRLY, 26, 41 };
        const StageObject *o = &base->objects[k];
        int layer = o->layer & 15, x = o->x >> 4, y, l, r;
        if (layer == 2 && o->type >= 200) learn(&m->sounds, o, 0, 0);
        else if (layer == 2) { for (i = 0; i < (int)sizeof(k_goods); i++) if (o->type == k_goods[i]) learn(&m->goods, o, 0, 0); }
        else if (layer == 3 && o->type == 5) learn(&m->switches, o, 0, 0);
        else if (layer == 3 && (o->type == 4 || o->type == 24)) learn(&m->switched, o, 0, 0);
        else if (layer == 3 && (o->type == 11 || o->type == 31 || o->type == 51)) { if (!goes(base, o)) learn(&m->stones, o, 0, 0); }
        else if (layer == 1 && path_kind(o) == PATH_NEVER && o->type != 70 && !fixed(o)) {      /* 70 makes others */
            for (y = (o->y >> 4) - 1; y < (o->y >> 4) + 5 && !(ground_at(base, x, y) && !ground_at(base, x, y - 1)); y++) { }
            if (y == (o->y >> 4) + 5) continue;
            for (l = x; x - l < 20 && ground_at(base, l - 1, y); l--) { }
            for (r = x; r - x < 20 && ground_at(base, r + 1, y); r++) { }
            learn(&m->foes, o, y * 16 - o->y, r - l + 1);
        }
    }
    for (k = 0; k < base->objectCount && m->flyerCount < 8; k++) {
        const StageObject *o = &base->objects[k];
        if ((o->layer & 15) != 1 || path_kind(o) != PATH_FLIES) continue;
        for (i = 0; i < m->flyerCount && m->flyers[i] != o->type; i++) { }
        if (i == m->flyerCount) m->flyers[m->flyerCount++] = o->type;
    }
    /* And what goes to and fro there and can carry him. */
    for (k = 0; k < base->objectCount && m->moverCount < 12; k++) {
        const StageObject *o = &base->objects[k];
        int far;
        if ((o->layer & 15) != 3 || path_kind(o) == PATH_NEVER || o->type == 5 || o->type == 4 || o->type == 24) continue;     /* those of a switch are not there without it */
        far = goes(base, o);
        m->moving += far;
        for (i = 0; i < m->moverCount && m->movers[i] != o->type; i++) { }
        if (far && i == m->moverCount) m->movers[m->moverCount++] = o->type;
    }
}
/* Up and down in a gap, or round over a floor; x: the middle, in pixels. */
static void flyer(Maker *m, int x, int y, int over) {
    Stage *s = m->s;
    MapPath p = { PATH_DOWN, 0, 0, 3, 0, { { 0 } } };
    int was = s->objectCount;
    if (!m->flyerCount) return;
    p.speed = (short)(2 + m->r->rough / 2 + roll(2));
    if (over) { p.shape = (short)(roll(2) ? PATH_ACROSS : PATH_SWOOP); p.w = (short)(96 + roll(64)); p.h = 40; x -= p.w / 2; }
    else p.h = (short)(64 + roll(48));
    y -= p.h;
    if (y < 48 || x < 48 || x + p.w > s->header.width * 16 - 48) return;
    thing(s, 1, m->flyers[roll(m->flyerCount)], x, y);
    if (s->objectCount > was) path_new(s, &s->objects[was], &p);
}
static void enemy(Maker *m, int x, int row, int width) {
    const Model *can[MODELS], *o;
    int i, n = 0;
    for (i = 0; i < m->foes.count; i++) if (least(m->foes.of[i].wide, 13) <= width + 1) can[n++] = &m->foes.of[i];
    if (!n) return;
    o = can[roll(n)];
    x += width / 2 + (width > 5 ? roll(width / 3) : 0);
    if (stage_kind_at(m->s, x, row) && stage_kind_at(m->s, x - 1, row) && stage_kind_at(m->s, x + 1, row)) again(m->s, &o->o, x * 16 + 8, row * 16 - o->above);
}
/* How far the next floor can be, that many tiles higher. Without a lab nothing is known, so it is a step. */
static int jump_of(const Maker *m, int up, int part) { int gap = m->lab ? reach_gap(m->lab, up, part) : 2; return gap < 2 ? 2 : gap; }
static int rise_of(const Maker *m, int part) { return m->lab ? reach_rise(m->lab, part) : 1; }
/* So many pixels above a floor, or as far up as he gets where he jumps less. */
static int hang(const Maker *m, int above) {
    int i, top = 0;
    for (i = 0; m->lab && i < m->lab->run.count; i++) if (-m->lab->run.y[i] > top) top = -m->lab->run.y[i];
    return m->lab && above > top - 4 ? top - 4 : above;
}
/* n of them, over a floor or a gap; high: the middle stands higher, in pixels. */
static void clay(Maker *m, int x, int row, int width, int high) {
    int n = width * 16 / 24, i;
    high = hang(m, 40 + high) - 40;
    if (high < 0) high = 0;
    for (i = 0; i < n; i++) {
        double t = n > 1 ? (double)i / (n - 1) * 2 - 1 : 0;
        thing(m->s, 2, CLAY, x * 16 + 12 + i * 24, row * 16 - 40 - (int)(high * (1 - t * t)));
    }
}
static void treat(Maker *m, int x, int row) {
    if (m->goods.count) again(m->s, &m->goods.of[roll(m->goods.count)].o, x * 16 + 8, row * 16 - hang(m, 48));
    else thing(m->s, 2, BULLETS, x * 16 + 8, row * 16 - hang(m, 48));
}
enum { TRIES = 24, FINE = 40, ANY = 99, HEAD = 4 };        /* HEAD: rows that he needs above a floor, with one to spare */
static int floor_near(const Stage *s, int x0, int x1, int y0, int y1) {
    int x, y;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) if (stage_kind_at(s, x, y)) return 1;
    return 0;
}
/* One that fits: not cut off, not into what is there, and at most so deep. Some levels have only thick slabs, some only wide
 * pieces, so it is the best of a few. */
/* Something of this level that carries him, on a way of its own. */
static const LabThing *carrier(const Maker *m) {
    static LabThing own;
    const LabThing *can[LAB_THINGS];
    int i, n = 0;
    for (i = 0; m->lab && i < m->moverCount; i++) {
        const LabThing *t = lab_thing(m->lab, 3, m->movers[i]);
        if (t && t->how == LAB_CARRIES_HIM) can[n++] = t;
    }
    if (!n) return NULL;
    own = *can[roll(n)];
    /* It has gone off below him while he was tried on it, so where it was is not known that well: what is sure is about its place. */
    if (own.l > 0) { own.l = 0; own.r = 16; }
    return &own;
}
/* One that goes to and fro over a gap that is too wide to jump; returns how wide the gap is, 0 = nothing here can do that.
 * x: where the gap begins, seen from where he comes. */
static int taken(const Maker *m, int x0, int x1, int y0, int y1);
static void take(Maker *m, int x0, int x1, int y0, int y1);
static int ferry(Maker *m, int x, int row, int dir) {
    const LabThing *t = carrier(m);
    int hop = jump_of(m, 0, m->part * 3 / 4), n = 1 + (roll(3) == 0) + (roll(6) == 0), i, size, was = m->s->objectCount, paths = m->s->map.pathCount, at[3], way[3], wide = hop, high = 0;
    if (!t) return 0;
    size = (t->r - t->l + 15) / 16;
    for (i = 0; i < n; i++) { at[i] = wide; way[i] = 5 + roll(5 + m->r->sparse); wide += size + way[i] + hop; }
    if (dir < 0) x -= wide;
    if (roll(3) == 0 && row - 6 > m->high) high = 4 + roll(3);          /* round, and up to here above and below */
    if (x < 14 || x + wide > m->r->width - 14 || row + high + 1 > m->low || taken(m, x + 1, x + wide - 2, row - high - HEAD - 1, row + high + 2)) return 0;
    for (i = 0; i < n; i++) {
        MapPath p = { PATH_ACROSS, 0, 0, 2, 0, { { 0 } } };
        int o = m->s->objectCount;
        p.w = (short)(way[i] * 16);
        if (high) { p.shape = PATH_CIRCLE; p.h = (short)(high * 32); }
        thing(m->s, 3, t->type, (x + at[i]) * 16 - t->l, row * 16 - t->y - 2);
        if (m->s->objectCount == o || !path_new(m->s, &m->s->objects[o], &p)) { m->s->objectCount = was; m->s->map.pathCount = paths; return 0; }
    }
    if (high) take(m, x + 1, x + wide - 2, row - high - HEAD, row + high + 1);
    return wide;
}
/* Something that hovers in the middle of a gap that is too wide to jump, and that he bounces off: a second jump in
 * the air. It goes away with that, as in the game, but so does he if he misses. Returns the width, 0 = not with this one. */
int map_bounce_gap(Stage *s, const Lab *lab, const LabThing *t, int x, int row, int part, int dir) {
    MapPath p = { PATH_ACROSS, 1, 0, 1, 0, { { 0 } } };
    int i, hop = reach_gap(lab, 0, part), far = 0, was = s->objectCount, wide;
    for (i = 0; i < t->up[0].count && t->up[0].y[i] <= 0; i++) if (abs(t->up[0].x[i]) > far) far = abs(t->up[0].x[i]);
    wide = hop + far * part / 100 / 16;
    if (wide <= reach_gap(lab, 0, 100) || (dir > 0 ? x + wide > s->header.width - 14 : x - wide < 14)) return 0;
    thing(s, 1, t->type, (x + dir * hop) * 16 - (t->l + t->r) / 2, row * 16 - t->y + 4);
    if (s->objectCount == was) return 0;
    if (!path_new(s, &s->objects[was], &p)) { s->objectCount = was; return 0; }
    return wide;
}
static int stepping(Maker *m, int x, int row, int dir) {
    const LabThing *can[8], *t;
    int i, n = 0;
    for (i = 0; m->lab && i < m->flyerCount; i++) if ((t = lab_thing(m->lab, 1, m->flyers[i])) && t->how == LAB_BOUNCES_HIM) can[n++] = t;
    return n ? map_bounce_gap(m->s, m->lab, can[roll(n)], x, row, m->part, dir) : 0;
}
/* Each kind that it looks at is put together once for all tries: that is what takes the time. */
enum { KINDS = 40, WANTS = 72 };
typedef struct Kind { Platform p; int solid, seen; } Kind;
static Kind *s_kinds[WANTS][KINDS];
static char s_kindsOf[5];            /* those of map_far */
static int s_kindsPart;
static void forget_kinds(void) {
    int i, k;
    for (i = 0; i < WANTS; i++) for (k = 0; k < KINDS; k++) { free(s_kinds[i][k]); s_kinds[i][k] = NULL; }
    s_kindsOf[0] = 0;
}
static int look_of(const Maker *m, int k) { return ((m->first * 31 + k) & 0xFFFFFF) | JOIN_NEAT | JOIN_ENDS; }
static const Kind *kind_of(Maker *m, int want, int k) {
    Kind **at = &s_kinds[want][k];
    if (*at || !(*at = malloc(sizeof(Kind)))) return *at;
    joiner_make(m->j, want, look_of(m, k), &(*at)->p);
    joiner_depth(m->j, &(*at)->p, &(*at)->solid, &(*at)->seen);
    return *at;
}
typedef struct Pick { int width, look, clash, solid, seen, got, piece, sliced, before, after, stump, which; } Pick;
static Pick pick(Maker *m, int width, int x, int row, int solid, int seen) {     /* x -1 = never mind what is there; with dir -1 it ends there */
    Pick best = { 0 };
    int tries, least = 1 << 30, want = width;
    if (want < 2) want = 2;
    if (want >= WANTS) want = WANTS - 1;
    for (tries = 0; tries < TRIES && least > FINE; tries++) {
        int which = m->look++ % (m->far ? 12 : KINDS), bad, k, again = 0;
        Pick n = { want, look_of(m, which), 0, 0, 0, 0, 0, 0, 0, 0, 0, which };
        const Kind *of = kind_of(m, want, which);
        Platform p;
        if (!of) break;
        p = of->p;
        n.solid = of->solid;
        n.seen = of->seen;
        n.before = p.before;
        n.after = p.count - p.before - p.width;
        n.stump = p.stump;
        n.got = p.width;
        n.sliced = p.sliced;
        if (x >= 0) n.clash = joiner_clash(m->j, &p, m->s, m->dir < 0 ? x - p.width : x, row);
        bad = (n.solid > solid) * 100000 + (n.seen > seen) * 2000 + n.clash * 1000 + p.sliced * 80 + (x < 0 ? (p.count - p.width) * 60 : 0) + p.cut * 4000 + (p.stump > 16 && !m->stands ? 6000 : 0) + p.torn * 20 + p.worst * 2 + (n.got > width + 6 ? (n.got - width - 6) * 30 : 0);
        /* Rather something else than one of the last few, but not at any price. */
        n.piece = p.strip[p.before + p.width / 2];
        for (k = 0; k < 6; k++) again += abs(m->last[k] - n.piece) < 5 ? 1 + (k == (m->lastAt + 5) % 6) : 0;
        bad += again * 350;
        if (bad < least) { least = bad; best = n; }
        if (n.got > width + 6 && want > 4 && !m->far) want--;
    }
    return best;
}
static void used(Maker *m, const Pick *p) { m->last[m->lastAt++ % 6] = p->piece; }
static int put(Maker *m, const Pick *p, int x, int row) {
    if (m->far) {                           /* never next to another, and put together already */
        const struct MapPlatform n = { (short)x, (short)row, (short)p->width, (short)p->got, p->look };
        const Kind *k = kind_of(m, p->width, p->which);
        if (k && m->s->map.platformCount < STAGE_PLATFORMS) { joiner_put(m->j, &k->p, m->s, x, row); m->s->map.platforms[m->s->map.platformCount++] = n; }
    } else platform_add(m->s, m->j, x, row, p->width, p->look);
    used(m, p);
    return p->got;
}

/* Over a floor, as near to x as there is one. */
static void on_floor(Maker *m, int layer, int type, int x, int row, int above) {
    int d;
    for (d = 0; d < 40; d = d > 0 ? -d : 1 - d) if (x + d > 1 && x + d < m->r->width - 2 && stage_kind_at(m->s, x + d, row)) { thing(m->s, layer, type, (x + d) * 16 + 8, row * 16 - above); return; }
}

/* ---- the way ------------------------------------------------------------------------------------------------------
 * The stages of the disc are made of stretches: along; up or down between two sides, now to the left and now to the right;
 * a chain of platforms that go up and down, from one height to the next; a second way above that comes down again further on;
 * and small ones aside with something on them. Which of these follow each other depends on where the way is to go. */

/* What moves needs its room, and nothing is built into it. */
static int taken(const Maker *m, int x0, int x1, int y0, int y1) {
    int x, y, w = m->r->width;
    for (y = most(y0, 0); y <= y1 && y < m->r->height; y++) for (x = most(x0, 0); x <= x1 && x < w; x++) if (m->room[y * w + x]) return 1;
    return floor_near(m->s, x0, x1, y0, y1);
}
static void room(Maker *m, int x0, int x1, int y0, int y1, int is) {
    int x, y, w = m->r->width;
    for (y = most(y0, 0); y <= y1 && y < m->r->height; y++) for (x = most(x0, 0); x <= x1 && x < w; x++) m->room[y * w + x] = (unsigned char)is;
}
static void take(Maker *m, int x0, int x1, int y0, int y1) { room(m, x0, x1, y0, y1, 1); }
static int roomy(const Maker *m, int x0, int x1, int y0, int y1) {      /* does something move there? */
    int x, y, w = m->r->width;
    for (y = most(y0, 0); y <= y1 && y < m->r->height; y++) for (x = most(x0, 0); x <= x1 && x < w; x++) if (m->room[y * w + x]) return 1;
    return 0;
}
/* The next one, that far beside this one and so much higher, between two sides. deep: so many of its rows may be solid. 0 = it does not fit. */
static int place(Maker *m, Spot *at, int dir, int gap, int up, int want, int deep, int lo, int hi) {
    int near = dir > 0 ? at->r + gap : at->l - gap, row = at->row - up, l;
    Pick p;
    if (row < m->high || row > m->low) return 0;
    lo = most(lo, 3);
    hi = least(hi, m->r->width - 3);
    if (m->far && want > hi - near) return 0;       /* only the widths that there are */
    want = least(want, dir > 0 ? hi - near : near - lo);
    if (want < 3) return 0;
    m->dir = dir;
    p = pick(m, want, near, row, deep, want > 9 || roll(4) == 0 ? ANY : 4);      /* most of the small ones are slim */
    m->dir = 1;
    l = dir > 0 ? near : near - p.got;
    if (p.clash || p.solid > deep || l < lo || l + p.got > hi || roomy(m, l - p.before, l + p.got + p.after - 1, row - 1, row + 2) || taken(m, l - 1, l + p.got, row - HEAD - 1, row + least(p.solid, 12) + HEAD - 2)) return 0;
    put(m, &p, l, row);
    m->sinceFlag += p.got + abs(up) * 2;
    at->l = l; at->r = l + p.got; at->row = row;
    if (m->spotCount < (int)(sizeof(m->spots) / sizeof(m->spots[0]))) m->spots[m->spotCount++] = *at;
    return 1;
}
/* So many rows up with one jump: that needs no skill, so nearly all of it. */
static int climb_of(const Maker *m) { return most(1, rise_of(m, most(m->part, 90))); }
/* One that he gets to with a jump; if it does not fit so, another one. */
static int step(Maker *m, Spot *at, int dir, int up, int want, int deep, int lo, int hi) {
    int t, gap, top = climb_of(m);
    if (up > top) up = top;
    for (t = 0; t < 7; t++) {
        int now = t < 3 ? up : up > 1 ? up - 1 : up < -1 ? up - (t - 2) : up + (t & 1);
        gap = jump_of(m, now, m->part);
        gap -= roll(gap - (m->r->sparse ? (gap + 1) / 2 : 2) + 1);      /* most are not as far as they could be */
        if (now < -2) gap = least(gap, 5 + m->r->sparse);               /* he is to see where he falls to */
        if (m->plain) gap = 2 + t / 3;
        if (place(m, at, dir, gap, now, t < 4 ? want : most(4, want / 2), deep, lo, hi)) return 1;
    }
    return 0;
}
static void furnish(Maker *m, const Spot *at) {
    const MapRecipe *r = m->r;
    int width = at->r - at->l;
    if (m->sounds.count && ++m->sinceSound > 5) { again(m->s, &m->sounds.of[roll(m->sounds.count)].o, (at->l + width / 2) * 16, at->row * 16 - 64); m->sinceSound = 0; }
    if (m->sinceFlag > 90 && width >= 5) { thing(m->s, 2, FLAG, (at->l + 2) * 16 + 8, at->row * 16 - 16); m->sinceFlag = 0; }
    else if (roll(4) < r->enemies) enemy(m, at->l, at->row, width);
    if (roll(4) < r->treats && width >= 4) clay(m, at->l + 1, at->row, width > 12 ? 10 : width - 2, roll(2) * 24);
}
/* Above it, within one jump. */
static void upstairs(Maker *m, const Spot *at) {
    int width = at->r - at->l, stand = m->lab ? (m->lab->body + 15) / 16 : HEAD, up = least(rise_of(m, 100), 5);
    int x = at->l + 1 + roll(width - 7), row = at->row - up;
    Pick q;
    if (up < stand || row <= m->high - 4 || taken(m, x - 2, x + 9, row - 6, row + 2)) return;
    m->stands = 1;                          /* one with a trunk may be: it has the floor below it to stand on */
    q = pick(m, 4 + roll(4), x, row, up - stand + 1, up);
    m->stands = 0;
    if (q.stump > 16) {
        if (q.seen < stand || q.seen > up) return;
        row = at->row - q.seen;             /* down to the floor, and not into the air above it */
        q.clash = joiner_clash(m->j, &kind_of(m, q.width, q.which)->p, m->s, x, row);
    }
    if (q.solid > up - stand + 1 || q.clash) return;
    put(m, &q, x, row);
    if (roll(4) < m->r->treats + 1) treat(m, x + q.got / 2, row);
    if (roll(4) < m->r->treats) clay(m, x, row, q.got, 0);
}
/* One of the level's own that hang still: those with a clock blow up a little after he steps on them, and come back. */
static int stone(Maker *m, Spot *at, int dir, int up, int lo, int hi) {
    const Model *o = m->stones.count ? &m->stones.of[roll(m->stones.count)] : NULL;
    const LabThing *t = o && m->lab ? lab_thing(m->lab, 3, o->o.type) : NULL;
    int row, l, r, gap;
    if (!t || t->how != LAB_CARRIES_HIM) return 0;
    up = least(up, climb_of(m));
    row = at->row - up;
    gap = jump_of(m, up, m->part * 3 / 4);
    gap -= roll(gap - 1);
    l = dir > 0 ? at->r + gap : at->l - gap - (t->r - t->l + 15) / 16;
    r = l + (t->r - t->l + 15) / 16;
    if (row < m->high || row > m->low || l < most(lo, 3) || r > least(hi, m->r->width - 3) || taken(m, l - 1, r, row - HEAD - 1, row + HEAD - 1)) return 0;
    if (!again(m->s, &o->o, l * 16 - t->l, row * 16 - t->y)) return 0;
    take(m, l, r - 1, row, row);
    m->sinceFlag += 5;
    at->l = l; at->r = r; at->row = row;
    return 1;
}
/* As often as in the level: the more of them it has, the more here. In percent. how: 0 = none, 1 = few, 2 = as there, 3 = many. */
static int often(int count, int top, int how) { return !count || !how ? 0 : least(how == 1 ? (12 + count * 2) / 3 : how == 2 ? 12 + count * 2 : 100, how == 1 ? top / 3 : how == 2 ? top : least(top * 2, 90)); }
/* A few of them over a gap, and a floor behind it. */
static int stones(Maker *m, Spot *at, int dir) {
    Spot was = *at;
    int things = m->s->objectCount, n = 1 + roll(3), i;
    for (i = 0; i < n && stone(m, at, dir, roll(3) - 1, 3, m->r->width - 3); i++) { }
    if (i && step(m, at, dir, 0, 6 + roll(6), ANY, 3, m->r->width - 3)) return 1;
    m->s->objectCount = things;
    *at = was;
    return 0;
}
/* A switch to step on, and what then is there for a few seconds. They find each other by their channel. */
static int by_switch(Maker *m, Spot *at, int dir) {
    const Model *press = m->switches.count ? &m->switches.of[roll(m->switches.count)] : NULL, *o = m->switched.count ? &m->switched.of[roll(m->switched.count)] : NULL;
    const LabThing *a = press && o && m->lab ? lab_thing(m->lab, 3, press->o.type) : NULL, *b = a ? lab_thing(m->lab, 3, o->o.type) : NULL;
    Spot was = *at;
    int things = m->s->objectCount, paths = m->s->map.pathCount, hop, wa, wb, wide, x, i, n = 1 + roll(2), row = at->row;
    StageObject like;
    if (!b || a->how != LAB_CARRIES_HIM || b->how != LAB_CARRIES_HIM) return 0;
    hop = most(2, jump_of(m, 0, m->part * 3 / 4));
    wa = (a->r - a->l + 15) / 16; wb = (b->r - b->l + 15) / 16;
    wide = hop + wa + n * (hop + wb + 2) + hop;
    x = dir > 0 ? at->r : at->l - wide;
    if (x < 14 || x + wide > m->r->width - 14 || taken(m, x + 1, x + wide - 2, row - HEAD - 1, row + 2)) return 0;
    if (!again(m->s, &press->o, (dir > 0 ? x + hop : x + wide - hop - wa) * 16 - a->l, row * 16 - a->y)) return 0;
    like = o->o;
    like.channel = m->s->objects[things].channel = (unsigned char)(1 + m->channel++ % 30);
    for (i = 0; i < n; i++) {
        MapPath p = { PATH_ACROSS, 32, 0, 1, 0, { { 0 } } };
        int from = hop + wa + hop + i * (hop + wb + 2), was_ = m->s->objectCount;
        if (!again(m->s, &like, (dir > 0 ? x + from : x + wide - from - wb - 2) * 16 - b->l, row * 16 - b->y) || !path_new(m->s, &m->s->objects[was_], &p)) { i = 99; break; }
    }
    if (i == n && place(m, at, dir, wide, 0, 8 + roll(6), ANY, 3, m->r->width - 3)) { take(m, x, x + wide - 1, row - HEAD, row + 1); return 1; }
    m->s->objectCount = things;
    m->s->map.pathCount = paths;
    *at = was;
    return 0;
}
/* Along, as far as `to`, and slowly to that row. */
static int along(Maker *m, Spot *at, int dir, int to, int target) {
    const MapRecipe *r = m->r;
    static const int k_wide[4] = { 18, 15, 11, 7 };
    int lo = 3, hi = r->width - 3, any = 0;
    while (dir > 0 ? at->r < to : at->l > to) {
        Spot was = *at;
        int spread = 1 + r->rough + r->sparse / 2, off = at->row - target, up = m->plain ? roll(3) - 1 : roll(2 * spread + 1) - spread, wide = 0;
        int things = m->s->objectCount, paths = m->s->map.pathCount;
        if (off > 1 && up < 1) up++;
        if (off < -1 && up > -1) up--;
        if (at->row - up < m->high || at->row - up > m->low) up = -up;
        /* Now and then further than he can jump: then something takes him there, or he bounces off it. */
        if (!m->plain && any && roll(100) < often(m->stones.all, 30, m->r->tricks) && stones(m, at, dir)) { furnish(m, at); continue; }
        if (!m->plain && any && roll(100) < often(m->switched.all, 30, m->r->tricks) && by_switch(m, at, dir)) { furnish(m, at); continue; }
        if (!m->plain && any && roll(100) < often(m->moving, 35, m->r->movers)) wide = ferry(m, dir > 0 ? at->r : at->l, at->row, dir);
        if (!m->plain && any && !wide && roll(8) < r->sparse) wide = stepping(m, dir > 0 ? at->r : at->l, at->row, dir);
        if (wide) {
            int from = dir > 0 ? was.r : was.l - wide, tries = 0, there = 0;
            take(m, from + 1, from + wide - 2, was.row - 4, was.row + 1);       /* also for what hangs out at the sides of the next one */
            while (!there && tries++ < 4) there = place(m, at, dir, wide, 0, 8 + roll(6), ANY, lo, hi);
            if (there) take(m, from, from + wide - 1, was.row - 6, was.row + 1);
            else { room(m, from + 1, from + wide - 2, was.row - 4, was.row + 1, 0); m->s->objectCount = things; m->s->map.pathCount = paths; wide = 0; }
        }
        if (!wide) {
            int gapL, gapW;
            if (!step(m, at, dir, up, 5 + roll(k_wide[r->rough]), ANY, lo, hi) && !step(m, at, dir, -up, 6, ANY, lo, hi)) return 0;
            gapL = dir > 0 ? was.r : at->r; gapW = dir > 0 ? at->l - was.r : was.l - at->r;
            if (roll(4) < r->treats) clay(m, gapL - 1, least(at->row, was.row), gapW + 2, 40);
            if (any && gapW >= 3 && roll(8) < r->enemies) flyer(m, gapL * 16 + gapW * 8, was.row * 16 + 16, 0);
            else if (any && at->r - at->l >= 10 && roll(8) < r->enemies) flyer(m, (at->l + at->r) * 8, at->row * 16 - 80, 1);
        }
        furnish(m, at);
        if (!m->plain && at->r - at->l >= 9 && roll(4) < 1 + r->rough) upstairs(m, at);
        any = 1;
    }
    return 1;
}
/* A small one aside, with something on it, and he has to go back. */
static void aside(Maker *m, const Spot *from, int dir) {
    Spot at = *from;
    int n = 1 + roll(3), i;
    for (i = 0; i < n; i++) if (!step(m, &at, dir, roll(3) - 1, 3 + roll(3), 4, 3, m->r->width - 3)) break;
    if (i) treat(m, (at.l + at.r) / 2, at.row);
}
/* Up or down to that row between two sides: to the one, then to the other. */
static int zigzag(Maker *m, Spot *at, int *dir, int target, int lo, int hi) {
    int guard, small = 0, up = target < at->row, top = most(2, climb_of(m));
    for (guard = 0; guard < 90 && (up ? at->row > target + 1 : at->row < target - 1); guard++) {
        int by = up ? most(2, top - roll(2)) : -(4 + roll(4)), want = 4 + roll(m->r->rough < 2 ? 7 : 4), deep = guard & 1 ? 4 : 8;
        if (up && by > at->row - target) by = most(1, at->row - target);
        if (!up && -by > target - at->row) by = at->row - target;
        if (roll(7) == 0) *dir = -*dir;
        if (!m->plain && small < 3 && roll(100) < often(m->stones.all, 50, m->r->tricks) && stone(m, at, *dir, by, lo, hi)) { small++; continue; }
        small = 0;
        if (!step(m, at, *dir, by, want, deep, lo, hi)) {
            Spot side = *at;
            int out = *dir;
            *dir = -*dir;
            if (!step(m, at, *dir, by, want, deep, lo, hi) && !step(m, at, *dir, by, want, deep, lo - 12 < 3 ? 3 : lo - 12, least(hi + 12, m->r->width - 3))
                && !step(m, at, out, by, 4, deep, 3, m->r->width - 3)) return 0;
            if (!m->plain && roll(4) < m->r->treats) aside(m, &side, out);
        }
        furnish(m, at);
    }
    return 1;
}
/* Platforms that go up and down, each a little further: from the end of one way he gets on the next. Two columns of them. */
static int lifts(Maker *m, Spot *at, int dir, int target) {
    const LabThing *t = carrier(m);
    Stage *s = m->s;
    int up = target < at->row, rows = abs(target - at->row), n = most(1, (rows + 5) / 9), each, i, wide, hop, first, end, things = s->objectCount, paths = s->map.pathCount;
    MapPath p = { PATH_DOWN, 0, 0, 2, 0, { { 0 } } };
    Spot last;
    if (!t || rows < 6) return 0;
    if (n > 1 && n & 1) n++;                                /* the last one is in the further column */
    if (n > 6) n = 6;
    each = most(5, (rows + n - 1) / n);
    if (each > 14) return 0;
    wide = (t->r - t->l + 15) / 16;
    hop = most(2, least(4, jump_of(m, 1, m->part * 3 / 4)));
    first = dir > 0 ? at->r + hop : at->l - hop - wide;
    end = first + (n > 1 ? dir * (wide + hop) : 0);
    if (least(first, end) < 8 || most(first, end) + wide > m->r->width - 14) return 0;
    for (i = 0; i < n; i++) {
        int x = i & 1 ? end : first, top = up ? at->row + 1 - i * (each - 1) - each : at->row + i * (each - 1), was = s->objectCount;
        if (top < m->high || top + each > m->low + 1 || taken(m, x - 1, x + wide, top - HEAD - (i < 2 ? 0 : -2), top + each + 1)) break;
        thing(s, 3, t->type, x * 16 - t->l, top * 16 - t->y - 2);
        p.h = (short)(each * 16);
        if (s->objectCount == was || !path_new(s, &s->objects[was], &p)) break;
        last.l = x; last.r = x + wide; last.row = up ? top : top + each;
    }
    if (i == n) {
        for (i = 0; i < n; i++) take(m, (i & 1 ? end : first) - 1, (i & 1 ? end : first) + wide, last.row - (up ? HEAD : 0) - (up ? 0 : rows + HEAD), up ? at->row + 2 : last.row + 1);
        if (step(m, &last, dir, 0, 6 + roll(6), ANY, 3, m->r->width - 3)) {
            if (roll(4) < m->r->treats) for (i = 1; i <= 4; i++) thing(s, 2, CLAY, (up ? end : first) * 16 + wide * 8, (least(at->row, last.row) + abs(at->row - last.row) * i / 5) * 16);
            *at = last;
            furnish(m, at);
            return 1;
        }
    }
    s->objectCount = things;
    s->map.pathCount = paths;
    return 0;
}
/* To another height, near there. */
static int rise_or_fall(Maker *m, Spot *at, int *dir, int target, int lo, int hi) {
    if (!m->plain && roll(100) < often(m->moving, target < at->row ? 75 : 45, m->r->movers) && lifts(m, at, *dir, target)) return 1;
    return zigzag(m, at, dir, target, lo, hi);
}
/* A second way above this one. Its end is over the first one, so he comes down again. */
static void second(Maker *m, const Spot *at, int to) {
    Spot high = *at;
    int dir = -1, target = at->row - 11 - roll(4);
    if (target < m->high || m->plain) return;
    if (zigzag(m, &high, &dir, target, most(3, at->l - 14), at->r + 6) && high.row < at->row - 7) {
        along(m, &high, 1, to - 12, target);
        treat(m, (high.l + high.r) / 2, high.row);
    }
}
/* Areas that the voice calls secret (zones 50 to 59): some steps away from the way, where one does not see them from it, with more to take. */
static void secrets(Maker *m) {
    static const int k_many[4] = { 0, 1, 2, 4 };
    Stage *s = m->s;
    int want = k_many[m->r->secrets & 3], have = 0, tries, main = m->spotCount, i, n, dir, bend;
    for (tries = 0; tries < 100 && have < want && main > 1; tries++) {
        int before = s->map.platformCount, spots = m->spotCount, far = tries < 60 ? 15 : 9, hidden = 0;
        Spot at = m->spots[1 + roll(main - 1)];
        StageZone z = { 0, 0, 0, 0, 50, 0 };
        dir = roll(2) ? 1 : -1;
        bend = roll(2) ? 1 : -1;            /* up or down, never further than he can jump back */
        for (n = 0; n < 8 && !hidden; n++) {
            if (!step(m, &at, dir, bend * (1 + roll(climb_of(m))), 3 + roll(4), 6, 3, m->r->width - 3)) {
                dir = -dir;
                if (!step(m, &at, dir, bend * climb_of(m), 3 + roll(4), 6, 3, m->r->width - 3)) break;
            }
            for (hidden = 1, i = 0; hidden && i < main; i++) if (at.r > m->spots[i].l - far && at.l < m->spots[i].r + far && abs(at.row - m->spots[i].row) < 9) hidden = 0;
        }
        if (!hidden || s->zoneCount >= STAGE_ZONES) {
            while (s->map.platformCount > before) platform_remove(s, m->j, s->map.platformCount - 1);
            m->spotCount = spots;
            continue;
        }
        z.l = (short)(at.l * 16 - 16); z.r = (short)(at.r * 16 + 16);
        z.t = (short)(at.row * 16 - 112); z.b = (short)(at.row * 16 + 16);
        z.kind = 50 + (unsigned)have++;
        s->zoneFrom[s->zoneCount] = -1;
        s->zones[s->zoneCount++] = z;
        treat(m, at.l, at.row);
        treat(m, at.r - 1, at.row);
        clay(m, at.l, at.row, at.r - at.l, 32);
    }
}
static void begin(Maker *m, Spot *at, int right, int row) {
    Pick p = pick(m, 10, -1, 0, ANY, ANY);
    int x = right ? m->r->width - 4 - p.got : 3;
    put(m, &p, x, row);
    at->l = x; at->r = x + p.got; at->row = row;
    m->s->header.startX = (short)(right ? at->r - least(4, (p.got + 2) / 2) : x + least(3, p.got / 2));
    for (row = most(row - 8, 0); row < m->r->height - 3 && !stage_kind_at(m->s, m->s->header.startX, row); row++) { }     /* from above, as he falls: a hill is hollow */
    m->s->header.startY = (short)(row > 8 ? row - 6 : 2);
}
/* Returns how much of the way is missing, in percent. */
static int make_way(Maker *m) {
    Stage *s = m->s;
    const MapRecipe *r = m->r;
    int w = r->width, h = r->height, x, y, guard, dir = 1, flow = r->flow, miss = 0, level, trend;
    int end = w - 17;
    Spot at;
    m->high = 11; m->low = most(h - 7, 12);
    if (flow == FLOW_WINDING && (h < 50 || w < 100)) flow = FLOW_ACROSS;
    m->room = calloc((size_t)(w * h), 1);
    if (!m->room) return 100;
    if (flow == FLOW_UP || flow == FLOW_DOWN) {
        int up = flow == FLOW_UP, goal = up ? m->high : m->low, side = w > 80 ? (w - 60) / 2 : 3, all, stuck = 0;
        begin(m, &at, up && roll(2), up ? m->low : m->high);
        all = abs(at.row - goal);
        dir = at.l > w / 2 ? -1 : 1;
        for (guard = 0; guard < 40 && abs(at.row - goal) > 2; guard++) {
            int by = least(12 + roll(14), abs(at.row - goal)), target = up ? at.row - by : at.row + by;
            if (guard && by > 11 && roll(4) == 0) {         /* over to the other side first */
                int over = at.l + at.r > w;
                along(m, &at, over ? -1 : 1, over ? w / 4 : w * 3 / 4, at.row);
                dir = over ? 1 : -1;
            }
            if (rise_or_fall(m, &at, &dir, target, side, w - side) || zigzag(m, &at, &dir, target, 3, w - 3)) continue;
            /* What hangs below its platforms is in the way: then something that goes up and down, or further along first. */
            if (++stuck > 8) break;
            by = up ? -9 - roll(6) : 9 + roll(6);
            if (up ? at.row + by < goal : at.row + by > goal) by = goal - at.row;
            if (lifts(m, &at, dir, at.row + by) || lifts(m, &at, -dir, at.row + by)) continue;
            dir = at.l + at.r > w ? -1 : 1;
            along(m, &at, dir, dir > 0 ? least(at.r + 14, w - 12) : most(at.l - 14, 12), at.row);
        }
        miss = abs(at.row - goal) > 3 ? abs(at.row - goal) * 100 / most(all, 1) : 0;
    } else {
        int back = 0, reach, stuck = 0;
        trend = roll(2) ? 1 : -1;
        begin(m, &at, 0, flow == FLOW_ACROSS ? least(most(h * 3 / 5, m->high), m->low) : trend < 0 ? m->low : m->high + 2);
        for (guard = 0; guard < 40 && at.r < end; guard++) {
            reach = least(at.r + 30 + roll(30), end);
            level = flow == FLOW_ACROSS ? m->high + roll(m->low - m->high + 1) : at.row;
            if (guard && reach - at.r > 28 && roll(3) == 0) second(m, &at, reach);
            if (!along(m, &at, 1, reach, level)) {      /* something is in the way: over or under it */
                if (++stuck > 6) break;
                dir = 1;
                zigzag(m, &at, &dir, least(most(at.row + (stuck & 1 ? trend : -trend) * 9, m->high), m->low), at.l - 20, at.r + 30);
                continue;
            }
            if (flow != FLOW_WINDING || at.r > end - 24) continue;
            /* To another height; and where there is room for three of them, a stretch back over or under this one. */
            if (trend < 0 ? at.row - 14 < m->high : at.row + 14 > m->low) trend = -trend;
            y = trend < 0 ? at.row - m->high : m->low - at.row;
            if (y < 14) continue;
            y = 14 + roll(least(y, 34) - 13);
            if (!back && !m->plain && at.l > 75 && roll(3) && (trend < 0 ? at.row - 30 >= m->high : at.row + 30 <= m->low)) {
                int from = at.r;
                back = 1;
                y = 14 + roll(3);
                dir = 1;
                if (!rise_or_fall(m, &at, &dir, at.row + trend * y, most(3, from - 10), least(w - 3, from + 28))) continue;
                along(m, &at, -1, from - 40 - roll(20), at.row);
                dir = -1;
            } else { back = 0; dir = 1; }
            rise_or_fall(m, &at, &dir, at.row + trend * y, most(3, at.l - 12), least(w - 3, at.r + 30));
        }
        miss = at.r < end - 8 ? (end - at.r) * 100 / w : 0;
    }
    thing(s, 2, EXIT, (at.l + at.r) * 8, at.row * 16 - hang(m, 96));
    secrets(m);
    /* He falls no further than a screen below the lowest that is near. */
    for (x = 0; x < w; x++) {
        int low = 0, i;
        for (i = most(0, x - 26); i <= x + 26 && i < w; i++) for (y = h - 3; y > low; y--) if (m->room[y * w + i] || (stage_kind_at(s, i, y) && stage_kind_at(s, i, y) != PIT)) low = y;
        if (low && low + 18 < h - 2) for (i = 0; i < 2; i++) if (!stage_kind_at(s, x, low + 18 + i)) stage_set_kind(s, x, low + 18 + i, PIT);
        stage_set_kind(s, x, h - 2, PIT);
    }
    free(m->room);
    m->room = NULL;
    return miss;
}

/* Floors above each other, each open at one end, from the top to the bottom. */
static void make_closed(Maker *m) {
    Stage *s = m->s;
    const MapRecipe *r = m->r;
    int each = 10 + r->rough, floors, n, x, i, high, most = jump_of(m, 0, 70);      /* most: a gap that one jumps with ease */
    Pick thin = pick(m, 40, -1, 0, each - HEAD, each - 1);
    /* Further apart if what fits in between is cut, and what is deeper is not. */
    for (high = each + 2; high <= 24 && high * 2 + 6 <= r->height && thin.sliced > 24; high += 2) {
        Pick q = pick(m, 40, -1, 0, high - HEAD, high - 1);
        if (q.sliced * 3 < thin.sliced * 2) { thin = q; each = high; }
    }
    if (each < thin.solid + HEAD) each = thin.solid + HEAD;             /* this level has nothing thinner */
    if (each < thin.seen + 1) each = thin.seen + 1;
    floors = (r->height - 6) / each;
    if (floors < 1) floors = 1;
    if (floors > 24) floors = 24;
    for (n = 0; n < floors; n++) {
        int row = 8 + n * each, right = n & 1, bottom = n == floors - 1;       /* the way on is at the left on odd ones */
        int from = 3 + (right && !bottom ? 6 : 0), to = r->width - 3 - (!right && !bottom ? 6 : 0), begun, pass, aside = 0, look = m->look, end = 0, over, at[64], wide[64], pieces = 0;
        U32 seed = s_seed;
        Maker before = *m;
        Platform p;
        /* Where he comes down there has to be floor up to the wall, and pieces seldom fill all of it: so first only
         * how long they get, then the same ones as far to that side as they go. */
        for (pass = 0; pass < 2; pass++) {
            m->look = look;
            memcpy(m->last, before.last, sizeof(m->last));      /* the same ones both times */
            m->lastAt = before.lastAt;
            s_seed = seed;
            over = 0;
            for (x = from; x < to; ) {
                int room = to - x, want = room > 60 ? 40 + roll(20) : room, w;
                Pick q = pick(m, want, -1, row, each - HEAD, each - 1);
                joiner_make(m->j, q.width, q.look, &p);
                /* What hangs out at the sides is not to be in the one before: a gap that one jumps with ease. */
                if (x > from && over + p.before > 0) x += over + p.before > most ? most : over + p.before;
                if (to - x < 5) break;      /* no room is left */
                over = p.count - p.before - p.width;
                w = pass ? put(m, &q, x + aside, row) : q.got;
                if (!pass) used(m, &q);
                if (pass && x > from && w >= 6 && pieces < 64) { at[pieces] = x + aside; wide[pieces++] = w; }
                end = x + w;
                x = end + (p.cut ? 0 : 1);  /* pieces that end stand a step apart */
                if (to - x < 5) break;
            }
            if (!pass) aside = right ? r->width - 1 - end : n ? 1 - from : 0;
        }
        for (i = 0; i < pieces; i++) if (roll(4) < r->enemies) enemy(m, at[i], row, wide[i]);
        begun = from + aside;
        for (i = begun + 8; i < to - 8; i += 14 + roll(12)) {
            if (roll(4) < r->enemies) enemy(m, i, row, 12);
            if (roll(4) < r->treats) clay(m, i, row, 6, roll(3) * 16);
            else if (roll(6) < r->treats) treat(m, i, row);
        }
        /* The last floor has nothing below: what falls through its cracks is caught. */
        if (n == 0) { s->header.startX = 6; s->header.startY = (short)(row > 8 ? row - 6 : 2); }
        else if (n % 2 == 0 && !bottom) on_floor(m, 2, FLAG, right ? r->width - 8 : 8, row, 16);
        if (bottom) on_floor(m, 2, EXIT, right ? 10 : r->width - 10, row, hang(m, 96));
    }
    for (i = 0; i < r->width; i++) stage_set_kind(s, i, r->height - 2, PIT);
    for (i = 0; i < r->height - 2; i++) { stage_set_kind(s, 0, i, WALL); stage_set_kind(s, r->width - 1, i, WALL); }
}

/* What belongs to the tiles below it, such as the fire of a nozzle: where at least half of those tiles on the disc have one,
 * it is there too, with the same timing. */
static void fixtures(Stage *s, const Stage *base) {
    int i, k, q, x, y, dx, dy, exact = s->objectCount;
    for (i = 0; i < base->objectCount; i++) {
        const StageObject *o = &base->objects[i];
        int cx = o->x >> 4, cy = o->y >> 4, there = 0, have = 0, pass, wide = base->header.width, high = base->header.height;
        if (!fixed(o)) continue;
        for (pass = 0; pass < 2; pass++) {
            const Stage *in = pass ? s : base;
            if (pass && (!there || have * 2 < there)) break;
            for (y = 1; y < in->header.height - 2; y++) for (x = 1; x < in->header.width - 1; x++) {
                int some = 0, same = 1;
                for (k = 0; same && k < base->layerCount && k < in->layerCount; k++) {
                    if (base->layers[k].r != wide || base->layers[k].b != high || in->layers[k].r != in->header.width || in->layers[k].b != in->header.height) continue;
                    for (dy = 0; same && dy <= 1; dy++) for (dx = -1; same && dx <= 1; dx++) {
                        int own, sx = cx + dx, sy = cy + dy;
                        if (sx < 0 || sy < 0 || sx >= wide || sy >= high || !(own = base->cells[k][sy * wide + sx])) continue;
                        some++;
                        same = in->cells[k][(y + dy) * in->header.width + x + dx] == own;
                    }
                }
                if (!same || some < 4) continue;
                there++;
                if (!pass) {
                    for (q = 0; q < base->objectCount; q++) if (base->objects[q].type == o->type && base->objects[q].layer == o->layer && base->objects[q].x >> 4 == x && base->objects[q].y >> 4 == y) { have++; break; }
                    continue;
                }
                for (q = exact; q < s->objectCount && (s->objects[q].x >> 4 != x || s->objects[q].y >> 4 != y); q++) { }
                if (q < s->objectCount) continue;
                again(s, o, x * 16 + (o->x & 15), y * 16 + (o->y & 15));
            }
        }
    }
}

static Stage *make_one(const MapRecipe *r, Joiner *j, int plain, int first, int *miss) {
    StageLevel levels[32];
    Stage *base = NULL;
    Maker m;
    int i, n = stage_levels(levels, 32);
    memset(&m, 0, sizeof(m));
    m.s = j ? map_new(r->base, r->part, r->width, r->height) : NULL;
    if (!m.s) return NULL;
    map_scenery(m.s);
    m.j = j;
    m.r = r;
    m.plain = plain;
    m.first = first;        /* the number of the first try: the same kinds in all */
    m.dir = 1;
    m.lab = lab_of(m.s);
    m.part = 40 + 18 * r->sparse;
    s_seed = (U32)r->seed * 2654435761u + 7;
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, r->base)) base = stage_open(i, r->part);
    if (base) look_around(&m, base);
    if (r->closed) make_closed(&m);
    else *miss = make_way(&m);
    if (base) fixtures(m.s, base);
    stage_close(base);
    map_exits(m.s);
    return m.s;
}

/* 0 to 255: how much is built there, in stretches of about 64 x 48 tiles. */
enum { STRETCH = 64, TIER = 48 };
static U32 any_at(int x, int y, int seed) { U32 h = (U32)x * 2654435761u ^ (U32)y * 2246822519u ^ (U32)seed * 3266489917u; h = (h ^ h >> 15) * 2246822519u; return (h ^ h >> 13) & 255; }
static int built_at(int x, int y, int seed) {
    int cx = x / STRETCH, cy = y / TIER, fx = x % STRETCH, fy = y % TIER;
    int up = (int)any_at(cx, cy, seed) * (STRETCH - fx) + (int)any_at(cx + 1, cy, seed) * fx, down = (int)any_at(cx, cy + 1, seed) * (STRETCH - fx) + (int)any_at(cx + 1, cy + 1, seed) * fx;
    return (up * (TIER - fy) + down * fy) / (STRETCH * TIER);
}
/* How much of the gorge is there: 0 to 200. */
static int gorge_at(int x, int row, int open, int height, int seed) {
    int half = height / 7, off;
    if (!open) return 0;
    off = abs(row - open - (built_at(x, 7, seed + 50) - 127) * half / 160);
    return off >= half ? 0 : least(200, (half - off) * 400 / half);
}
/* One long line, now and then with a hole that a rope goes over. */
static void far_strip(Maker *m, const unsigned char *wants, int rows) {
    Spot at = { 3, 3, MAP_STRIP + rows / 2 };
    int guard, tries, w = m->r->width;
    m->high = MAP_STRIP;
    m->low = MAP_STRIP + rows;
    for (guard = 0; guard < 600 && at.r < w - 8; guard++) {
        int done = 0;
        for (tries = 0; tries < 6 && !done; tries++) done = place(m, &at, 1, (roll(5) ? 2 : 6 + roll(8)) + tries, roll(2) ? 0 : roll(7) - 3, wants[roll(7)], ANY, 3, w - 3);
        if (!done) { at.r += 4; at.l = at.r; }
    }
}
Stage *map_far(const MapFar *want) {
    const char *base = want->base;
    const int part = want->part, width = want->width, height = want->height, seed = want->seed, empty = want->empty, open = want->open;
    static const unsigned char wants[] = { 4, 6, 9, 9, 14, 14, 24 };       /* few of them: each has to be put together once */
    MapRecipe r = { .part = part, .width = width, .height = height, .seed = seed };
    int i, ways = want->strip ? 0 : height / 6;
    clock_t from = clock();
    Maker m;
    memset(&m, 0, sizeof m);
    strncpy(r.base, base, sizeof r.base - 1);
    m.s = map_new_far(r.base, part, width, height);
    if (!m.s) return NULL;
    m.j = platform_joiner(m.s);
    m.room = calloc((size_t)(width * height), 1);
    if (!m.j || !m.room) { free(m.room); stage_close(m.s); return NULL; }
    if (strcmp(s_kindsOf, r.base) || s_kindsPart != part) forget_kinds();      /* the same ones for all that are made of it */
    strcpy(s_kindsOf, r.base);
    s_kindsPart = part;
    m.r = &r;
    m.far = 1;
    m.first = 1;
    m.dir = 1;
    m.high = 6;
    m.low = height - 8;
    s_seed = (U32)seed * 2654435761u + 7;
    if (want->strip) far_strip(&m, wants, want->strip);
    for (i = 0; i < ways && m.s->map.platformCount < STAGE_PLATFORMS - 40; i++) {
        Spot at = { 3, 3, m.high + roll(m.low - m.high + 1) };
        int trend = roll(2) ? 1 : -1, tries, guard;
        for (guard = 0; guard < 400 && at.r < width - 8; guard++) {
            int bridge = i % 9 == 0, done = 0;
            if (built_at(at.r, at.row, seed) + bridge * 40 - gorge_at(at.r, at.row, open, height, seed) < empty) {       /* on the other side of the hole it goes on at another height */
                at.r += 6; at.l = at.r;
                at.row = least(most(at.row + trend * roll(5), m.high), m.low);
                continue;
            }
            if (roll(7) == 0) trend = -trend;
            for (tries = 0; tries < 5 && !done; tries++) {
                int up = roll(4) == 0 ? 0 : trend * (1 + roll(4));
                done = place(&m, &at, 1, 2 + roll(tries + 2), tries > 2 ? -up : up, wants[bridge ? 4 + roll(3) : roll(7)], tries > 2 ? 3 : ANY, 3, width - 3);
            }
            if (!done) { at.r += 4; at.l = at.r; at.row = least(most(at.row + trend, m.high), m.low); }
        }
    }
    port_log("maps: far away, %s %d: %d x %d, %d platforms, %d ms", r.base, part, width, height, m.s->map.platformCount, (int)((clock() - from) / (CLOCKS_PER_SEC / 1000)));
    free(m.room);
    return m.s;
}

/* The one with the fewest things wrong, of a few; the last ones are plain. */
Stage *map_generate(const MapRecipe *want, Joiner *j) {
    MapRecipe r = *want;
    Stage *best = NULL;
    int tries, k, cuts, least = 1 << 30, worst = 1000, water = map_play_of(want->base) == MAP_WATER;
    const PlayMode *mode = want->play[0] ? play_mode_named(want->play) : NULL;
    forget_kinds();
    for (tries = 0; tries < 12 && (worst || (least && tries < 3)); tries++, r.seed += 7919) {
        MapCut some;
        MapIssue issues[20];
        int miss = 0;
        Stage *map = mode && mode->make ? mode->make(&r) : water ? canal_generate(&r) : make_one(&r, j, tries > 7, want->seed, &miss);
        int count = map ? map_check(map, issues, 20) : 0, bad = 0;
        if (!map) { forget_kinds(); return best; }
        for (k = 0; k < count; k++) if (!strstr(issues[k].text, MAP_CUT)) bad += issues[k].how == MAP_WRONG ? 100 : strstr(issues[k].text, MAP_LOST) || (strstr(issues[k].text, MAP_HARD) && r.sparse < 3) ? 50 : issues[k].how > 0 ? issues[k].how : 0;
        bad += miss;
        if (getenv("PORT_TEST_CUTS")) port_log("maps: try %d of %s %d, way %d: %d%% of it is missing, %d wrong", tries + 1, r.base, r.part, r.closed ? -1 : r.flow, miss, bad);
        /* And of those that can be played, the one with the least cut off; but not for ever. */
        cuts = map_cuts(map, 0, &some, 1);
        if (bad < worst || (bad == worst && cuts < least)) { stage_close(best); best = map; worst = bad; least = cuts; }
        else stage_close(map);
    }
    forget_kinds();
    return best;
}
