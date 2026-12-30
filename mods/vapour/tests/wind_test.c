/* cc -Imods/vapour/pc -Iport/include mods/vapour/tests/wind_test.c -o t -lm && ./t
 * Wind with walls, and grains in it: there are eddies behind a pillar, a gap is windier, nothing
 * goes through a wall, no grain ends in one, and the same start gives the same. With a number:
 * so many grains, and how long a step takes. */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../pc/flow.c"
#include "../pc/grains.c"
int flakes_any(unsigned any, Flake *out) { return (void)any, (void)out, 0; }        /* no pictures of flakes here: all are dots */

enum { WIDE = 96, HIGH = 72, CELL = 4 };
static unsigned char walls[WIDE * HIGH];
static int failed, camera;              /* cells the camera has gone to the right */
#define CHECK(what) do { if (!(what)) { printf("wind: line %d: %s\n", __LINE__, #what); failed = 1; } } while (0)

/* The floor, a pillar standing on it, a ledge over it, a closed room, and a slope of whole cells. */
static int wall(int x, int y) {
    if (y >= 64) return 1;
    if (x >= 28 && x < 36 && y >= 38) return 1;
    if (x >= 24 && x < 44 && y >= 18 && y < 24) return 1;
    if (x >= 70 && x < 82 && y >= 4 && y < 16) return !(x > 71 && x < 80 && y > 5 && y < 14);
    return x >= 60 && x < 70 && y >= 64 - (x - 60) / 2;
}
static int blocked(int x, int y) { return wall(x >> 2, y >> 2); }
static void speed(float x, float y, float *dx, float *dy) {
    int cx = (int)(x / CELL) - camera, cy = (int)(y / CELL);
    const float *c = flow_cells() + (cy * WIDE + cx) * 4;
    *dx = *dy = 0;
    if (cx < 0 || cy < 0 || cx >= WIDE || cy >= HIGH) return;
    *dx = c[0] * CELL;
    *dy = c[1] * CELL;
}
static void set_walls(void) {
    int x, y;
    for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) walls[y * WIDE + x] = (unsigned char)wall(x + camera, y);
    flow_walls(walls);
}
static const float *cell(int x, int y) { return flow_cells() + (y * WIDE + x) * 4; }

static FlowStep steady(float wind) { return (FlowStep){ .curl = 0.2f, .keep = 0.985f, .passes = 8, .hold = 0.98f, .windX = wind }; }

static void eddies(void) {
    FlowStep s = steady(0.5f);
    int n, x, y, back = 0, bad = 0;
    float gap = 0, way = 0;
    camera = 0;
    flow_start(WIDE, HIGH, 0.5f, 0);
    set_walls();
    for (n = 0; n < 1500; n++) {
        flow_step(&s);
        if (n < 500) continue;
        for (y = 40; y < 62; y++) for (x = 37; x < 58; x++) back += cell(x, y)[0] < -0.05f;
        gap += cell(32, 30)[0];
        way += cell(6, 30)[0];
        for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) {
            const float *c = cell(x, y);
            if (!(fabsf(c[0]) <= 2 * REACH && fabsf(c[1]) <= 2 * REACH)) bad++;
            /* Nothing goes into a wall, or out of it, or lies in it. */
            if (wall(x, y) && (c[0] != 0 || c[1] != 0 || c[2] != -1)) bad++;
            if (x + 1 < WIDE && wall(x + 1, y) && c[0] != 0) bad++;
            if (y + 1 < HIGH && wall(x, y + 1) && c[1] != 0) bad++;
        }
    }
    printf("wind: %.0f%% of the air behind the pillar goes back; in the gap %.2f, before it %.2f\n", back / 1000.0f / (22 * 21) * 100, gap / 1000, way / 1000);
    CHECK(back > 1000 * 22 * 21 / 10);
    CHECK(gap > way * 1.3f);
    CHECK(!bad);
}

/* Smoke, blown at the closed room and away in it as hard as it goes, does not get in or out. */
static void closed(void) {
    int in, n, x, y;
    for (in = 0; in < 2; in++) {
        FlowPush jet = { in ? 76 : 64, 10, 3, 0.5f, 1, in ? 2 : 5, 0 };
        FlowStep s = steady(1);
        float outside = 0, inside = 0;
        s.push = &jet;
        s.count = 1;
        camera = 0;
        flow_start(WIDE, HIGH, 1, 0);
        set_walls();
        for (n = 0; n < 600; n++) {
            jet.dy = -jet.dy;
            flow_step(&s);
        }
        for (y = 0; y < HIGH; y++) for (x = 0; x < WIDE; x++) {
            if (cell(x, y)[2] < 0) continue;
            float *to = x > 71 && x < 80 && y > 5 && y < 14 ? &inside : &outside;
            *to += cell(x, y)[2];
        }
        CHECK(in ? outside == 0 && inside > 1 : inside == 0 && outside > 1);
    }
}

static unsigned hash(unsigned h, const void *p, size_t n) {
    const unsigned char *c = p;
    while (n--) h = (h ^ *c++) * 16777619u;
    return h;
}

/* All kinds, in gusts and bursts, with a camera that goes back and forth over the walls. */
static unsigned blow(int kind, int count, int steps) {
    unsigned h = 2166136261u;
    int n, i, x, y, in = 0, far = 0, twice = 0, most = 0;
    camera = 0;
    flow_start(WIDE, HIGH, 0, 0);
    set_walls();
    grains_reset();
    for (n = 0; n < steps; n++) {
        int to = abs(n / 2 % 60 - 30) * 2 / 3;
        FlowPush burst = { 50, 58, 0, 0, 0.5f, 7, n % 97 > 90 ? 1.0f : 0 };
        FlowStep s = steady(n / 150 % 3 * 0.6f - 0.3f);
        GrainAir a = { .speed = speed, .blocked = blocked, .r = 0, .b = HIGH * CELL };
        s.push = &burst;
        s.count = burst.burst > 0;
        flow_move(to - camera, 0);
        camera = to;
        set_walls();
        flow_step(&s);
        a.l = camera * CELL;
        a.r = a.l + WIDE * CELL;
        a.windX = s.windX * CELL;
        grains_step(&a, kind, count);
        for (i = 0; grains_at(i, &x, &y); i++) {
            in += blocked(x, y) && x >= a.l && x < a.r && y >= 0;
            far += x < a.l - 1 || x > a.r || y < -1 || y > a.b;
        }
        CHECK(i == count);
        if (grains_lying() > most) most = grains_lying();
        if (n % 50 == 0) h = hash(h, grains, sizeof *grains * have);
    }
    for (i = 0; i < have; i++) if (grains[i].lies && !(WORD((int)grains[i].x, (int)grains[i].y) & BIT((int)grains[i].x))) twice++;
    for (n = y = 0; y < AREA; y++) for (x = 0; x < AREA; x++) n += taken[y][x / 32] >> (x & 31) & 1;
    CHECK(!in);
    CHECK(!far);
    CHECK(!twice && n == lying);        /* each has a place of its own */
    /* Of some kinds a share is dust, which may always lie. */
    CHECK(most > 0 && most <= count * (grain_kinds[kind].lie + grain_kinds[kind].dust + 1) / 100);
    return h;
}

/* In still air a handful makes a heap, no steeper than its kind allows, and then does not move. */
static void heap(void) {
    static short before[600];
    GrainAir a = { .speed = speed, .blocked = blocked, .r = 384, .b = 288 };
    FlowStep s = steady(0);
    int n, i, x, y, moved = 0;
    camera = 0;
    flow_start(WIDE, HIGH, 0, 0);
    set_walls();
    grains_reset();
    for (n = 0; n < 3000; n++) {
        flow_step(&s);
        grains_step(&a, 1, 600);
        if (n == 2000) for (i = 0; i < 600; i++) before[i] = grains[i].lies ? (short)grains[i].x : -1;
    }
    for (i = 0; i < 600; i++) {
        if (!grains[i].lies) continue;
        grains_at(i, &x, &y);
        CHECK(full(x, y + 1));
        moved += before[i] >= 0 && before[i] != x;
    }
    CHECK(lying > 200);
    CHECK(moved < 30);
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec * 1e-6;
}

int main(int argc, char **argv) {
    int k;
    if (argc > 1) {
        FlowStep s = steady(0.4f);
        GrainAir a = { .speed = speed, .blocked = blocked, .r = 384, .b = 288, .windX = 1.6f };
        double t[3], air = 0, grain = 0;
        flow_start(WIDE, HIGH, 0.4f, 0);
        set_walls();
        for (k = 0; k < 2000; k++) {
            t[0] = now();
            flow_step(&s);
            t[1] = now();
            grains_step(&a, 1, atoi(argv[1]));
            t[2] = now();
            air += t[1] - t[0];
            grain += t[2] - t[1];
        }
        printf("%s grains, %d lie: air %.3f ms, grains %.3f ms\n", argv[1], lying, air / 2000, grain / 2000);
        return 0;
    }
    eddies();
    closed();
    for (k = 1; k < GRAIN_KINDS; k++) {
        unsigned first = blow(k, 1500, 1200);
        CHECK(first == blow(k, 1500, 1200));
    }
    heap();
    if (!failed) printf("wind: ok\n");
    return failed;
}
