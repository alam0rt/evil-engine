/* platforms.c  --  platforms as things of a map: put, moved, joined and taken away. See maps.h. */
#include <stdlib.h>
#include <string.h>

#include "joiner.h"
#include "maps.h"
#include "stage.h"

typedef struct MapPlatform MapPlatform;
enum { WIDEST = JOIN_WIDE - 30 };               /* joiner_make makes no wider one */

Joiner *platform_joiner(const Stage *s) {
    static Joiner *j;
    static char id[8];
    static int part;
    StageLevel levels[32];
    Stage *base = NULL;
    const char *want = !s->map.on ? s->id : s->map.look[0] ? s->map.look : s->map.base;
    int i, n, wantPart = !s->map.on ? s->stage : s->map.look[0] ? s->map.lookPart : s->map.part;
    if (!strcmp(id, want) && part == wantPart) return j;
    joiner_free(j);
    j = NULL;
    strcpy(id, want);
    part = wantPart;
    n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, id)) base = stage_open(i, part);
    if (base) j = joiner_new(base);
    stage_close(base);
    return j;
}

void platform_remove(Stage *s, Joiner *j, int i) {
    MapPlatform was = s->map.platforms[i];
    unsigned char *gone = calloc((size_t)s->header.width * (size_t)s->header.height + 1, 1);
    Platform p;
    int k;
    joiner_make(j, was.width, was.look, &p);
    joiner_take(j, &p, s, was.x, was.y, gone);
    s->map.platforms[i] = s->map.platforms[--s->map.platformCount];
    for (k = 0; k < s->map.platformCount; k++) {        /* what was behind it */
        const MapPlatform *o = &s->map.platforms[k];
        enum { ROOM = JOIN_BESIDE * 2 };
        if (o->x > was.x + was.got + ROOM || o->x + o->got + ROOM < was.x || abs(o->y - was.y) > JOIN_ROWS) continue;
        joiner_make(j, o->width, o->look, &p);
        joiner_put_back(j, &p, s, o->x, o->y, gone);
    }
    free(gone);
}

int platform_add(Stage *s, Joiner *j, int x, int y, int width, int look) {
    MapPlatform n = { (short)x, (short)y, (short)width, 0, look };
    Platform p;
    int i;
    if (s->map.platformCount == STAGE_PLATFORMS || width < 1) return -1;
    if (n.width > WIDEST) n.width = WIDEST;
    for (i = 0; i < s->map.platformCount; i++) {
        const MapPlatform *o = &s->map.platforms[i];
        int l = o->x < n.x ? o->x : n.x, r = o->x + o->got > n.x + n.width ? o->x + o->got : n.x + n.width;
        if (o->y != n.y || o->x > n.x + n.width || o->x + o->got < n.x || r - l > WIDEST) continue;
        n.x = (short)l;
        n.width = (short)(r - l);
        platform_remove(s, j, i);
        i = -1;                                         /* it may touch another now */
    }
    n.got = (short)joiner_make(j, n.width, look, &p);
    if (n.got < 1) return -1;
    joiner_put(j, &p, s, n.x, n.y);
    s->map.platforms[s->map.platformCount] = n;
    return s->map.platformCount++;
}

int platform_at(const Stage *s, int x, int y) {
    int i;
    for (i = s->map.platformCount - 1; i >= 0; i--) {
        const MapPlatform *o = &s->map.platforms[i];
        if (x >= o->x && x < o->x + o->got && y >= o->y - 1 && y <= o->y + 1) return i;
    }
    return -1;
}
