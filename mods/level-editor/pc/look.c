/* =============================================================================
 * look.c  --  a stage of the disc in the look of another level
 * =============================================================================
 * What is played stays: every tile of the ground, the start, the things, the zones and the paths are
 * those of the stage. Only its pictures are left out, and drawn anew with the pieces of
 * the other level (joiner.h): along each floor those that are as high there, and what is
 * solid is filled.
 * ========================================================================== */
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "joiner.h"
#include "maps.h"
#include "port_runtime.h"
#include "stage.h"

typedef unsigned char U8;
typedef unsigned short U16;
enum { WALL = 0x65, PIECE = 120, DEEP = JOIN_ROWS - JOIN_UP, WALKS = 9 };

static int solid(const Stage *s, int x, int y) {
    int k = stage_kind_at(s, x, y);
    return k == WALL || (k && k < 0x3C);
}
static int is_floor(const Stage *s, int x, int y) { return solid(s, x, y) && !solid(s, x, y - 1); }
static int high(int kind, int x) { return kind == WALL ? 16 : port_editor_slope(kind, x); }

static int layer_of(const Stage *s, int layer) {
    int i;
    for (i = 0; i < s->layerCount; i++) if (s->map.layerOf[i] == layer && s->map.ground[i]) return i;
    return -1;
}
/* So many rows can hang below a floor and leave him room to walk under it. */
static int room_below(const Stage *s, int x, int y) {
    int k, h;
    for (k = 1; y + k < s->header.height && solid(s, x, y + k); k++) { }
    for (h = 0; y + k + h < s->header.height && !solid(s, x, y + k + h); h++) { }
    if (y + k + h >= s->header.height) return DEEP - 1;         /* nothing below: as far as it goes */
    k += (h > WALKS + 1 ? h - WALKS : h > 3 ? 1 : 0) - 1;
    return k < DEEP ? k : DEEP - 1;
}
typedef struct Pen { Stage *s; int x, y, fill, fillLayer; } Pen;
static void put(void *with, int layer, int dx, int dy, int cell) {
    Pen *p = with;
    int x = p->x + dx, y = p->y + dy, k = layer_of(p->s, layer);
    if (k < 0 || x < 0 || y < 0 || x >= p->s->header.width || y >= p->s->header.height) return;
    /* What hangs below goes behind other ground, and what stands above does not cover it. */
    if (dy < 0 && solid(p->s, x, y)) return;
    if (dy > 0 && dy > room_below(p->s, x, y - dy)) return;
    /* Windows come with pieces_strew, not with every length of floor. */
    if (dy >= 0 && p->fill && piece_window(cell)) { cell = p->fill; k = p->fillLayer; }
    if (dy > 1 && p->s->cells[k][y * p->s->layers[k].r + x]) return;
    p->s->cells[k][y * p->s->layers[k].r + x] = (U16)cell;
}

void map_dress(Stage *s) {
    Joiner *j = platform_joiner(s);
    int x, y, layer = 0, fill, k, look = 1, count;
    if (!j) return;
    fill = joiner_fill(j, &layer);
    layer = layer_of(s, layer);
    if (layer < 0) fill = 0;
    pieces_of(s, &count);
    for (y = 1; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        int from = x, done, after = -1, n;
        if (!is_floor(s, x, y)) continue;
        while (x + 1 < s->header.width && is_floor(s, x + 1, y)) x++;
        n = x + 1 - from;
        for (done = 0; done < n; ) {
            U8 want[PIECE][2], deep[PIECE];
            Platform p;
            Pen pen = { s, from + done, y, fill, layer };
            int part = n - done > PIECE ? PIECE : n - done, i, ends = 0;
            for (i = 0; i < part; i++) {
                int kind = stage_kind_at(s, from + done + i, y);
                want[i][0] = (U8)high(kind, 0);
                want[i][1] = (U8)high(kind, 15);
                deep[i] = (U8)room_below(s, from + done + i, y);
            }
            if (!done && from > 0 && !solid(s, from - 1, y)) ends |= 1;
            if (done + part == n && x + 1 < s->header.width && !solid(s, x + 1, y)) ends |= 2;
            if (!joiner_fit(j, part, (const U8 (*)[2])want, deep, after, ends, look++, &p)) break;
            joiner_each(j, &p, put, &pen);
            after = p.strip[p.before + part - 1];
            done += part;
        }
    }
    for (y = 0; fill && layer >= 0 && y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        if (!solid(s, x, y) || is_floor(s, x, y)) continue;
        for (k = 0; k < s->layerCount; k++) if (s->map.ground[k] && s->cells[k][y * s->layers[k].r + x]) break;
        if (k == s->layerCount) s->cells[layer][y * s->layers[layer].r + x] = (U16)fill;
    }
    pieces_strew(s, fill, layer);
}

Stage *map_from_stage(const char *id, int part, const char *look, int lookPart) {
    Stage *base = map_base(id, part), *s;
    int i, x, y, gone = 0;
    if (!base) return NULL;
    s = map_new_look(id, part, look, lookPart, base->header.width, base->header.height);
    if (!s) { stage_close(base); return NULL; }
    s->header.startX = base->header.startX;
    s->header.startY = base->header.startY;
    for (y = 0; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) stage_set_kind(s, x, y, stage_kind_at(base, x, y));
    for (i = 0; i < base->objectCount; i++) {
        StageObject o = base->objects[i];
        o.layer &= 15;
        if (!map_thing_ok(s, &o) || s->objectCount >= MAP_THINGS) { port_log("look: %s %d: a thing cannot be in a map: %d in layer %d", id, part, o.type, o.layer); gone++; continue; }
        s->from[s->objectCount] = -1;
        s->objects[s->objectCount++] = o;
    }
    for (i = 0; i < base->zoneCount; i++) {
        StageZone z = base->zones[i];
        if (!map_zone_ok(s, &z)) { port_log("look: %s %d: a zone cannot be in a map: %u", id, part, z.kind); gone++; continue; }
        s->zoneFrom[s->zoneCount] = -1;
        s->zones[s->zoneCount++] = z;
    }
    if (gone) port_log("look: %s %d: %d left out", id, part, gone);
    stage_close(base);
    map_exits(s);
    map_dress(s);
    return s;
}
