/* Grains, see grains.h. One that lies takes a pixel of the level, and others lie on it. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "flakes.h"
#include "grains.h"

const GrainKind grain_kinds[GRAIN_KINDS] = {
    { "NONE", 0, 0, 0, 1, 0, 0, 0, 0, { { 0 } } },
    /* name     weight   drag    lift  slope lie large life dust */
    { "SNOW",   0.060f,  0.160f, 1.5f, 3,    55, 25,   0,   0,  { { 238, 242, 248 }, { 210, 220, 234 }, { 178, 192, 214 }, { 142, 158, 188 } } },
    { "DUST",   0.022f,  0.110f, 1.0f, 5,    45, 15,   0,   0,  { { 206, 180, 138 }, { 174, 150, 112 }, { 142, 121, 90 }, { 112, 96, 74 } } },
    { "EMBERS", -0.012f, 0.060f, 0.9f, 2,    10, 10,   260, 0,  { { 236, 150, 44 }, { 204, 88, 24 }, { 142, 42, 16 }, { 66, 34, 28 } } },
    { "MOTES", 0.0006f, 0.045f, 0.55f, 6,   0,  0,    700, 45, { { 0 } } },   /* they hang in the air: grains_motes */
    { "POLLEN", 0.0030f, 0.065f, 0.60f, 6,   100, 0,   700, 100, { { 252, 230, 122 }, { 238, 212, 98 }, { 222, 196, 84 }, { 204, 184, 80 } } },     /* it lies thinly, until someone comes by */
    { "FINE", 0.0006f, 0.045f, 0.55f, 6,   0,  0,    700, 30, { { 0 } } },   /* motes that are seen in the air only */
};

/* Which pixels are taken. It repeats, but is larger than any picture. */
enum { AREA = 2048 };
static unsigned taken[AREA][AREA / 32];
/* Those of the C library are calls in a 32-bit program, too slow for each grain. */
#define WHOLE(v) ((int)((v) + 16384) - 16384)
#define SIZE(v) ((v) < 0 ? -(v) : (v))
#define MORE(a, b) ((a) > (b) ? (a) : (b))
#define LESS(a, b) ((a) < (b) ? (a) : (b))
#define BIT(x) (1u << ((x) & 31))
#define WORD(x, y) taken[(y) & (AREA - 1)][((x) & (AREA - 1)) >> 5]

typedef struct Grain {
    float x, y, dx, dy;
    unsigned any;
    short age;
    unsigned char lies, look;
} Grain;
static Grain grains[GRAINS_MOST];
static int have, lying, kindNow, left, top;
static unsigned seed;
static const GrainAir *air;
static const GrainKind *kind;

/* Its own chance: the game's must not be touched. */
static unsigned any(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}
static float part(void) { return (any() >> 8) * (1.0f / 16777216.0f); }

static int full(int x, int y) { return (WORD(x, y) & BIT(x)) || air->blocked(x, y); }

void grains_reset(void) {
    have = lying = 0;
    seed = 2463534242u;
    memset(taken, 0, sizeof taken);
}
int grains_lying(void) { return lying; }
int grains_at(int i, int *x, int *y) {
    if (i >= have) return 0;
    *x = WHOLE(grains[i].x);
    *y = WHOLE(grains[i].y);
    return 1;
}

static void rise(Grain *g) {
    int x = (int)g->x, y = (int)g->y;
    if (!g->lies) return;
    g->lies = 0;
    lying--;
    WORD(x, y) &= ~BIT(x);
}

/* Down to the ground, and down the side of a heap that is too steep. */
static int settle(Grain *g) {
    int x = WHOLE(g->x), y = WHOLE(g->y), n;
    for (n = 0; n < 400; n++) {
        int side = any() & 1 ? 1 : -1, i, k, slid = 0;
        if (y >= air->b) return 0;
        if (!full(x, y + 1)) {
            y++;
            continue;
        }
        for (i = 0; i < 2 && !slid; i++, side = -side)
            for (k = 1; k <= kind->slope && !full(x + side * k, y); k++)
                if (!full(x + side * k, y + 1)) {
                    x += side * k;
                    y++;
                    slid = 1;
                    break;
                }
        if (!slid) break;
    }
    if (x < air->l || x >= air->r) return 0;
    g->x = x;
    g->y = y;
    g->dx = g->dy = 0;
    g->lies = 1;
    lying++;
    WORD(x, y) |= BIT(x);
    return 1;
}

enum { DUST_WEIGHT = 14 };              /* so many times as heavy as the others   */
static int dusty(const Grain *g) { return (int)((g - grains) % 100) < kind->dust; }
/* The ground is where feet are, and stones are seen some pixels above it: it lies all over them. */
static int above(const Grain *g) { return dusty(g) ? (int)(g->any >> 24) % 5 : 0; }
static float weight(const Grain *g) { return dusty(g) ? DUST_WEIGHT * kind->weight : kind->weight; }
static int may_lie(const Grain *g) { return dusty(g) || lying * 100 < have * kind->lie; }

/* A new one: comes in where the wind and its weight bring it from, or is anywhere in l, t, r, b,
 * in the air or on the ground. */
enum { COMES_IN, FLIES, LIES };
static void begin(Grain *g, int l, int t, int r, int b, int how) {
    int n;
    rise(g);
    g->age = kind->life ? (short)(any() % (kind->life / 2)) : 0;
    g->any = any();
    g->look = (unsigned char)((any() & 3) | ((int)(any() % 100) < (air->large ? air->large : kind->large) ? 4 : 0));
    g->dx = air->windX;
    g->dy = air->windY + weight(g) / kind->drag;
    for (n = 0; dusty(g) && n < 8; n++) {               /* not where there is no ground below */
        g->x = l + part() * (r - l - 1);
        g->y = t + part() * (b - t - 1);
        if (!full(WHOLE(g->x), WHOLE(g->y)) && settle(g)) return;
    }
    if (dusty(g)) {
        g->x = air->l - 1;
        return;
    }
    for (n = 0; n < 8; n++) {
        float side = SIZE(g->dx) * (b - t), roof = SIZE(g->dy) * (r - l);
        g->x = l + part() * (r - l - 1);
        g->y = t + part() * (b - t - 1);
        if (how != COMES_IN) { }
        else if (part() * (side + roof) < side) g->x = g->dx > 0 ? l : r - 1;
        else g->y = g->dy > 0 ? t : b - 1;
        if (!full(WHOLE(g->x), WHOLE(g->y))) break;
    }
    if (n == 8) {                       /* only walls: wait outside */
        g->x = air->l - 1;
        return;
    }
    if (how == LIES) settle(g);
}

static void fly(Grain *g) {
    float ax, ay;
    int n, i, x, y;
    air->speed(g->x, g->y, &ax, &ay);
    /* Each a little different, or they would go in rows. */
    g->dx += (ax - g->dx) * kind->drag + (part() - 0.5f) * 0.08f;
    g->dy += (ay - g->dy) * kind->drag + (part() - 0.5f) * 0.08f + weight(g);
    g->dx = MORE(-12, LESS(12, g->dx));
    g->dy = MORE(-12, LESS(12, g->dy));
    if (air->turned && air->turned(&g->x, &g->y, &g->dx, &g->dy) && full(WHOLE(g->x), WHOLE(g->y))) {
        g->x = air->l - 1;
        return;
    }
    n = (int)MORE(SIZE(g->dx), SIZE(g->dy)) + 1;
    x = WHOLE(g->x);
    y = WHOLE(g->y);
    if (WORD(x, y) & BIT(x)) {          /* another one lay down here */
        for (i = 1; i < 6 && full(x, y - i); i++) { }
        if (i == 6) {
            g->x = air->l - 1;
            return;
        }
        g->y = (float)(y - i);
    }
    for (i = 0; i < n; i++) {
        float nx = g->x + g->dx / n, ny = g->y + g->dy / n;
        int tx = WHOLE(nx), ty = WHOLE(ny);
        x = WHOLE(g->x);
        y = WHOLE(g->y);
        if (tx == x && ty == y) {
            g->x = nx;
            g->y = ny;
        } else if (!full(tx, ty) && (tx == x || ty == y || !full(tx, y) || !full(x, ty))) {
            g->x = nx;
            g->y = ny;
        } else if (tx != x && !full(tx, y)) {   /* along the ground or a roof */
            int down = g->dy > 0;
            g->x = nx;
            if (!down && kind->life) {                  /* held against a roof it goes out */
                g->x = air->l - 1;
                return;
            }
            g->dy = 0;
            g->dx *= 0.8f;
            if (down && may_lie(g) && SIZE(g->dx) < kind->lift) {
                settle(g);
                return;
            }
        } else if (ty != y && !full(x, ty)) {   /* down a wall */
            g->y = ny;
            g->dx = (g->dx > 0 ? -1 : 1) * (0.2f + 1.6f * part());  /* not all in one line along it */
        } else {
            if (g->dy > 0 && may_lie(g)) {
                settle(g);
                return;
            }
            if (g->dy < 0 && kind->life) {
                g->x = air->l - 1;
                return;
            }
            g->dx = g->dy = 0;
            break;
        }
    }
}

/* Only what lies on top, and not all at once. */
static void lie(Grain *g) {
    int x = (int)g->x, y = (int)g->y;
    float ax, ay, v;
    if (!full(x, y + 1)) {
        rise(g);
        if (!settle(g)) g->x = air->l - 1;
        return;
    }
    if (dusty(g) && (WORD(x, y + 1) & BIT(x)) && any() % 64 == 0) {    /* a thin layer everywhere, no heaps */
        begin(g, air->l, air->t, air->r, air->b, LIES);
        g->age = 0;
        return;
    }
    if (full(x, y - 1)) return;
    if (!may_lie(g) && any() % 2000 == 0) {      /* room for those that still fly */
        begin(g, air->l, air->t, air->r, air->b, COMES_IN);
        return;
    }
    air->speed(g->x, g->y - 4, &ax, &ay);
    v = sqrtf(ax * ax + ay * ay);
    if (v < kind->lift || part() * 12 > v / kind->lift) return;
    rise(g);
    if (kindNow == GRAIN_FINE) g->age = 0;
    g->y -= 1 + above(g);
    g->dx = ax * (0.4f + 0.4f * part());
    g->dy = LESS(ay, 0) - v * (0.15f + 0.35f * part()) * (dusty(g) ? 2.5f : 1);
}

void grains_step(const GrainAir *now, int which, int count) {
    int i, l, t, w, h;
    air = now;
    if (which <= 0 || which >= GRAIN_KINDS) count = 0;
    if (count > GRAINS_MOST) count = GRAINS_MOST;
    if (which != kindNow || !seed) {
        grains_reset();
        kindNow = which;
    }
    kind = &grain_kinds[kindNow];
    l = have ? left : air->l;           /* where it was a step ago */
    t = have ? top : air->t;
    left = air->l;
    top = air->t;
    while (have > count) rise(&grains[--have]);
    while (have < count) {
        Grain *g = &grains[have++];
        memset(g, 0, sizeof *g);
        begin(g, air->l, air->t, air->r, air->b, may_lie(g) && any() % 100 < 70 ? LIES : FLIES);
        if (dusty(g)) g->age = kind->life / 2;
    }
    w = air->r - air->l;
    h = air->b - air->t;
    for (i = 0; i < have; i++) {
        Grain *g = &grains[i];
        int in, lay = g->lies || may_lie(g) ? LIES : FLIES;
        if (g->lies) lie(g);
        else fly(g);
        if (dusty(g)) g->age += g->age < kind->life / 2;
        else if (kind->life && ++g->age > kind->life) {
            begin(g, air->l, air->t, air->r, air->b, any() & 3 ? COMES_IN : FLIES);
            g->age = 0;
            continue;
        }
        in = g->x >= air->l && g->x < air->r && g->y >= air->t && g->y < air->b;
        if (in) continue;
        /* The picture has moved: what it left behind is needed where it goes, and lies there too. */
        if (g->x < l || g->x >= l + w || g->y < t || g->y >= t + h || (l == air->l && t == air->t))
        {
            begin(g, air->l, air->t, air->r, air->b, COMES_IN);
            if (dusty(g)) g->age = 0;
            continue;
        }
        if (abs(air->l - l) * h > abs(air->t - t) * w)
            begin(g, air->l > l ? l + w : air->l, air->t, air->l > l ? air->r : l, air->b, lay);
        else
            begin(g, air->l, air->t > t ? t + h : air->t, air->r, air->t > t ? air->b : t, lay);
        if (dusty(g)) g->age = kind->life / 2;      /* it has been there all the time */
    }
}

int grains_motes(Dot *out, int most, int l, int t) {
    int i, n = 0, fine = kindNow == GRAIN_FINE;
    for (i = 0; i < have && n < most && kind->life; i++) {
        const Grain *g = &grains[i];
        float own = (g->any & 255) / 255.0f, turn = 0.03f + 0.05f * (g->any >> 8 & 255) / 255.0f;
        /* It comes and goes softly, and turns: now and then it catches the light. */
        float bright = sinf(3.1416f * g->age / kind->life) * (0.25f + 0.75f * own * own), flash = 0.5f + 0.5f * sinf(g->age * turn + (g->any >> 16 & 63));
        bright *= 0.35f + 0.65f * flash * flash;
        if (fine) {
            enum { SEEN = 80 };             /* what was stirred up is gone again before it has come down, or soon after */
            if (g->lies) continue;
            if (dusty(g)) bright = g->age < SEEN ? sinf(3.1416f * g->age / SEEN) * (0.25f + 0.45f * own) : 0;
            out[n++] = (Dot){ g->x - l, g->y - t, g->dx, g->dy, 1, (unsigned char)(255 * bright), 0, 1 };
            continue;
        }
        if (g->lies) bright = sinf(3.1416f * g->age / kind->life) * (0.35f + 0.65f * own);
        out[n++] = (Dot){ g->x - l, g->y - t - (g->lies ? above(g) : 0), g->lies ? 0 : g->dx, g->lies ? 0 : g->dy, 1, (unsigned char)(255 * bright), g->lies, 0 };
    }
    return n;
}

int grains_dots(Dot *out, int most, int l, int t, const unsigned char *lit, int flakes) {
    int i, c, k, n = 0;
    for (i = 0; i < have && n < most; i++) {
        const Grain *g = &grains[i];
        const unsigned char *rgb = kind->colours[kind->life && !kind->dust ? g->age * 4 / (kind->life + 1) : g->look & 3];
        int big = g->look >> 2, shade[3];
        Flake f;
        if (flakes && flakes_any(g->any, &f)) {
            if (g->lies) f.count = 1;           /* in a heap they are all alike */
            for (k = 0; k < f.count && n < most; k++) {
                const FlakeDot *d = &f.dots[k];
                if (g->lies) out[n++] = (Dot){ (float)(WHOLE(g->x) - l), (float)(WHOLE(g->y) - t), 0, 0, 1, d->r, d->g, d->b };
                else out[n++] = (Dot){ g->x - l + d->x, g->y - t + d->y, g->dx, g->dy, 1, d->r, d->g, d->b };
            }
            continue;
        }
        for (c = 0; c < 3; c++) {
            /* What burns has light of its own; and in the dark they are still to be seen. */
            shade[c] = kind->life ? rgb[c] : rgb[c] * (lit[c] < 72 ? 72 : lit[c]) >> 7;
            if (shade[c] > 255) shade[c] = 255;
        }
        out[n++] = (Dot){ (float)(WHOLE(g->x) - l), (float)(WHOLE(g->y) - t - big), g->lies ? 0 : g->dx, g->lies ? 0 : g->dy, (unsigned char)(1 + big),
                        (unsigned char)shade[0], (unsigned char)shade[1], (unsigned char)shade[2] };
    }
    return n;
}
