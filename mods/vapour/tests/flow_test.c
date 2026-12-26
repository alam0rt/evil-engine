/* cc -Imods/vapour/pc mods/vapour/tests/flow_test.c -o t -lm && ./t
 * The solver by itself: it stays within bounds, what leaves on one side does not come in on
 * the other, the same start gives the same air, and still air becomes nothing. */
#include <stdio.h>

#include "../pc/flow.c"

static int failed;
#define CHECK(what) do { if (!(what)) { printf("flow: line %d: %s\n", __LINE__, #what); failed = 1; } } while (0)

static unsigned seed;
static float chance(float from, float to) {
    seed = seed * 1103515245u + 12345u;
    return from + (to - from) * ((seed >> 16 & 0x7FFF) / 32767.0f);
}

/* Pushes everywhere, over the edges too, harder than in the game; and the camera goes back and forth. */
static void storm(int steps, int passes) {
    FlowPush push[24];
    int i, n;
    for (n = 0; n < steps; n++) {
        FlowStep s = { chance(-3, 3), chance(-3, 3), .curl = 0.30f, .keep = 0.99f, .passes = passes, .push = push, .count = 24, .hold = 0.8f };
        for (i = 0; i < 24; i++)
            push[i] = (FlowPush){ chance(-10, W + 10), chance(-10, H + 10), chance(-2, 2), chance(-2, 2), chance(0, 1), 2 + i % 8, 0 };
        flow_step(&s);
    }
}

static void bounded(int w, int h, int steps, int passes) {
    int i, bad = 0;
    float fastest = 0;
    flow_start(w, h, 0, 0);
    storm(steps, passes);
    for (i = 0; i < w * h; i++) {
        const float *c = flow_cells() + i * 4;
        if (!(c[2] >= 0 && c[2] <= 1) || !(fabsf(c[3]) < 1000)) bad++;
        if (!(fabsf(c[0]) < 1000 && fabsf(c[1]) < 1000)) bad++;
        fastest = fmaxf(fastest, fmaxf(fabsf(c[0]), fabsf(c[1])));
    }
    printf("flow: %dx%d, %d passes: at most %.1f cells per step after %d steps\n", w, h, passes, fastest, steps);
    CHECK(!bad);
}

static float most(int what, int left, int right) {
    const float *c = flow_cells();
    float m = 0;
    int x, y;
    for (y = 0; y < H; y++) for (x = left; x < right; x++) m = fmaxf(m, fabsf(c[(y * W + x) * 4 + what]));
    return m;
}

/* Smoke in a wind to the right, over the edge, and then the same to the left. */
static void leaves(void) {
    int way, n;
    for (way = -1; way <= 1; way += 2) {
        FlowPush jet = { 32 - way * 26, 16, way * -0.3f, 0, 1, 4, 0 };
        FlowStep s = { .shiftX = way * 0.5f, .curl = 0.12f, .keep = 1, .passes = 8, .hold = 0.8f, .push = &jet, .count = 1 };
        int behind = way < 0 ? 0 : 48;
        flow_start(64, 32, 0, 0);
        for (n = 0; n < 1000; n++) {
            flow_step(&s);
            if (most(2, behind, behind + 16) > 0) break;
            /* In one step the pressure only gets as many cells far as it has passes. */
            if (!n) CHECK(most(0, behind, behind + 16) == 0 && most(1, behind, behind + 16) == 0);
        }
        CHECK(n == 1000);
        CHECK(most(2, 48 - behind, 64 - behind) > 0.5f);
        /* The further from where it is pushed, the slower: nothing pushes from outside. */
        CHECK(way < 0 ? most(0, 0, 8) < most(0, 16, 24) : most(0, 56, 64) < most(0, 40, 48));
        s.count = 0;
        for (n = 0; n < 1000; n++) flow_step(&s);
        CHECK(most(2, 0, 64) == 0);
    }
}

static void same(void) {
    static float first[64 * 32 * 4];
    int n;
    for (n = 0; n < 2; n++) {
        flow_start(64, 32, 0, 0);
        seed = 7;
        storm(301, 5);                          /* odd, for both arrays of the pressure */
        if (!n) memcpy(first, flow_cells(), sizeof first);
        else CHECK(!memcmp(first, flow_cells(), sizeof first));
        if (!n) storm(100, 8);                  /* what was before must not matter */
    }
    CHECK(most(2, 0, 64) > 0);
}

/* Not only little: numbers that are nearly nothing make it slow. */
static void still(void) {
    FlowPush once = { 32, 16, 1, 0.3f, 1, 5, 0 };
    FlowStep s = { .curl = 0.12f, .keep = 0.98f, .passes = 8, .hold = 0.8f, .push = &once, .count = 1 };
    int n;
    flow_start(64, 32, 0, 0);
    for (n = 0; n < 5000; n++, s.count = 0) flow_step(&s);
    CHECK(most(0, 0, 64) == 0 && most(1, 0, 64) == 0 && most(2, 0, 64) == 0);
}

int main(void) {
    seed = 1;
    bounded(64, 32, 10000, 8);
    bounded(64, 32, 2000, 2);
    bounded(128, 64, 1000, 24);
    bounded(256, 128, 200, 8);
    leaves();
    same();
    still();
    if (!failed) printf("flow: ok\n");
    return failed;
}
