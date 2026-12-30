/* pollen.c -- Ynt Death Garden: pollen between the rows of plants.
 * Streams of it wind along with the wind, thick here and thin there, and have no beginning. Each is at its own distance, between two rows of
 * plants or before all of the level. Some grains hang about
 * everywhere, and fluffy seeds among them. What the fliers lose is in birds.c. Where a grain is, is worked out from the time alone. */
#include "budget.h"
#include <math.h>
#include "air.h"
#include "view.h"

extern void AddPrim(void *ot, void *p);
enum { ROWS = POLLEN_FRONT + 1, STREAMS = 9, GRAINS = 640, LOOSE = 60, KNOT = 16, KNOTS = 80 };
/* From far to near: before which row, how high, how fast it goes with the camera in percent (between the row and the next one), how large it all is. */
static const struct Stream { unsigned char row, high, pace, r, g, b; float size; } streams[STREAMS] = {
    { 0, 46, 42, 186, 190, 76, 0.45f }, { 0, 104, 46, 198, 198, 78, 0.55f },
    { 1, 78, 53, 212, 206, 84, 0.68f }, { 1, 138, 60, 222, 212, 90, 0.80f },
    { 2, 58, 72, 236, 222, 102, 0.95f }, { 2, 122, 82, 244, 228, 112, 1.10f }, { 2, 188, 92, 250, 232, 124, 1.25f },
    { POLLEN_FRONT, 74, 130, 255, 242, 156, 1.70f }, { POLLEN_FRONT, 196, 160, 255, 246, 170, 2.10f },
};

static float own(int n, int k) {        /* 0 to 1, always the same */
    unsigned h = (unsigned)n * 2654435761u ^ (unsigned)k * 2246822519u;
    h = (h ^ h >> 15) * 2246822519u;
    h = (h ^ h >> 13) * 3266489917u;
    return ((h ^ h >> 16) >> 8) * (1.0f / 16777216.0f);
}

/* A swirl, cut across every so many pixels: how high its middle is, how far it has turned there and how wide it is, how much is in it. */
typedef struct Knot { float y, c, s, much; } Knot;
static void wind_along(Knot *k, int knots, int stream, float from, float t) {
    float seed = stream * 17.3f, size = streams[stream].size;
    int i;
    for (i = 0; i <= knots; i++) {
        float x = (from + i * KNOT) / size, wide = (3 + 19 * air_cloud(x / 118 + t * 0.05f, seed + 2.2f)) * size;
        float turn = x / 30 + t * 0.45f + 7 * air_cloud(x / 150 + t * 0.03f, seed + 6.1f), much = (air_cloud(x / 135 + t * 0.07f, seed + 8.8f) - 0.36f) * 2.6f;
        k[i].y = ((air_cloud(x / 190 + t * 0.04f, seed) - 0.5f) * 110 + (air_cloud(x / 62 + t * 0.09f, seed + 4.4f) - 0.5f) * 44) * size;
        k[i].c = cosf(turn) * wide;
        k[i].s = sinf(turn) * wide;
        k[i].much = much < 0 ? 0 : much;
    }
}

typedef struct Grain { float fast, x, much, u, v, shade; } Grain;
static float light;
static Dot grain(const struct Stream *of, float x, float y, float dx, float dy, float shade) {
    shade = (0.72f + 0.28f * shade) * light;
    return (Dot){ air_whole(x), air_whole(y), dx, dy, 1, (unsigned char)(of->r * shade), (unsigned char)(of->g * shade), (unsigned char)(of->b * shade) };
}

static int stream_dots(Dot *put, int stream, float gone, float down, float left, float right, float t) {
    static Grain each[STREAMS * GRAINS];
    static int ready;
    const struct Stream *of = &streams[stream];
    static struct Way { Knot knots[KNOTS + 1]; float first, t; int many; } ways[STREAMS][2];      /* now, and a step ago */
    static int turn[STREAMS];
    const Knot *now, *was;
    float across = right - left + 100, first = floorf((left - 50 + gone) / KNOT) * KNOT;       /* the knots stay where they are in the garden */
    int i, count = 0;
    for (i = 0; !ready && i < STREAMS * GRAINS; i++)
        each[i] = (Grain){ 9 + 9 * own(i, 1), own(i, 2), own(i, 3), own(i, 5) + own(i, 6) - 1, (own(i, 7) - 0.5f) * 0.7f, own(i, 9) };     /* flat, so that it is seen to turn */
    ready = 1;
    if (across > (KNOTS - 2) * KNOT) across = (KNOTS - 2) * KNOT;
    {
        int many = (int)(across / KNOT) + 2;
        struct Way *a = &ways[stream][turn[stream]], *b = &ways[stream][!turn[stream]];
        if (a->first != first || a->t != t || a->many != many) {
            turn[stream] = !turn[stream];
            if (a->first != first || a->many != many || a->t > t || t - a->t > 0.03f) {      /* that was another place, or long ago */
                *a = (struct Way){ .first = first, .t = t - 0.02f, .many = many };
                wind_along(a->knots, many, stream, first, a->t);
            }
            b->first = first;
            b->t = t;
            b->many = many;
            wind_along(b->knots, many, stream, first, t);
        }
        now = ways[stream][turn[stream]].knots;
        was = ways[stream][!turn[stream]].knots;
    }
    for (i = 0; i < GRAINS; i++) {
        const Grain *g = &each[stream * GRAINS + i];
        float fast = g->fast * of->size, x = g->x * across - t * fast - gone, f, x0, y0, x1, y1;
        int j;
        x -= floorf(x / across) * across;
        f = (x + left - 50 + gone - first) / KNOT;
        j = (int)f;
        f -= j;
#define BETWEEN(k, m) (k[j].m + (k[j + 1].m - k[j].m) * f)
        if (g->much * (of->row == POLLEN_FRONT ? 4 : 1) > BETWEEN(now, much)) continue;     /* it must not hide the level */
        x0 = g->u * BETWEEN(now, c) - g->v * BETWEEN(now, s);
        y0 = g->u * BETWEEN(now, s) + g->v * BETWEEN(now, c) + BETWEEN(now, y);
        x1 = g->u * BETWEEN(was, c) - g->v * BETWEEN(was, s);
        y1 = g->u * BETWEEN(was, s) + g->v * BETWEEN(was, c) + BETWEEN(was, y);
#undef BETWEEN
        x += left - 50 + x0;
        if (x < left || x > right) continue;
        put[count] = grain(of, x, of->high + y0 - down, x0 - x1 - fast * 0.02f, y0 - y1, g->shade);
        if (of->row == POLLEN_FRONT && g->shade > 0.5f) put[count].size = 2;
        count++;
    }
    return count;
}
/* Those that hang about, and a seed now and then. */
static int loose_dots(Dot *put, int stream, float gone, float left, float right, float t) {
    static const signed char arms[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    const struct Stream *of = &streams[stream];
    float span = right - left + 520;
    int i, k, count = 0;
    for (i = 0; i < LOOSE; i++) {
        int n = 9000 + of->row * LOOSE + i;
        float slow = 3 + 6 * own(n, 1), far = own(n, 2) * span - t * slow * of->size - gone, x, y, sway = t * (0.3f + 0.4f * own(n, 3)) + n;
        float part = own(n, 5) + t * (0.004f + 0.006f * own(n, 6)), dx = -slow * of->size * 0.02f;
        x = far - floorf(far / span) * span + left - 200 + 7 * sinf(sway);
        y = 250 - (part - (int)part) * 270 + 5 * cosf(sway * 1.3f);
        if (x < left || x > right) continue;
        put[count++] = grain(of, x, y, dx, -0.02f, own(n, 9));
        for (k = 0; k < 4 && of->row && i % 7 == 1; k++) put[count++] = grain(of, x + arms[k][0], y + arms[k][1], dx, -0.02f, own(n, 9));
    }
    return count;
}

/* Each stream has a packet of its own, for it goes with the camera in its own way. The nearest is queued first, as all is. */
void vapour_pollen(int row, int bright, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static DotPacket packets[2][STREAMS];
    static Dot dots[2][STREAMS][GRAINS + LOOSE * 5];
    float t = time * 0.02f + 60, left = -g_viewMargin - 4, right = 324 + g_viewMargin;
    int stream;
    light = bright / 102.0f;
    for (stream = STREAMS - 1; stream >= 0; stream--) {
        const struct Stream *of = &streams[stream];
        DotPacket *p = &packets[buffer][stream];
        Dot *put = dots[buffer][stream];
        float k = of->pace / 100.0f;
        int count;
        if (of->row != row) continue;
        count = stream_dots(put, stream, camX * k, camY * k, left, right, t);
        if (row != POLLEN_FRONT && (stream == 0 || streams[stream - 1].row != row)) count += loose_dots(put + count, stream, camX * k, left, right, t);
        if (!count) continue;
        SetDots(p);
        p->dots = put;
        p->count = count;
        p->level = k;
        AddPrim(ot, p);
    }
}
