/* =============================================================================
 * jumps.c  --  J in the editor: where can he get to?
 * =============================================================================
 * The floors have the colour of what it takes to get there from the start, red is out of reach; so are the frames of
 * the things that he can take. White is what one jump reaches from the floor below the mouse. All of it is reach.c,
 * with what the game itself did in the lab (lab.h).
 * ========================================================================== */
#include <SDL.h>

#include "editor.h"
#include "editor_ui.h"
#include "maps.h"
#include "reach.h"

enum { TILE = 16, WALL = 0x65, EXIT = 42 };
static int s_on;
static ReachAll s_all;
static const Lab *s_lab;
static Reach *s_once;
static unsigned s_of;
static int s_onceX, s_onceY, s_asked;

static const unsigned k_colour[REACH_LEVELS] = { RED, 0x50E070FF, 0xFFE040FF, 0xFF9030FF, 0xFF60F0FF };

int jumps_shown(void) { return s_on; }
void jumps_toggle(void) {
    if (!s_now->map.on || map_play_of(s_now->map.base) != MAP_FOOT || s_now->map.play[0]) { note("Jumps can be shown for maps where he is on foot"); return; }
    s_on = !s_on;
    s_asked = 0;
}
static int level_at(int x, int y, int what) {
    int i, cell = y * s_all.by[REACH_LEVELS - 1]->w + x;
    for (i = 1; i < REACH_LEVELS; i++) if (s_all.by[i]->at[cell] & what) return i;
    return 0;
}
/* A row of cells of one colour is one box. */
static void rows(const Reach *r, unsigned (*colour)(const Reach *, int, int), int flat) {
    int by = s_zoom * REACH_CELL >= 1 ? 1 : (int)(1 / (s_zoom * REACH_CELL)) + 1, x, y, to;
    int x0 = (int)(s_x / REACH_CELL), y0 = (int)(s_y / REACH_CELL), x1 = (int)((s_x + s_map_w / s_zoom) / REACH_CELL) + 1, y1 = (int)((s_y + (s_map_b - s_map_t) / s_zoom) / REACH_CELL) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > r->w) x1 = r->w;
    if (y1 > r->h) y1 = r->h;
    for (y = y0; y < y1; y += flat ? 1 : by) for (x = x0; x < x1; x = to) {
        unsigned c = colour(r, x, y);
        for (to = x + 1; to < x1 && colour(r, to, y) == c; to++) { }
        if (c) box(to_x(x * REACH_CELL), to_y(y * REACH_CELL), (to - x) * REACH_CELL * s_zoom, flat ? 3 * U : REACH_CELL * by * s_zoom, c);
    }
}
static unsigned air(const Reach *r, int x, int y) { return r->at[y * r->w + x] & REACH_AIR ? 0x3080FF38 : 0; }
static unsigned once(const Reach *r, int x, int y) { return r->at[y * r->w + x] & REACH_AIR ? 0xFFFFFF50 : 0; }
static unsigned ground(const Reach *r, int x, int y) {
    return r->at[y * r->w + x] & (REACH_FLOOR | REACH_PLACE) ? k_colour[level_at(x, y, REACH_FLOOR | REACH_PLACE)] : 0;
}
/* The tops of floors where he never comes. */
static void lost(const Reach *r) {
    int x, y, k;
    for (y = 1; y < s_now->header.height; y++) for (x = 0; x < s_now->header.width; x++) {
        k = stage_kind_at(s_now, x, y);
        if (k <= 0 || (k != WALL && !s_lab->solid[k]) || stage_kind_at(s_now, x, y - 1) > 0) continue;
        if (!reach_box(r, x * TILE, y * TILE - 4, x * TILE + 15, y * TILE + 15, REACH_FLOOR)) box(to_x(x * TILE), to_y(y * TILE), TILE * s_zoom, 2 * U, RED);
    }
}
static void legend(void) {
    static const char *const k_name[REACH_LEVELS] = { "never", "walking", "+ jumping", "+ running", "+ bouncing" };
    int x = 6 * U, y = s_map_t + 6 * U, i, k, all[REACH_LEVELS] = { 0 }, exit = -1;
    for (i = 0; i < s_now->objectCount; i++) {
        const StageObject *o = &s_now->objects[i];
        if ((k = reach_thing(&s_all, s_now, s_lab, i)) >= 0) all[k]++;
        if ((o->layer & 15) == 2 && o->type == EXIT && (k = reach_exit(&s_all, s_now, s_lab, i), exit < 1 || (k && k < exit))) exit = k;
    }
    box(x - 2 * U, y - 2 * U, 122 * U, 70 * U, 0x10101CE0);
    text(x, y, WHITE, "He gets there   pickups"); y += 11 * U;
    for (i = 1; i <= REACH_LEVELS; i++, y += 9 * U) {
        k = i % REACH_LEVELS;
        box(x, y + 1 * U, 6 * U, 6 * U, k_colour[k]);
        text(x + 9 * U, y, exit == k ? WHITE : GREY, "%s%s", k_name[k], exit == k ? " EXIT" : "");
        text(x + 104 * U, y, all[k] || k ? GREY : GREEN, "%d", all[k]);
    }
    text(x, y + 2 * U, GREY, "One jump: %d up, %d far", reach_rise(s_lab, 100), reach_gap(s_lab, 0, 100));
}
void jumps_draw(void) {
    const Reach *r;
    int i, mx = (int)(s_x + in.x / s_zoom), my = (int)(s_y + (in.y - s_map_t) / s_zoom);
    if (!s_on) return;
    if (!s_now->map.on) { s_on = 0; return; }
    if (s_of != editor_rev() || !s_all.by[1]) {
        /* The first time the game plays it all in a copy of itself, which takes a second or two: say so before. */
        if (s_asked++ < 2) { note("The game is measuring his jumps..."); if (!s_all.by[1]) return; }
        else if (editor_calm()) {
            reach_all_free(&s_all);
            reach_free(s_once);
            s_once = NULL;
            s_of = editor_rev();
            s_asked = 0;
            s_lab = lab_of(s_now);
            if (!reach_all(&s_all, s_now, s_lab, s_now->header.startX * TILE + 8, s_now->header.startY * TILE + 15, 100)) { s_on = 0; note("His jumps could not be measured here"); return; }
            note(" ");
        }
        if (!s_all.by[1]) return;
    }
    r = s_all.by[REACH_LEVELS - 1];
    if (r->w * REACH_CELL != s_now->header.width * TILE || r->h * REACH_CELL != s_now->header.height * TILE) return;       /* it has another size by now */
    rows(r, air, 0);
    if (in.x < s_map_w && in.y >= s_map_t && in.y < s_map_b) {
        if (!s_once || abs(mx - s_onceX) > 3 || abs(my - s_onceY) > 3) {
            reach_free(s_once);
            s_once = reach_from(s_now, s_lab, s_onceX = mx, s_onceY = my, 100, REACH_ONCE);
        }
        if (s_once) rows(s_once, once, 0);
    }
    lost(r);
    rows(r, ground, 1);
    for (i = 0; i < s_now->objectCount; i++) {
        int k = reach_thing(&s_all, s_now, s_lab, i);
        const StageObject *o = &s_now->objects[i];
        if ((o->layer & 15) == 2 && o->type == EXIT) k = reach_exit(&s_all, s_now, s_lab, i);
        if (k >= 0) frame(to_x(o->x - 8), to_y(o->y - 8), TILE * s_zoom, TILE * s_zoom, U, k_colour[k]);
    }
    legend();
}
