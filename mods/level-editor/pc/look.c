/* =============================================================================
 * look.c  --  another tileset for a map, or for a stage of the disc
 * =============================================================================
 * What is played stays: every tile of the ground, the start, the things, the zones and the paths.
 * Only the pictures are left out, and drawn anew with the pieces of the other level (joiner.h): along
 * each floor those that are as high there, and what is solid is filled.
 *
 * The way back loses nothing: where the ground is as it was, the pictures from before are put back.
 * `before` has them; for a stage of the disc in its own tileset that is the disc.
 * ========================================================================== */
#include <stdio.h>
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
typedef struct Pen { Stage *s; const JoinWall *wall; int x, y; } Pen;
static void put_wall(Stage *s, const JoinWall *w, int x, int y) {
    int i, k;
    for (i = 0; i < w->layers; i++) if ((k = layer_of(s, w->layer[i])) >= 0) s->cells[k][y * s->layers[k].r + x] = w->cell[i][y % w->h * w->w + x % w->w];
}
static int empty_at(const Stage *s, int x, int y) {
    int k;
    for (k = 0; k < s->layerCount; k++) if (s->map.ground[k] && s->cells[k][y * s->layers[k].r + x]) return 0;
    return 1;
}
static void put(void *with, int layer, int dx, int dy, int cell) {
    Pen *p = with;
    int x = p->x + dx, y = p->y + dy, k = layer_of(p->s, layer);
    if (k < 0 || x < 0 || y < 0 || x >= p->s->header.width || y >= p->s->header.height) return;
    /* What hangs below goes behind other ground, and what stands above does not cover it. */
    if (dy < 0 && solid(p->s, x, y)) return;
    if (dy > 0 && dy > room_below(p->s, x, y - dy)) return;
    /* Windows come with pieces_strew, not with every length of floor. */
    if (dy >= 0 && p->wall->w && piece_window(cell)) { put_wall(p->s, p->wall, x, y); return; }
    if (dy > 1 && p->s->cells[k][y * p->s->layers[k].r + x]) return;
    p->s->cells[k][y * p->s->layers[k].r + x] = (U16)cell;
}

/* The inside of a wall, where the level has no thick ones: floors on top of each other. */
static void put_inside(void *with, int layer, int dx, int dy, int cell) {
    Pen *p = with;
    int x = p->x + dx, y = p->y + dy, k = layer_of(p->s, layer);
    if (k < 0 || dy < 0 || x < 0 || x >= p->s->header.width || y >= p->s->header.height || !solid(p->s, x, y)) return;
    if (!p->s->cells[k][y * p->s->layers[k].r + x]) p->s->cells[k][y * p->s->layers[k].r + x] = (U16)cell;
}
static void stack(Stage *s, Joiner *j) {
    int x, y, i;
    for (y = 1; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        U8 want[PIECE][2], deep[PIECE];
        Platform p;
        Pen pen = { s, joiner_wall(j), x, y };
        for (i = 0; i < PIECE && x + i < s->header.width && solid(s, x + i, y) && empty_at(s, x + i, y); i++) {
            want[i][0] = want[i][1] = 16;
            deep[i] = 2;
        }
        if (!i) continue;
        if (joiner_fit(j, i, (const U8 (*)[2])want, deep, -1, 0, x * 31 + y * 17 + 1, &p)) joiner_each(j, &p, put_inside, &pen);
        x += i - 1;
    }
}

static void dress(Stage *s, int strew) {
    Joiner *j = platform_joiner(s);
    const JoinWall *wall;
    int x, y, count;
    if (!j) return;
    wall = joiner_wall(j);
    pieces_of(s, &count);
    for (y = 1; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        int from = x, done, after = -1, n;
        if (!is_floor(s, x, y)) continue;
        while (x + 1 < s->header.width && is_floor(s, x + 1, y)) x++;
        n = x + 1 - from;
        for (done = 0; done < n; ) {
            U8 want[PIECE][2], deep[PIECE];
            Platform p;
            Pen pen = { s, wall, from + done, y };
            int part = n - done > PIECE ? PIECE : n - done, i, ends = 0;
            for (i = 0; i < part; i++) {
                int kind = stage_kind_at(s, from + done + i, y);
                want[i][0] = (U8)high(kind, 0);
                want[i][1] = (U8)high(kind, 15);
                deep[i] = (U8)room_below(s, from + done + i, y);
            }
            if (!done && from > 0 && !solid(s, from - 1, y)) ends |= 1;
            if (done + part == n && x + 1 < s->header.width && !solid(s, x + 1, y)) ends |= 2;
            if (!joiner_fit(j, part, (const U8 (*)[2])want, deep, after, ends, (from + done) * 31 + y * 17 + 1, &p)) break;
            joiner_each(j, &p, put, &pen);
            after = p.strip[p.before + part - 1];
            done += part;
        }
    }
    for (y = 0; wall->w && y < s->header.height; y++) for (x = 0; x < s->header.width; x++) if (solid(s, x, y) && !is_floor(s, x, y) && empty_at(s, x, y)) put_wall(s, wall, x, y);
    if (!wall->w) stack(s, j);
    if (strew) pieces_strew(s, wall);
}
void map_dress(Stage *s) { dress(s, 1); }
Stage *map_dressed(const Stage *s) {
    Stage *n = stage_copy(s);
    int i;
    for (i = 0; i < n->layerCount; i++) if (n->map.ground[i]) memset(n->cells[i], 0, (size_t)(n->layers[i].r * n->layers[i].b) * 2);
    dress(n, 0);
    return n;
}

/* The stage that a map was made of, as a map of the same size; 0 = the map has another size. */
static Stage *as_on_disc(const Stage *map) {
    Stage *disc = map_base(map->map.base, map->map.part), *s = NULL;
    int i, x, y, total;
    if (disc && disc->header.width == map->header.width && disc->header.height == map->header.height)
        s = map_new_copy(map->map.base, map->map.part, NULL, 0, map->header.width, map->header.height);
    if (s) {
        total = s->header.bigTiles + s->header.smallTiles + s->header.movingTiles;
        for (i = 0; i < s->layerCount; i++) {
            const StageLayer *l = &disc->layers[s->map.layerOf[i]];
            if (!s->map.ground[i]) continue;
            for (y = 0; y < l->b; y++) for (x = 0; x < l->r; x++) {
                U16 cell = disc->cells[s->map.layerOf[i]][y * l->r + x];
                int tx = x + l->l, ty = y + l->t;
                if ((cell & 0xFFF) <= total && tx >= 0 && ty >= 0 && tx < s->header.width && ty < s->header.height) s->cells[i][ty * s->layers[i].r + tx] = cell;
            }
        }
        for (y = 0; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) stage_set_kind(s, x, y, stage_kind_at(disc, x, y));
    }
    stage_close(disc);
    return s;
}
/* The pictures of `was` wherever the ground around is the same: what hangs down from a floor goes with it. */
static void restore(Stage *s, const Stage *was) {
    enum { SIDE = 2, BELOW = 3 };
    int w = s->header.width, h = s->header.height, i, k, x, y;
    int *sum;                               /* how many tiles of the ground differ, above and left of each */
    if (was->header.width != w || was->header.height != h || was->layerCount != s->layerCount) return;
    for (i = 0; i < s->layerCount; i++) if (was->map.layerOf[i] != s->map.layerOf[i] || was->map.ground[i] != s->map.ground[i]) return;
    for (i = 0; i < s->layerCount; i++) {   /* what stands behind the ground may have been tidied: scenery.c */
        StageLayer *l = &s->layers[i];
        if (s->map.ground[i] || l->r != was->layers[i].r || l->b != was->layers[i].b) continue;
        memcpy(s->cells[i], was->cells[i], (size_t)(l->r * l->b) * 2);
        l->scrollX = was->layers[i].scrollX;
        l->scrollY = was->layers[i].scrollY;
    }
    memcpy(s->header.back, was->header.back, sizeof(s->header.back));
    sum = calloc((size_t)(w + 1) * (size_t)(h + 1), sizeof(*sum));
    for (y = 0; y < h; y++) for (x = 0; x < w; x++)
        sum[(y + 1) * (w + 1) + x + 1] = (stage_kind_at(s, x, y) != stage_kind_at(was, x, y)) + sum[y * (w + 1) + x + 1] + sum[(y + 1) * (w + 1) + x] - sum[y * (w + 1) + x];
#define DIFFER(l, t, r, b) (sum[(b) * (w + 1) + (r)] - sum[(t) * (w + 1) + (r)] - sum[(b) * (w + 1) + (l)] + sum[(t) * (w + 1) + (l)])
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int l = x > SIDE ? x - SIDE : 0, t = y > JOIN_DOWN ? y - JOIN_DOWN : 0, r = x + SIDE + 1 < w ? x + SIDE + 1 : w, b = y + BELOW + 1 < h ? y + BELOW + 1 : h;
        if (DIFFER(l, t, r, b)) continue;
        for (i = 0; i < s->layerCount; i++) if (s->map.ground[i]) s->cells[i][y * w + x] = was->cells[i][y * w + x];
    }
    for (i = 0; i < s->map.platformCount; i++) for (k = 0; k < was->map.platformCount; k++) {
        struct MapPlatform *p = &s->map.platforms[i];
        const struct MapPlatform *o = &was->map.platforms[k];
        int l = p->x > SIDE ? p->x - SIDE : 0, t = p->y > 1 ? p->y - 1 : 0, r = p->x + p->got + SIDE < w ? p->x + p->got + SIDE : w, b = p->y + JOIN_DOWN < h ? p->y + JOIN_DOWN : h;
        if (o->x != p->x || o->y != p->y || o->got != p->got || l >= r || t >= b || DIFFER(l, t, r, b)) continue;
        *p = *o;
        break;
    }
#undef DIFFER
    free(sum);
}

Stage *map_switched(const Stage *from, const char *look, int part, const Stage *before) {
    const char *base = from->map.on ? from->map.base : from->id;
    int basePart = from->map.on ? from->map.part : from->stage, own = !strcmp(look, base) && part == basePart, i, x, y, gone = 0;
    Stage *s, *disc = NULL;
    if (map_play_of(base) != MAP_FOOT || map_play_of(look) != MAP_FOOT) return NULL;
    s = from->map.on && !from->map.copy ? map_new_look(base, basePart, own ? NULL : look, part, from->header.width, from->header.height)
                                        : map_new_copy(base, basePart, own ? NULL : look, part, from->header.width, from->header.height);
    if (!s) return NULL;
    s->header.startX = from->header.startX;
    s->header.startY = from->header.startY;
    for (y = 0; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) stage_set_kind(s, x, y, stage_kind_at(from, x, y));
    if (from->map.on) {
        struct StageMap m = from->map;
        memcpy(m.look, s->map.look, sizeof(m.look));
        m.lookPart = s->map.lookPart;
        memcpy(m.layerOf, s->map.layerOf, sizeof(m.layerOf));
        memcpy(m.ground, s->map.ground, sizeof(m.ground));
        s->map = m;
        /* They keep their ground, and have no pieces of this tileset yet: platforms.c. */
        for (i = 0; i < s->map.platformCount; i++) { s->map.platforms[i].look = PLATFORM_FITTED; s->map.platforms[i].width = s->map.platforms[i].got; }
    } else snprintf(s->map.title, sizeof(s->map.title), "%s %d", base, basePart);
    s->needCount = from->needCount;
    memcpy(s->needs, from->needs, sizeof(s->needs));
    for (i = 0; i < from->objectCount; i++) {
        StageObject o = from->objects[i];
        if (!from->map.on) o.layer &= 15;
        if (!from->map.on && (!map_thing_ok(s, &o) || s->objectCount >= MAP_THINGS)) { port_log("tileset: %s %d: a thing cannot be in a map: %d in layer %d at %d %d, box %d %d %d %d, group %d, channel %d", base, basePart, o.type, o.layer, o.x, o.y, o.l, o.t, o.r, o.b, o.group, o.channel); gone++; continue; }
        s->from[s->objectCount] = -1;
        s->objects[s->objectCount++] = o;
    }
    for (i = 0; i < from->zoneCount; i++) {
        StageZone z = from->zones[i];
        if (!from->map.on && !map_zone_ok(s, &z)) { port_log("tileset: %s %d: a zone cannot be in a map: %u", base, basePart, z.kind); gone++; continue; }
        s->zoneFrom[s->zoneCount] = -1;
        s->zones[s->zoneCount++] = z;
    }
    if (gone) port_log("tileset: %s %d: %d left out", base, basePart, gone);
    map_exits(s);
    map_dress(s);
    if (from->map.on) map_scenery(s);
    if (own && !before && s->map.copy) before = disc = as_on_disc(s);
    if (before) restore(s, before);
    stage_close(disc);
    return s;
}
Stage *map_from_stage(const char *id, int part, const char *look, int lookPart) {
    Stage *base = map_base(id, part), *s = base ? map_switched(base, look, lookPart, NULL) : NULL;
    stage_close(base);
    return s;
}
