/* =============================================================================
 * generate.c  --  a map out of nothing
 * =============================================================================
 * How far things stand from the floor and how wide a floor they need is as on the disc
 * (measured in all its stages). Klaymen jumps 6 tiles up and 11 across at full speed; what
 * he has to do here stays well below that.
 * ========================================================================== */
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "joiner.h"
#include "maps.h"
#include "play_mode.h"
#include "stage.h"

typedef unsigned U32;

enum { EXIT = 42, FLAG = 10, CLAY = 2, BULLETS = 3, LIFE = 9, HALO = 8, SWIRLY = 24, PIT = 0x5B, WALL = 0x65 };

static U32 s_seed;
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return n > 0 ? (int)((s_seed >> 16 & 0x7FFF) * (U32)n >> 15) : 0; }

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

/* Who walks on floors: how wide one has to be. */
static const struct { int type, wide; } k_walkers[] = {
    { 25, 13 }, { 26, 13 }, { 27, 16 }, { 5, 9 }, { 6, 14 }, { 7, 14 }, { 8, 10 }, { 9, 10 }, { 10, 14 }, { 48, 10 }, { 49, 14 }, { 50, 12 },
    { 21, 8 }, { 45, 10 }, { 35, 6 }, { 36, 6 }, { 37, 8 }, { 105, 5 }, { 106, 5 }, { 107, 5 }, { 127, 5 }, { 28, 5 }, { 30, 5 },
};
enum { WALKERS = sizeof(k_walkers) / sizeof(k_walkers[0]) };

typedef struct Maker { Stage *s; Joiner *j; const MapRecipe *r; int walkers[WALKERS], walkerCount, flyers[8], flyerCount, look, sinceFlag, plain; int last[6], lastAt; } Maker;     /* plain: nothing above, and small gaps */

/* Those that the base has: their sprites are there, and they belong. */
static void find_walkers(Maker *m, const Stage *base) {
    int i, k;
    for (i = 0; i < WALKERS; i++) for (k = 0; k < base->objectCount; k++) {
        if (base->objects[k].type != k_walkers[i].type || (base->objects[k].layer & 15) != 1) continue;
        m->walkers[m->walkerCount++] = i;
        break;
    }
    for (k = 0; k < base->objectCount && m->flyerCount < 8; k++) {
        const StageObject *o = &base->objects[k];
        if ((o->layer & 15) != 1 || path_kind(o) != PATH_FLIES) continue;
        for (i = 0; i < m->flyerCount && m->flyers[i] != o->type; i++) { }
        if (i == m->flyerCount) m->flyers[m->flyerCount++] = o->type;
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
    int i, can[WALKERS], n = 0;
    for (i = 0; i < m->walkerCount; i++) if (k_walkers[m->walkers[i]].wide <= width) can[n++] = m->walkers[i];
    x += width / 2 + roll(width / 3);
    if (n && stage_kind_at(m->s, x, row) && stage_kind_at(m->s, x - 1, row) && stage_kind_at(m->s, x + 1, row)) thing(m->s, 1, k_walkers[can[roll(n)]].type, x * 16 + 8, row * 16);
}
/* n of them, over a floor or a gap; high: the middle stands higher, in pixels. */
static void clay(Maker *m, int x, int row, int width, int high) {
    int n = width * 16 / 24, i;
    for (i = 0; i < n; i++) {
        double t = n > 1 ? (double)i / (n - 1) * 2 - 1 : 0;
        thing(m->s, 2, CLAY, x * 16 + 12 + i * 24, row * 16 - 40 - (int)(high * (1 - t * t)));
    }
}
static void treat(Maker *m, int x, int row) {
    static const int k_what[] = { BULLETS, BULLETS, BULLETS, HALO, LIFE, SWIRLY };
    int what = k_what[roll(6)];
    thing(m->s, 2, what, x * 16 + 8, row * 16 - 48);
}
static int floor_near(const Stage *s, int x0, int x1, int y0, int y1) {
    int x, y;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) if (stage_kind_at(s, x, y)) return 1;
    return 0;
}
/* One that fits: not cut off, not into what is there, and at most so deep. Some levels have only thick slabs, some only wide
 * pieces, so it is the best of a few. */
enum { TRIES = 24, FINE = 40, ANY = 99, HEAD = 4, GAP = 7 };        /* HEAD: rows that he needs above a floor, with one to spare */
typedef struct Pick { int width, look, clash, solid, seen, got, piece, sliced; } Pick;
static Pick pick(Maker *m, int width, int x, int row, int solid, int seen) {     /* x -1 = never mind what is there */
    Pick best = { 0 };
    int tries, least = 1 << 30, want = width;
    for (tries = 0; tries < TRIES && least > FINE; tries++) {
        Pick n = { want, ((m->r->seed * 31 + m->look++) & 0xFFFFFF) | JOIN_NEAT, 0, 0, 0, 0, 0, 0 };
        Platform p;
        int bad, k, again = 0;
        joiner_make(m->j, want, n.look, &p);
        joiner_depth(m->j, &p, &n.solid, &n.seen);
        n.got = p.width;
        n.sliced = p.sliced;
        if (x >= 0) n.clash = joiner_clash(m->j, &p, m->s, x, row);
        bad = (n.solid > solid) * 100000 + (n.seen > seen) * 2000 + n.clash * 1000 + p.sliced * 80 + (x < 0 ? (p.count - p.width) * 60 : 0) + p.cut * 400 + p.torn * 20 + p.worst * 2 + (n.got > width + 6 ? (n.got - width - 6) * 30 : 0);
        /* Rather something else than one of the last few, but not at any price. */
        n.piece = p.strip[p.before + p.width / 2];
        for (k = 0; k < 6; k++) again += abs(m->last[k] - n.piece) < 5 ? 1 + (k == (m->lastAt + 5) % 6) : 0;
        bad += again * 350;
        if (bad < least) { least = bad; best = n; }
        if (n.got > width + 6 && want > 4) want--;
    }
    return best;
}
static void used(Maker *m, const Pick *p) { m->last[m->lastAt++ % 6] = p->piece; }
static int put(Maker *m, const Pick *p, int x, int row) {
    platform_add(m->s, m->j, x, row, p->width, p->look);
    used(m, p);
    return p->got;
}

/* Over a floor, as near to x as there is one. */
static void on_floor(Maker *m, int layer, int type, int x, int row, int above) {
    int d;
    for (d = 0; d < 40; d = d > 0 ? -d : 1 - d) if (x + d > 1 && x + d < m->r->width - 2 && stage_kind_at(m->s, x + d, row)) { thing(m->s, layer, type, (x + d) * 16 + 8, row * 16 - above); return; }
}

/* Platforms over a pit, and here and there a second row above. */
static void make_open(Maker *m) {
    Stage *s = m->s;
    const MapRecipe *r = m->r;
    int low = r->height - 7, high = 11, row = r->height * 3 / 5, x = 3, first = 1, i, width, up = 0, gap = 2;
    if (low <= high) low = high + 1;
    if (row > low) row = low;
    if (row < high) row = high;
    while (x < r->width - 14) {
        int left = r->width - 4 - x, last, want = first ? 10 : 5 + roll(r->rough == 0 ? 18 : r->rough == 1 ? 15 : r->rough == 2 ? 11 : 7);
        Pick p;
        if (want > left) want = left;
        p = pick(m, want, x, row, ANY, ANY);
        while (p.clash && !first && gap < (up > 2 ? 4 : 6)) {        /* what hangs at the sides needs more room */
            x++;
            gap++;
            p = pick(m, want, x, row, ANY, ANY);
        }
        width = put(m, &p, x, row);
        last = x + width >= r->width - 16;
        if (first) { s->header.startX = (short)(x + 3); s->header.startY = (short)(row > 8 ? row - 6 : 2); }
        m->sinceFlag += width;
        last |= x + width + 2 + r->rough >= r->width - 14;           /* no room for another */
        if (last) on_floor(m, 2, EXIT, x + width / 2, row, 96);
        else if (!first && m->sinceFlag > 75 && width >= 5) { thing(s, 2, FLAG, (x + 2) * 16 + 8, row * 16 - 16); m->sinceFlag = 0; }
        else if (!first && roll(4) < r->enemies) enemy(m, x, row, width);
        if (!first && roll(4) < r->treats) clay(m, x + 1, row, width > 12 ? 10 : width - 2, roll(2) * 24);
        /* Above it, within one jump. */
        if (!first && !m->plain && width >= 9 && roll(4) < 1 + r->rough && row - 5 > high - 4) {
            int at = x + 1 + roll(width - 7), over = row - 5;
            if (!floor_near(s, at - 2, at + 9, over - 6, over + 2)) {
                Pick q = pick(m, 4 + roll(4), at, over, 5 - HEAD + 1, 5);
                if (q.solid <= 5 - HEAD + 1 && !q.clash) {
                    int w = put(m, &q, at, over);
                    if (roll(4) < r->treats + 1) treat(m, at + w / 2, over);
                    if (roll(4) < r->treats) clay(m, at, over, w, 0);
                }
            }
        }
        if (last) break;
        gap = 2 + roll(m->plain ? 1 : 1 + r->rough);
        up = m->plain ? roll(3) - 1 : roll(2 * r->rough + 3) - r->rough - 1;   /* up to 4, up or down */
        if (gap >= 5 && up > 2) up = 2;
        if (row - up < high || row - up > low) up = -up;
        if (roll(4) < r->treats) clay(m, x + width - 1, up > 0 ? row - up : row, gap + 2, 40);
        if (!first && gap >= 3 && roll(8) < r->enemies) flyer(m, (x + width) * 16 + gap * 8, row * 16 + 16, 0);
        else if (!first && width >= 10 && roll(8) < r->enemies) flyer(m, x * 16 + width * 8, row * 16 - 80, 1);
        x += width + gap;
        row -= up;
        if (row < high) row = high;
        if (row > low) row = low;
        first = 0;
    }
    for (i = 0; i < r->width; i++) stage_set_kind(s, i, r->height - 2, PIT);
}

/* Floors above each other, each open at one end, from the top to the bottom. */
static void make_closed(Maker *m) {
    Stage *s = m->s;
    const MapRecipe *r = m->r;
    int each = 10 + r->rough, floors, n, x, i, high;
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
                if (x > from && over + p.before > 0) x += over + p.before > GAP ? GAP : over + p.before;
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
        if (bottom) on_floor(m, 2, EXIT, right ? 10 : r->width - 10, row, 96);
    }
    for (i = 0; i < r->width; i++) stage_set_kind(s, i, r->height - 2, PIT);
    for (i = 0; i < r->height - 2; i++) { stage_set_kind(s, 0, i, WALL); stage_set_kind(s, r->width - 1, i, WALL); }
}

static Stage *make_one(const MapRecipe *r, Joiner *j, int plain) {
    StageLevel levels[32];
    Stage *base = NULL;
    Maker m;
    int i, n = stage_levels(levels, 32);
    memset(&m, 0, sizeof(m));
    m.s = j ? map_new(r->base, r->part, r->width, r->height) : NULL;
    if (!m.s) return NULL;
    m.j = j;
    m.r = r;
    m.plain = plain;
    s_seed = (U32)r->seed * 2654435761u + 7;
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, r->base)) base = stage_open(i, r->part);
    if (base) find_walkers(&m, base);
    stage_close(base);
    if (r->closed) make_closed(&m);
    else make_open(&m);
    map_exits(m.s);
    return m.s;
}

/* The one with the fewest things wrong, of a few; the last ones are plain. */
Stage *map_generate(const MapRecipe *want, Joiner *j) {
    MapRecipe r = *want;
    Stage *best = NULL;
    int tries, k, cuts, least = 1 << 30, worst = 1000, water = map_play_of(want->base) == MAP_WATER;
    const PlayMode *mode = want->play[0] ? play_mode_named(want->play) : NULL;
    for (tries = 0; tries < 12 && (worst || (least && tries < 3)); tries++, r.seed += 7919) {
        MapCut some;
        MapIssue issues[20];
        Stage *map = mode && mode->make ? mode->make(&r) : water ? canal_generate(&r) : make_one(&r, j, tries > 7);
        int count = map ? map_check(map, issues, 20) : 0, bad = 0;
        if (!map) return NULL;
        for (k = 0; k < count; k++) if (!strstr(issues[k].text, MAP_CUT)) bad += issues[k].how == MAP_WRONG ? 100 : strstr(issues[k].text, MAP_LOST) || strstr(issues[k].text, MAP_HARD) ? 50 : issues[k].how;
        /* And of those that can be played, the one with the least cut off; but not for ever. */
        cuts = map_cuts(map, 0, &some, 1);
        if (bad < worst || (bad == worst && cuts < least)) { stage_close(best); best = map; worst = bad; least = cuts; }
        else stage_close(map);
    }
    return best;
}
