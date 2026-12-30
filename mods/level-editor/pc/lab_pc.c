/* =============================================================================
 * lab_pc.c  --  the stage where he is measured, and what came out: lab.h
 * ========================================================================== */
#define _GNU_SOURCE
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "editor.h"
#include "game_files.h"
#include "lab.h"
#include "maps.h"
#include "port_runtime.h"
#include "stage.h"

extern char **environ;
enum { FLOOR = 20, DEEP = 100, WALL = 0x65, FLAT = 1, POLE = 0x7D, SHAFT = 0x53, TILE = 16, THING_ROW = 40, BAY = 30 };

static void block(Stage *s, int x0, int y0, int x1, int y1, int kind) {
    int x, y;
    for (y = y0; y < y1; y++) for (x = x0; x < x1; x++) stage_set_kind(s, x, y, kind);
}
static void place(int what, int x, int y, int edge, int arg) {
    if (g_labPlaceCount == LAB_PLACES) return;
    g_labPlaces[g_labPlaceCount++] = (LabPlace){ what, x, y, edge, arg, 0 };
}
/* How high the shafts of this map are, each height once. */
static int shafts(const Stage *s, int *to) {
    int x, y, i, n = 0, high;
    for (x = 0; x < s->header.width; x++) for (y = 0; y < s->header.height; y++) {
        int from = y;
        while (y < s->header.height && stage_kind_at(s, x, y) == SHAFT) y++;
        if (y == from) continue;
        high = y - from > LAB_TALLEST ? LAB_TALLEST : y - from;
        for (i = 0; i < n && to[i] != high; i++) { }
        if (i == n && n < LAB_LIFTS) to[n++] = high;
    }
    return n;
}
static int asks(const StageObject *o) {     /* not the bonus exits: they do nothing for who has not found enough */
    int layer = o->layer & 15;
    return layer >= 1 && layer <= 3 && !(layer == 2 && o->type >= 43 && o->type <= 44);
}
static int in_the_air(const Stage *s, const StageObject *o) {
    int y;
    for (y = o->y / TILE - 1; y <= o->y / TILE + 2; y++) if (stage_kind_at(s, o->x / TILE, y) > 0) return 0;
    return 1;
}
static Stage *build(const Stage *map) {
    const StageObject *of[LAB_THINGS];
    int air[LAB_THINGS], things = 0, lifts[LAB_LIFTS], liftCount = shafts(map, lifts), i, k, x, thin, wide = 400 + liftCount * 60, n;
    Stage *own = map_base(map->map.base, map->map.part);    /* and what its level has: the next map will ask for that */
    MapPath still = { PATH_ACROSS, 1, 0, 1, 0, { { 0 } } }, goes = { PATH_ACROSS, 200, 0, 2, 0, { { 0 } } };
    Stage *s;
    for (n = 0; n < 2; n++) for (i = 0; (n ? own : map) && i < (n ? own : map)->objectCount; i++) {
        const StageObject *o = &(n ? own : map)->objects[i];
        for (k = 0; k < things && (of[k]->type != o->type || (of[k]->layer & 15) != (o->layer & 15)); k++) { }
        if (k < things || !asks(o) || things == LAB_THINGS || wide + (things + 1) * BAY > MAP_WIDE) continue;
        air[things] = in_the_air(n ? own : map, o);
        of[things++] = o;
    }
    wide += things * BAY;
    s = map_new(map->map.base, map->map.part, wide, DEEP + 4);
    if (!s) { stage_close(own); return NULL; }
    s->zoneCount = 0;                       /* some end the stage */
    s->header.startX = 6;
    s->header.startY = FLOOR - 6;
    block(s, 0, DEEP, wide, DEEP + 1, WALL);
    g_labPlaceCount = 0;
    /* A ledge over nothing. */
    block(s, 2, FLOOR, 40, FLOOR + 1, WALL);
    place(TRY_RUN, 10 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_TAP, 10 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_FALL, 10 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_WALK, 10 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_STEP, 10 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_LATE, 26 * TILE, FLOOR * TILE - 1, 40 * TILE, 0);
    place(TRY_LATE, 26 * TILE, FLOOR * TILE - 1, 40 * TILE, 1);
    /* Low ceilings, the lowest first: he only jumps where he can stand. */
    for (i = 0, x = 90; i < 4; i++, x += 40) {
        block(s, x, FLOOR, x + 7, FLOOR + 1, WALL);
        block(s, x, FLOOR - 5 - i, x + 12, FLOOR - 2 - i, WALL);
        place(TRY_BUMP, (x + 3) * TILE, FLOOR * TILE - 1, (FLOOR - 2 - i) * TILE, 0);
    }
    /* Passages, the highest first. */
    for (i = 6; i > 0; i--) {
        int row = 8 + (6 - i) * 14;
        block(s, 250, row, 280, row + 1, WALL);
        block(s, 260, row - 7, 264, row - i, WALL);
        place(TRY_BODY, 254 * TILE, row * TILE - 1, 266 * TILE, i * TILE);
    }
    block(s, 290, 30, 300, 31, WALL);
    place(TRY_GRAB, 0, 30 * TILE, 290 * TILE, 0);
    for (thin = 1; thin < 0x3C && (port_editor_slope(thin, 0) != 15 || port_editor_slope(thin, 8) != 15 || port_editor_slope(thin, 15) != 15); thin++) { }
    block(s, 330, 60, 345, 61, thin);
    place(TRY_SINK, 337 * TILE, 60 * TILE, 0, 0);
    block(s, 310, 10, 311, 30, POLE);
    place(TRY_POLE, 310 * TILE + 8, 14 * TILE, 0, 0);
    for (i = 0, x = 370; i < liftCount; i++, x += 60) {
        block(s, x, 98 - lifts[i], x + 1, 98, SHAFT);
        block(s, x, 98, x + 1, 99, WALL);
        place(TRY_LIFT, x * TILE + 8, 97 * TILE, 0, lifts[i]);
    }
    for (x += 15, i = 0; i < things; i++, x += BAY) {
        StageObject o = *of[i];
        int hovers, leaves = (o.layer & 15) == 2 && o.type == 42, px = x * TILE + 8, py = THING_ROW * TILE, dx = px - o.x, dy = py - o.y;
        o.x = (short)px; o.y = (short)py;
        o.l = (short)(o.l + dx); o.r = (short)(o.r + dx); o.t = (short)(o.t + dy); o.b = (short)(o.b + dy);
        if (path_kind(&o) != PATH_NEVER || leaves) o.group = 0;     /* an exit to nowhere */
        s->from[s->objectCount] = -1;
        s->objects[s->objectCount] = o;
        s->objectCount++;
        if (path_kind(&o) == PATH_FLIES) path_new(s, &s->objects[s->objectCount - 1], (o.layer & 15) == 3 && (o.type == 15 || o.type == 35 || o.type == 55) ? &goes : &still);     /* a step platform drops at the end of its way */
        hovers = leaves || (o.layer & 15) == 2 || path_kind(&o) == PATH_FLIES || air[i];
        if (!hovers) block(s, x - 2, THING_ROW, x + 3, THING_ROW + 1, FLAT);
        place(leaves ? TRY_EXIT : TRY_THING, px, py, 0, i);
        g_labPlaces[g_labPlaceCount - 1].hovers = hovers;
        printf("lab is %d %d %d\n", i, o.layer & 15, o.type);
    }
    stage_close(own);
    return s;
}
int lab_begin(const char *path) {
    char why[200];
    Stage *map = map_load(path, why, sizeof(why)), *s;
    if (!map) { port_log("measure: %s", why); return 0; }
    s = build(map);
    stage_close(map);
    if (!s) return 0;
    map_use(s, "");
    stage_close(s);
    g_labOn = 1;
    g_labForm = getenv("PORT_LAB_FORM") ? atoi(getenv("PORT_LAB_FORM")) : LAB_PLAIN;
    port_map_start();
    return 1;
}

/* ---- the other side ---- */
static LabArc *named(Lab *lab, const char *name, int arg) {
    if (!strcmp(name, "run")) return &lab->run;
    if (!strcmp(name, "tap")) return &lab->tap;
    if (!strcmp(name, "walk")) return &lab->walk;
    if (!strcmp(name, "step")) return &lab->step;
    if (!strcmp(name, "fall")) return &lab->fall;
    if (!strcmp(name, "bump")) return &lab->bump;
    if (!strcmp(name, "pole")) return &lab->pole;
    if (strcmp(name, "lift") || lab->liftCount == LAB_LIFTS) return NULL;
    lab->liftRows[lab->liftCount] = arg;
    return &lab->lift[lab->liftCount++];
}
static void read_arc(LabArc *a, const char *p, int count) {
    int x, y, n;
    a->count = 0;
    while (a->count < count && a->count < LAB_STEPS && sscanf(p, " %d,%d%n", &x, &y, &n) == 2) {
        a->x[a->count] = (short)x;
        a->y[a->count++] = (short)y;
        p += n;
    }
}
static void hear(Lab *lab, char *line) {
    char name[16];
    int a, b, c, d, e, f, gl, gr, gy, deep, turns, n = 0;
    if (strncmp(line, "lab ", 4)) return;
    line += 4;
    if (!strncmp(line, "kinds ", 6)) {
        for (a = 0; a < 256 && line[6 + a]; a++) { lab->solid[a] = line[6 + a] == 's'; lab->deadly[a] = line[6 + a] == 'x'; }
    } else if (sscanf(line, "arc %15s %d %d%n", name, &a, &b, &n) == 3 && n) {
        LabArc *to = named(lab, name, a);
        if (to) read_arc(to, line + n, b);
    } else if (sscanf(line, "is %d %d %d", &a, &b, &c) == 3) {
        if (a == lab->thingCount && a < LAB_THINGS) { lab->thing[a].layer = b; lab->thing[a].type = c; lab->thingCount++; }
    } else if (sscanf(line, "bounce %d lab arc %d %d%n", &a, &b, &c, &n) == 3 && n) {
        if (a >= 0 && a < lab->thingCount && b >= 0 && b < LAB_BOUNCES) read_arc(&lab->thing[a].up[b], line + n, c);
    } else if (sscanf(line, "thing %d %d %d %d %d %d %d %d %d %d %d", &a, &b, &c, &d, &e, &f, &gl, &gr, &gy, &deep, &turns) == 11) {
        if (a >= 0 && a < lab->thingCount) { LabThing *t = &lab->thing[a]; t->how = b; t->lasting = c; t->l = (short)d; t->r = (short)e; t->y = (short)f; t->gives = gl <= gr; t->gl = (short)gl; t->gr = (short)gr; t->gy = (short)gy; t->deep = (short)deep; t->turns = turns; }
    } else if (sscanf(line, "head %d", &a) == 1) lab->head = a;
    else if (sscanf(line, "late %d %d", &a, &b) == 2) *(a ? &lab->lateWalk : &lab->late) = b;
    else if (sscanf(line, "body %d", &a) == 1) lab->body = a;       /* the lowest is the last */
    else if (sscanf(line, "grab %d", &a) == 1) lab->grab = a;
    else if (sscanf(line, "deep %d", &a) == 1) lab->grabDeep = a;
    else if (sscanf(line, "sink %d", &a) == 1) lab->sink = a;
    else if (!strcmp(line, "done")) lab->ok = 1;
}
/* The same program with that map, by the original's rules: a map that is sent to somebody has to work for them. */
static int ask(const char *path, Lab *lab, int form) {
    char as[32];
    static char line[8192];
    char *env[600], own[4300];
    char *args[] = { own, "--measure", (char *)path, 0 };
    posix_spawn_file_actions_t files;
    int ends[2], i, n = 0, bad, fill = 0, state;
    pid_t pid;
    time_t late = time(NULL) + 60;
    ssize_t got = readlink("/proc/self/exe", own, sizeof(own) - 1);
    if (got <= 0) return 0;
    own[got] = 0;
    for (i = 0; environ[i] && n < 597; i++) if (strncmp(environ[i], "PORT_", 5) || !strncmp(environ[i], "PORT_CONFIG=", 12)) env[n++] = environ[i];
    env[n++] = "PORT_CLASSIC=1";
    snprintf(as, sizeof(as), "PORT_LAB_FORM=%d", form);
    env[n++] = as;
    env[n] = 0;
    if (pipe2(ends, O_CLOEXEC)) return 0;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, ends[1], 1);
    posix_spawn_file_actions_addopen(&files, 2, getenv("PORT_LAB_LOG") ? getenv("PORT_LAB_LOG") : "/dev/null", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    bad = posix_spawn(&pid, own, &files, 0, args, env);
    posix_spawn_file_actions_destroy(&files);
    close(ends[1]);
    if (bad) { close(ends[0]); return 0; }
    for (;;) {
        struct pollfd wait = { ends[0], POLLIN, 0 };
        char c[2048];
        ssize_t k;
        if (poll(&wait, 1, 1000) == 0) { if (time(NULL) > late) { kill(pid, SIGKILL); break; } continue; }
        k = read(ends[0], c, sizeof(c));
        if (k <= 0) break;
        for (i = 0; i < k; i++) {
            if (c[i] == '\n') { line[fill] = 0; hear(lab, line); fill = 0; }
            else if (fill < (int)sizeof(line) - 1) line[fill++] = c[i];
        }
    }
    close(ends[0]);
    waitpid(pid, &state, 0);
    return lab->ok;
}

const LabThing *lab_thing(const Lab *lab, int layer, int type) {
    int i;
    for (i = 0; i < lab->thingCount; i++) if (lab->thing[i].layer == (layer & 15) && lab->thing[i].type == type) return &lab->thing[i];
    return NULL;
}
static int knows(const Lab *lab, const Stage *map) {
    int i, k, shaft[LAB_LIFTS], n;
    if (strcmp(lab->base, map->map.base) || lab->part != map->map.part) return 0;
    for (i = 0; i < map->objectCount; i++) if (asks(&map->objects[i]) && !lab_thing(lab, map->objects[i].layer, map->objects[i].type) && lab->thingCount < 20) return 0;
    n = shafts(map, shaft);
    for (i = 0; i < n; i++) {
        for (k = 0; k < lab->liftCount && lab->liftRows[k] != shaft[i]; k++) { }
        if (k == lab->liftCount) return 0;
    }
    return 1;
}
const Lab *lab_of(const Stage *map) {
    static Lab *known[24];
    static int next, broken;
    char path[] = "/tmp/skullmonkeys-lab-XXXXXX";
    int i, f;
    Lab *lab;
    if (!map->map.on || g_portJob || broken > 2) return NULL;
    for (i = 0; i < 24; i++) if (known[i] && knows(known[i], map)) return known[i];
    lab = calloc(1, sizeof(*lab));
    strcpy(lab->base, map->map.base);
    lab->part = map->map.part;
    f = mkstemp(path);
    if (f < 0) { free(lab); return NULL; }
    close(f);
    if (!map_save(map, path) || !ask(path, lab, 0)) {
        port_log("lab: %s %d could not be measured", lab->base, lab->part);
        broken++;
        free(lab);
        lab = NULL;
    }
    for (i = 0; lab && i < lab->thingCount; i++) {
        int form = lab->thing[i].turns;
        if (!form || lab->as[form]) continue;
        lab->as[form] = calloc(1, sizeof(*lab));
        if (!ask(path, lab->as[form], form)) lab->as[form]->ok = 0;
    }
    unlink(path);
    if (!lab) return NULL;
    for (i = 0; known[next] && i < LAB_FORMS; i++) free(known[next]->as[i]);
    free(known[next]);
    known[next] = lab;
    next = (next + 1) % 24;
    return lab;
}
