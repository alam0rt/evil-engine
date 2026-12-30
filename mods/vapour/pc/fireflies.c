/* fireflies.c -- Ynt Death Garden at dusk: fireflies. Each stays about its own place in the garden, wanders slowly, and lights up
 * for a moment every few seconds. Those among the far plants are only points; those near the level shine on what is around them,
 * by way of beams.c. Where one is and how bright, is worked out from the time alone. */
#include "budget.h"
#include <math.h>
#include "air.h"
#include "beams.h"
#include "view.h"

extern void AddPrim(void *ot, void *p);
enum { ROWS = POLLEN_FRONT + 1, MOST = MOST_FLIES, WIDE = 78, HIGH = 66 };       /* one to a field of so many pixels, or none */
static const struct { float pace, size; int part; } rows[ROWS] = { { 0.44f, 0.55f, 80 }, { 0.56f, 0.7f, 70 }, { 0.80f, 0.85f, 55 }, { 1, 1, 60 } };
static BeamGlow near_[MOST];
static int nearCount;

static float own(int x, int y, int k) {     /* 0 to 1, always the same */
    unsigned h = (unsigned)x * 2654435761u ^ (unsigned)y * 2246822519u ^ (unsigned)k * 3266489917u;
    h = (h ^ h >> 15) * 2246822519u;
    h = (h ^ h >> 13) * 3266489917u;
    return ((h ^ h >> 16) >> 8) * (1.0f / 16777216.0f);
}
static void where(float *x, float *y, const float *o, float t) {
    *x = 26 * sinf(t * (0.17f + 0.13f * o[0]) + o[1] * 6.3f) + 9 * sinf(t * (0.61f + 0.3f * o[2]) + o[3] * 6.3f);
    *y = 17 * sinf(t * (0.21f + 0.12f * o[1]) + o[2] * 6.3f) + 6 * sinf(t * (0.83f + 0.4f * o[3]) + o[0] * 6.3f);
}
/* It comes quickly, goes slowly, and for a while there is nothing. */
static float glows(float t, const float *o) {
    float every = 3.2f + 3.6f * o[3], s = t / every + o[0] * 9, on;
    s -= floorf(s);
    on = s < 0.10f ? s / 0.10f : s < 0.62f ? 1 - (s - 0.10f) / 0.52f : 0;
    return on * on * (3 - 2 * on);
}
void vapour_fireflies(int row, int much, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static DotPacket packets[2][ROWS];
    static Dot dots[2][ROWS][MOST * 5];
    static const signed char arms[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    DotPacket *p = &packets[buffer][row];
    Dot *put = dots[buffer][row];
    float t = time * 0.02f + 60, k = rows[row].pace, size = rows[row].size, left = camX * k - g_viewMargin - 60, top = camY * k - 100;
    float w = WIDE * size, h = HIGH * size;
    int right = (int)ceilf((camX * k + 380 + g_viewMargin) / w), low = (int)ceilf((camY * k + 340) / h), fx, fy, i, count = 0, flies = 0;
    if (row == POLLEN_FRONT) nearCount = 0;
    for (fy = (int)floorf(top / h); fy < low; fy++) for (fx = (int)floorf(left / w); fx < right && flies < MOST; fx++) {
        float o[4], x, y, x0, y0, on;
        if (own(fx, fy, row * 8 + 5) * 10000 > much * rows[row].part) continue;
        for (i = 0; i < 4; i++) o[i] = own(fx, fy, row * 8 + i);
        on = glows(t, o);
        if (on < 0.03f) continue;
        where(&x, &y, o, t);
        where(&x0, &y0, o, t - 0.02f);
        x0 = (x - x0) * size;
        y0 = (y - y0) * size;
        x = air_whole((fx + 0.2f + 0.6f * o[1]) * w + x * size - camX * k);
        y = air_whole((fy + 0.2f + 0.6f * o[2]) * h + y * size - camY * k);
        put[count++] = (Dot){ x, y, x0, y0, 1, (unsigned char)(90 + 165 * on), (unsigned char)(90 + 165 * on), (unsigned char)(30 + 170 * on * on) };
        if (row && on > 0.45f) for (i = 0; i < 4; i++)          /* at its brightest it is larger than one point */
            put[count++] = (Dot){ x + arms[i][0], y + arms[i][1], x0, y0, 1, (unsigned char)(235 * on), (unsigned char)(240 * on), (unsigned char)(80 * on) };
        if (row == POLLEN_FRONT) near_[nearCount++] = (BeamGlow){ x, y, 1, 1, 15 + 13 * o[3], 0.62f * on, 0.66f * on, 0.16f * on };
        flies++;
    }
    if (!count) return;
    SetDots(p);
    p->dots = put;
    p->count = count;
    p->level = k;
    AddPrim(ot, p);
}
/* Those near the level, once: what they shine on. */
int fireflies_glows(BeamGlow *out, int room) {
    int i, n = nearCount < room ? nearCount : room;
    for (i = 0; i < n; i++) out[i] = near_[i];
    nearCount = 0;
    return n;
}
