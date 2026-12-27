/* water_sim.c  --  the waves, and how they bend what is seen in them.
 *
 * A height for each place on a grid that lies flat on the water: along the level, and
 * away from the eye. A wave equation moves them. The grid stays with the level, and goes
 * round where it ends, so it does not matter how long the level is. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "host_options.h"
#include "port_runtime.h"
#include "surface.h"
#include "water.h"

#define COLS 512                        /* a power of two; more than the widest picture */
#define ROWS 24
#define CELL 2.0f                       /* pixels of the level                      */
#define DEPTH 4.0f                      /* and from one row to the next: it is seen from the side */
#define SHOWN_COLS 400

typedef struct Kind {
    float speed;                        /* of waves, in pixels a step               */
    float keep;                         /* what is left of them after a step        */
    float swell, pace;                  /* the waves that are always there          */
    float bend;                         /* how far they bend the picture            */
    float light, clear;                 /* on the crests; how much of the bottom is hidden */
} Kind;
static const Kind k_kinds[] = {
    [WATER_SLUDGE] = { 1.5f, 0.975f, 0.60f, 0.8f, 4.0f, 0.12f, 1.0f },
    [WATER_GOO]    = { 1.2f, 0.970f, 0.55f, 0.55f, 2.6f, 0.09f, 1.0f },
    [WATER_LAKE]   = { 1.9f, 0.985f, 0.85f, 1.0f, 3.6f, 0.13f, 0.95f },
};

static float s_now[ROWS][COLS], s_speed[ROWS][COLS];
static float s_bend[ROWS][SHOWN_COLS][4];
static SurfaceTable s_table = { 0, SHOWN_COLS, ROWS, &s_bend[0][0][0], 1 };
static int s_kind, s_left, s_top, s_width, s_height, s_age = 100;
static float s_time;
static int s_trace;                     /* PORT_TRACE_WATER=1 */

SurfaceTable *water_sim_table(void) { return &s_table; }
int water_top(void) { return s_age < 3 ? s_top : -1; }

void water_sim_place(int kind, int left, int top, int width, int height) {
    if (s_age >= 3) {                   /* it was not there: it starts calm */
        memset(s_now, 0, sizeof(s_now));
        memset(s_speed, 0, sizeof(s_speed));
    }
    s_kind = kind;
    s_left = left;
    s_top = top;
    s_width = width;
    s_height = height;
    s_age = 0;
}

static float row_of(float y) {
    float r = s_height > 0 ? (y - s_top) * ROWS / s_height : 0;
    return r < 0 ? 0 : r > ROWS - 1 ? ROWS - 1 : r;
}

void water_push(float x, float y, float width, float force) {
    float cx = x / CELL, cr = row_of(y), half = width / (2 * CELL) + 1.5f, deep = half * CELL / DEPTH;
    int i, j;
    if (s_age >= 3 || !(force > -40 && force < 40) || !(width >= 0 && width < 400)) return;
    if (x < s_left - 100 || x > s_left + s_width + 100) return;
    if (deep < 1.5f) deep = 1.5f;
    if (s_trace && force >= 1) port_log("water: pushed at %.0f, %.0f, width %.0f, force %.1f", x, y, width, force);
    for (j = (int)(cr - 2 * deep); j <= (int)(cr + 2 * deep) + 1; j++) {
        if (j < 0 || j >= ROWS) continue;
        for (i = (int)floorf(cx - 2 * half); i <= (int)(cx + 2 * half) + 1; i++) {
            float dx = (i - cx) / half, dz = (j - cr) / deep;
            s_speed[j][i & (COLS - 1)] -= force * 0.35f * expf(-1.5f * (dx * dx + dz * dz));
        }
    }
}

float water_height(float x, float y) {
    if (s_age >= 3) return 0;
    return s_now[(int)row_of(y)][(int)floorf(x / CELL) & (COLS - 1)];
}

/* Long waves that never stop: too slow and wide for the grid to have to carry them. The crests lie along the shore: they are
 * short across, and long from left to right. sin(a + b) = sin a cos b + cos a sin b, so what depends on the column and what
 * depends on the row and the time are each worked out once, not both for all places. */
enum { SWELLS = 5 };
static const struct Swell { float x, z, t, high; } k_swells[SWELLS] = {
    { 0.031f, 0.110f, -0.052f, 0.9f }, { 0.019f, -0.170f, 0.041f, 0.7f }, { 0.067f, 0.290f, 0.083f, 0.45f },
    { -0.093f, 0.370f, 0.121f, 0.35f }, { 0.151f, 0.230f, -0.101f, 0.25f },
};
static struct { float s[SWELLS], c[SWELLS], upS[SWELLS], upC[SWELLS]; } s_swell[SHOWN_COLS];    /* and how much more 2 pixels on */

static void swell_columns(void) {
    float s[SWELLS], c[SWELLS];
    int i, n;
    for (n = 0; n < SWELLS; n++) {
        s[n] = sinf(2 * k_swells[n].x);
        c[n] = cosf(2 * k_swells[n].x) - 1;
    }
    for (i = 0; i < SHOWN_COLS; i++) {
        float x = s_left + (i + 0.5f) * s_width / SHOWN_COLS;
        for (n = 0; n < SWELLS; n++) {
            float a = sinf(x * k_swells[n].x) * k_swells[n].high, b = cosf(x * k_swells[n].x) * k_swells[n].high;
            s_swell[i].s[n] = a;
            s_swell[i].c[n] = b;
            s_swell[i].upS[n] = a * c[n] + b * s[n];
            s_swell[i].upC[n] = b * c[n] - a * s[n];
        }
    }
}

static void waves(const Kind *k) {
    float along = k->speed / CELL, away = k->speed / DEPTH;
    int i, j;
    along *= along;
    away *= away;
    /* Two halves: along^2 + away^2 has to stay well below 1. */
    for (int half = 0; half < 2; half++) {
        for (j = 0; j < ROWS; j++) {
            const float *h = s_now[j], *up = s_now[j ? j - 1 : 0], *down = s_now[j < ROWS - 1 ? j + 1 : j];
            for (i = 0; i < COLS; i++) {
                float pull = along * (h[(i - 1) & (COLS - 1)] + h[(i + 1) & (COLS - 1)] - 2 * h[i]) +
                             away * (up[i] + down[i] - 2 * h[i]);
                s_speed[j][i] = (s_speed[j][i] + pull * 0.25f - h[i] * 0.0008f) * k->keep;
            }
        }
        for (j = 0; j < ROWS; j++) for (i = 0; i < COLS; i++) {
            float h = s_now[j][i] + s_speed[j][i];
            s_now[j][i] = h > 12 ? 12 : h < -12 ? -12 : h;
        }
    }
}

void water_sim_step(void) {
    const Kind *k = &k_kinds[s_kind];
    static int asked;
    int i, j;
    if (!asked) s_trace = getenv("PORT_TRACE_WATER") != NULL;
    asked = 1;
    if (s_age >= 3) return;
    s_age++;
    s_time += k->pace;
    waves(k);
    swell_columns();
    for (j = 0; j < ROWS; j++) {
        float near = (float)j / (ROWS - 1), z = j * DEPTH;
        const float *h = s_now[j], *up = s_now[j ? j - 1 : 0], *down = s_now[j < ROWS - 1 ? j + 1 : j];
        float sinZ[SWELLS], cosZ[SWELLS], moreS[SWELLS], moreC[SWELLS];     /* of this row, and how much more the next has */
        for (i = 0; i < SWELLS; i++) {
            float at = z * k_swells[i].z + s_time * k_swells[i].t, next = at + DEPTH * k_swells[i].z;
            sinZ[i] = sinf(at);
            cosZ[i] = cosf(at);
            moreS[i] = sinf(next) - sinZ[i];
            moreC[i] = cosf(next) - cosZ[i];
        }
        for (i = 0; i < SHOWN_COLS; i++) {
            float x = s_left + (i + 0.5f) * s_width / SHOWN_COLS, c = x / CELL;
            int a = (int)(c + 65536) - 65536;       /* floorf() is a call, too slow for each of them */
            float part = c - a, sx, sz, crest, *to = s_bend[j][i];
            int l = (a - 1) & (COLS - 1), m = a & (COLS - 1), r = (a + 1) & (COLS - 1), rr = (a + 2) & (COLS - 1);
            float along = 0, away = 0;
            int n;
            for (n = 0; n < SWELLS; n++) {
                along += s_swell[i].upS[n] * cosZ[n] + s_swell[i].upC[n] * sinZ[n];
                away += s_swell[i].s[n] * moreC[n] + s_swell[i].c[n] * moreS[n];
            }
            sx = ((h[r] - h[l]) * (1 - part) + (h[rr] - h[m]) * part) * 0.5f + along * k->swell;
            sz = ((down[m] - up[m]) * (1 - part) + (down[r] - up[r]) * part) * 0.5f + away * k->swell;
            /* What is far from the shore is seen at a flatter angle, and moves more. */
            to[0] = sx * k->bend * 9.0f * (0.35f + 0.65f * near);
            to[1] = sz * k->bend * 2.2f * (0.25f + 0.75f * near);
            crest = -sz * 0.75f + sx * 0.9f - 0.35f;
            crest = crest < 0 ? 0 : crest > 1 ? 1 : crest;
            to[2] = crest * crest * (3 - 2 * crest) * k->light * 4;
            to[3] = k->clear;
        }
    }
    s_table.changed = 1;
}
