/* =============================================================================
 * atmosphere_pc.c  --  FREE FALL in the menu, and the wind
 * =============================================================================
 * The wind is noise through two filters: the faster he falls and the thicker the air, the
 * louder and the higher. It comes in gusts, and not the same on both sides.
 * ========================================================================== */
#include <math.h>
#include <stdlib.h>
#include "atmosphere.h"
#include "evil.h"
#include "title.h"
#include "view.h"

static int on(void) { return own_stage_here() == FALL_LEVEL; }
static volatile float s_wind, s_heat;

static void frame(void) {
    static int seen;
    int moves = on() && seen != g_fall.steps;       /* not in a menu */
    seen = g_fall.steps;
    g_viewTied = on();
    s_wind = moves ? (float)g_fall.wind / 256 : 0;
    s_heat = moves ? (float)g_fall.heat / 256 : 0;
}

static void sound(short *lr, int frames, int music) {
    static float wind, heat, low[2], band[2], rumble, t;
    static unsigned seed = 1;
    int i, side;
    if (music || (wind < 0.001f && s_wind <= 0)) return;
    for (i = 0; i < frames; i++) {
        float gust, cut;
        wind += (s_wind - wind) * 0.00012f;
        heat += (s_heat - heat) * 0.00012f;
        t += 1.0f / 44100;
        if (t > 1000) t = 0;
        gust = 0.75f + 0.15f * sinf(t * 2.1f) + 0.1f * sinf(t * 5.3f);
        cut = 0.03f + 0.10f * wind * gust;
        for (side = 0; side < 2; side++) {
            float noise, v;
            seed = seed * 1664525u + 1013904223u;
            noise = (float)(int)seed / 2147483648.0f;
            /* A state variable filter: the band around the cut is what whistles. */
            low[side] += cut * band[side];
            band[side] += cut * (noise - low[side] - 0.55f * band[side]);
            if (!side) rumble += (noise - rumble) * 0.012f;
            v = (float)lr[i * 2 + side] + (low[side] * 0.6f + band[side] * 0.5f) * wind * wind * gust * 11000 + rumble * heat * 60000;
            lr[i * 2 + side] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
        }
    }
}

/* PORT_FALL_PILOT=1: along the clayballs to the ground, as well as can be. =2: he presses nothing.
 * To see that the map can be finished, and that it cannot be slept through. */
int fall_way(int y);
int fall_pilot(int x, int y, int ground) {
    enum { LEFT = 0x8000, RIGHT = 0x2000 };
    static int how = -1;
    if (how < 0) how = getenv("PORT_FALL_PILOT") ? atoi(getenv("PORT_FALL_PILOT")) : 0;
    if (!how) return -1;
    if (how == 2) return 0;
    {
        static int way, keep, moon;
        int to = fall_way(y + (ground ? 260 : y < AIR_BEGINS ? 40 : 130));
        /* On a moon: off it on the side where it goes on, and clear of its edge. */
        if (ground && y < AIR_CALM) {
            if (abs(y - moon) > 90) way = to >= x ? RIGHT : LEFT;
            moon = y;
            keep = 30;
            return way;
        }
        if (keep && --keep) return way;
        return to > x + 6 ? RIGHT : to < x - 6 ? LEFT : 0;
    }
}

static void init(void) {
    static const TitleLevel k_level = { FALL_LEVEL, 1, 0, "FREE FALL" };
    title_add_level(&k_level);
}
static const char *unofficial(void) { return on() ? "NOT ON THE DISC" : 0; }
static int more_memory(void) { return on() ? EVIL_MORE_EFFECTS : 0; }
static float muffle(void) { return on() ? (float)g_fall.space / 256 : 0; }
const EvilMod evil_atmosphere = { .name = "atmosphere", .more_memory = more_memory, .init = init, .frame = frame, .sound = sound, .muffle = muffle,
                                  .unofficial = unofficial };
