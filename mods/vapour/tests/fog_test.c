/* cc -Imods/vapour/pc -Iport/include mods/vapour/tests/fog_test.c -o t -lm && ./t
 * Fog lies on the floors and nowhere else, and does not move by itself. Who goes through it takes some along; then
 * all of it comes back and is still again. Heat takes it away. It belongs to the level, not to the picture.
 * With a number: how long a step takes. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../pc/flow.c"

/* Two floors with a pit between them, the right one higher, and a wall at the end of it. And a ramp, or a roof. */
enum { WIDE = 94, HIGH = 91, LEFT = 38, RIGHT = 56, LOW = 70, UP = 64, WALL = 86, THERE = 30 };
static int failed;
#define CHECK(what) do { if (!(what)) { printf("fog: line %d: %s\n", __LINE__, #what); failed = 1; } } while (0)

static int slope;
static int wall(int x, int y) { return slope ? y >= 85 - (47 - abs(x - 47)) * slope / 100 : x < LEFT ? y >= LOW : x >= WALL ? 1 : x >= RIGHT && y >= UP; }
static void walls(int left) {
    static unsigned char solid_there[WIDE * HIGH];
    int x, y;
    for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) solid_there[y * WIDE + x] = (unsigned char)wall(x + left, y);
    flow_walls(solid_there);
}

/* As in mist.c, for cells of 4 pixels. */
static FlowFog castle = { .amount = 1.15f, .high = 13, .cell = 4, .left = 0, .weight = 0.035f, .drag = 0.05f, .back = 0.03f, .gone = 0.015f, .dry = 0.15f };
static FlowStep steady(void) {
    return (FlowStep){ .curl = 0.15f, .rest = 0.05f, .keep = 1, .passes = 8, .hold = 0.98f, .lift = 0.015f, .cool = 0.90f, .thin = SMOKE_GOES,
                       .hang = 0.50f, .fog = &castle };
}
static void begin(void) {
    castle.left = 0;
    flow_start(WIDE, HIGH, 0, 0);
    walls(0);
}
static float thick(int x, int y) { return flow_cells()[(y * WIDE + x) * 4 + 2]; }
static float sum(int l, int t, int r, int b) {
    float all = 0;
    int x, y;
    for (y = t; y < b; y++) for (x = l; x < r; x++) if (!wall(x, y)) all += thick(x, y);
    return all;
}
static float fastest(void) {
    float most = 0;
    int i;
    for (i = 0; i < WIDE * HIGH; i++) most = fmaxf(most, fmaxf(fabsf(flow_cells()[i * 4]), fabsf(flow_cells()[i * 4 + 1])));
    return most;
}
/* The largest difference from what was there. */
static float away(const float *was) {
    float most = 0;
    int i;
    for (i = 0; i < WIDE * HIGH; i++) most = fmaxf(most, fabsf(flow_cells()[i * 4 + 2] - was[i]));
    return most;
}

int main(void) {
    static float was[WIDE * HIGH];
    FlowStep s = steady();
    int i, n, x, y;
    /* It is there at once, on the floors, and lies still from the first step on. */
    begin();
    flow_step(&s);
    CHECK(sum(4, LOW - 14, LEFT - 4, LOW) > 60 && sum(RIGHT + 4, UP - 14, WALL, UP) > 60);
    CHECK(sum(0, 0, WIDE, UP - 26) == 0);
    CHECK(sum(LEFT + 6, 0, RIGHT - 6, HIGH) < 1);           /* the pit is clear */
    for (x = 4; x < LEFT - 6; x++) CHECK(thick(x, LOW - 1) > thick(x, LOW - 6) && thick(x, LOW - 6) > thick(x, LOW - 12));
    for (i = 0; i < WIDE * HIGH; i++) was[i] = flow_cells()[i * 4 + 2];
    for (n = 0; n < 300; n++) flow_step(&s);
    CHECK(fastest() == 0 && away(was) == 0);
    /* Somebody runs to the edge and leaps: some comes along, over the pit. */
    for (n = 0; n < 24; n++) {
        FlowPush p = { 12 + n * 1.5f, LOW - 4 - (n > 16 ? n - 16 : 0), 0.6f, 0, 0.10f, 4 };
        s.push = &p;
        s.count = 1;
        flow_step(&s);
    }
    s.count = 0;
    CHECK(sum(LEFT + 4, 0, RIGHT - 4, HIGH) > 2);
    CHECK(away(was) > 0.2f);
    for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) CHECK(thick(x, y) >= (wall(x, y) ? -1 : 0) && thick(x, y) < 1.5f);
    /* And all is still again. In pixels per step: cells of 4. */
    for (n = 1; n <= 500; n++) {
        flow_step(&s);
        if (n % 100 == 0) printf("fog: %d steps later: %.4f pixels per step, thickness %.4f from rest\n", n, fastest() * 4, away(was));
    }
    CHECK(fastest() * 4 < 0.02f && away(was) < 0.02f);
    /* A flame takes it away, and it comes back. */
    {
        FlowFire f = { 14, LOW - 10, 22, LOW - 2, 1, 0.25f, 0.09f, 1 };
        s.fires = &f;
        s.fireCount = 1;
        for (n = 0; n < 40; n++) flow_step(&s);
        s.fireCount = 0;
        CHECK(thick(18, LOW - 6) < was[(LOW - 6) * WIDE + 18] * 0.5f);
        for (n = 0; n < 500; n++) flow_step(&s);
        CHECK(away(was) < 0.03f);
    }
    /* The picture goes on: where it was, it still is; and what is new has its fog at once. */
    begin();
    flow_step(&s);
    for (i = 0; i < THERE; i++) {
        flow_move(1, 0);
        castle.left++;
        walls(castle.left);
        flow_step(&s);
    }
    for (y = 0; y < HIGH; y++) for (x = 8; x < WIDE - THERE - 8; x++) CHECK(fabsf(thick(x, y) - was[y * WIDE + x + THERE]) < 0.01f);
    CHECK(fastest() * 4 < 0.05f);
    /* On a ramp it lies, from a roof it runs off, also at its top. */
    for (slope = 50; slope <= 100; slope += 50) {
        float all;
        begin();
        flow_step(&s);
        all = sum(10, 0, WIDE - 10, HIGH);
        CHECK(slope == 50 ? all > 200 : all < 10);
    }
    slope = 0;
    begin();
    {
        clock_t from = clock(), then;
        for (n = 0; n < 2000; n++) flow_step(&s);
        then = clock();
        for (n = 0; n < 2000; n++) {            /* to and fro */
            int way = n / 20 % 2 ? -1 : 1;
            flow_move(way, 0);
            castle.left += way;
            walls(castle.left);
            flow_step(&s);
        }
        printf("fog: %.3f ms a step, %.3f while the picture moves\n", (then - from) * 1000.0 / CLOCKS_PER_SEC / 2000,
               (clock() - then) * 1000.0 / CLOCKS_PER_SEC / 2000);
    }
    if (!failed) printf("fog: ok\n");
    return failed;
}
