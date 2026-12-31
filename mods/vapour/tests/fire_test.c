/* cc -Imods/vapour/pc -Iport/include mods/vapour/tests/fire_test.c -o t -lm && ./t
 * Hot air and smoke: they rise, do not get through a ceiling but along it, a blast lifts the grains that lie
 * there, and all of it cools and ends. With a number: how long a step takes, without a fire, with a small one,
 * and with one as high as the picture, over so many steps. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../pc/flow.c"
#include "../pc/grains.c"
int flakes_any(unsigned any, Flake *out) { return (void)any, (void)out, 0; }        /* no pictures of flakes here: all are dots */

enum { WIDE = 94, HIGH = 76, CELL = 4, FLOOR = 60, CEILING = 24 };
static int failed, ceiling;
#define CHECK(what) do { if (!(what)) { printf("fire: line %d: %s\n", __LINE__, #what); failed = 1; } } while (0)

static int wall(int x, int y) { return (void)x, y >= FLOOR || (ceiling && y >= CEILING - 3 && y < CEILING); }
static int blocked(int x, int y) { return wall(x >> 2, y >> 2); }
static void speed(float x, float y, float *dx, float *dy) {
    int cx = (int)(x / CELL), cy = (int)(y / CELL);
    const float *c = flow_cells() + (cy * WIDE + cx) * 4;
    *dx = *dy = 0;
    if (cx < 0 || cy < 0 || cx >= WIDE || cy >= HIGH) return;
    *dx = c[0] * CELL;
    *dy = c[1] * CELL;
}
static void room(int under) {
    static unsigned char walls[WIDE * HIGH];
    int x, y;
    ceiling = under;
    flow_start(WIDE, HIGH, 0, 0);
    for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) walls[y * WIDE + x] = (unsigned char)wall(x, y);
    flow_walls(walls);
}

/* As in mist.c, for cells of 4 pixels. */
static FlowStep steady(const FlowFire *f) {
    return (FlowStep){ .curl = 0.25f, .keep = 0.98f, .passes = 8, .hold = 0.98f, .fires = f, .fireCount = f != 0,
                       .lift = 0.015f, .cool = 0.90f, .thin = SMOKE_GOES, .hang = 0.50f };
}
/* As a small vent of the Boiler: its top is between two cells. */
static const FlowFire vent = { 38, 38.7f, 54, FLOOR, 1, 1.75f, 0.30f, 0.45f };

/* Sums of heat or soot (what: 0, 1) in some rows; -1 if there is anything that is no number, or in a wall. */
static float sum(int what, int t, int b) {
    int box[4], x, y;
    float all = 0;
    const float *c = flow_fumes(box);
    if (!c) return 0;
    for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) {
        float v = c[(y * WIDE + x) * 4 + what];
        if (!(v >= 0 && v <= 1.01f) || (v > 0 && wall(x, y))) return -1;
        if (v > 0.02f && (x < box[0] || x >= box[2] || y < box[1] || y >= box[3])) return -1;
        if (y >= t && y < b) all += v;
    }
    return all;
}
static int until_gone(int most) {
    FlowStep s = steady(0);
    int n, box[4];
    for (n = 0; n < most && flow_fumes(box); n++) flow_step(&s);
    return n;
}

static void rises(void) {
    FlowStep s = steady(&vent);
    FlowFire warm = { 38, 50.3f, 46, 58, 0.2f, 0.25f, 0, 0 };        /* no smoke from it, as the warning puff */
    int n, gone;
    float dx, dy, all = 0;
    room(0);
    for (n = 0; n < 60; n++) {
        flow_step(&s);
        CHECK(sum(0, 0, HIGH) > 0 && sum(1, 0, HIGH) > 0);
    }
    speed(46 * CELL, 36 * CELL, &dx, &dy);
    CHECK(dy < -1);                                     /* over the flame */
    CHECK(sum(1, 0, 38) > 5);
    CHECK(sum(1, 0, 8) == 0);                           /* not any higher */
    gone = until_gone(1000);
    printf("fire: the smoke is gone after %d steps\n", gone);
    CHECK(gone > 100 && gone < 200);
    /* The eddies are kept alive, so the air never stands quite still, but it only creeps. In the game nothing is
     * worked out any more by now, see nothing() in mist.c. */
    s = steady(0);
    for (n = 0; n < 500; n++) flow_step(&s);
    CHECK(until_gone(1) == 0);
    for (n = 0; n < WIDE * HIGH; n++) all += hypotf(flow_cells()[n * 4], flow_cells()[n * 4 + 1]) * CELL;
    CHECK(all / (WIDE * HIGH) < 0.3f);

    room(0);
    s = steady(&warm);
    for (n = 0; n < 60; n++) flow_step(&s);
    CHECK(sum(0, 0, HIGH) > 0 && sum(1, 0, HIGH) == 0);
    CHECK(until_gone(1000) < 100);
}

static void under_ceiling(void) {
    FlowStep s = steady(&vent);
    int n, x, box[4], wide = 0;
    const float *c;
    room(1);
    for (n = 0; n < 150; n++) flow_step(&s);
    CHECK(sum(1, 0, CEILING) == 0 && sum(0, 0, CEILING) == 0);
    c = flow_fumes(box);
    for (x = 0; x < WIDE; x++) wide += c[(CEILING * WIDE + x) * 4 + 1] > 0.02f;
    CHECK(wide > vent.r - vent.l);                      /* along it, on both sides */
    CHECK(until_gone(1000) < 300);
}

static void scroll_away(void) {
    FlowFire other = { 8, 10, 15, 18, 1, 1, 0.3f, 0.4f };
    FlowStep s = steady(&vent);
    int box[4];
    room(0);
    flow_step(&s);
    CHECK(sum(1, 30, HIGH) > 0);
    flow_move(WIDE - 1, -2);
    s = steady(0);
    flow_step(&s);
    CHECK(!flow_fumes(box));
    s = steady(&other);
    for (int i = 0; i < 3; i++) {
        flow_step(&s);
        CHECK(sum(1, 0, 25) > 0);
        CHECK(sum(0, 30, HIGH) == 0 && sum(1, 30, HIGH) == 0);
    }
}

static int aloft(void) {
    int i, x, y, n = 0;
    for (i = 0; grains_at(i, &x, &y); i++) n += !grains[i].lies && y < 45 * CELL && x > 34 * CELL && x < 58 * CELL;
    return n;
}
static void lifts(void) {
    GrainAir a = { .speed = speed, .blocked = blocked, .r = WIDE * CELL, .b = HIGH * CELL };
    FlowStep s = steady(0);
    int n, before, after, lay;
    room(0);
    grains_reset();
    for (n = 0; n < 1500; n++) {
        flow_step(&s);
        grains_step(&a, 1, 2000);
    }
    before = aloft();
    lay = grains_lying();
    s = steady(&vent);
    for (n = 0; n < 25; n++) {
        flow_step(&s);
        grains_step(&a, 1, 2000);
    }
    after = aloft();
    printf("fire: %d grains in the air over the vent, %d after the blast\n", before, after);
    CHECK(lay > 500 && after > before + 50);
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec * 1e-6;
}
static void time_it(int steps) {
    static const FlowFire jet = { 50, 6, 82, 66, 0.9f, 1.25f, 0.06f, 0.9f };
    const FlowFire *all[] = { 0, &vent, &jet };
    int k, n;
    for (k = 0; k < 3; k++) {
        FlowStep s = steady(all[k]);
        double from;
        room(0);
        for (n = 0; n < 200; n++) flow_step(&s);
        from = now();
        for (n = 0; n < steps; n++) flow_step(&s);
        printf("%s: %.3f ms\n", k == 0 ? "no fire" : k == 1 ? "a vent" : "a jet", (now() - from) / steps);
    }
}

int main(int argc, char **argv) {
    if (argc > 1) return time_it(atoi(argv[1])), 0;
    rises();
    under_ceiling();
    scroll_away();
    lifts();
    if (!failed) printf("fire: ok\n");
    return failed;
}
