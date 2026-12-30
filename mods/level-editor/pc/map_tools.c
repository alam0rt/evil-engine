/* =============================================================================
 * map_tools.c  --  the editor's side of maps: the window with all of them, and the tools
 *                  for platforms, for the map as a whole, and for making one out of nothing
 * ========================================================================== */
#include "editor.h"

#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor_ui.h"
#include "Game/asset_ids.h"
#include "joiner.h"
#include "maps.h"
#include "play_mode.h"
#include "port_files.h"

enum { TILE = 16 };
typedef struct MapPlatform MapPlatform;

static double limit(double v, double low, double high) { return v < low || high < low ? low : v > high ? high : v; }

/* ---- words ------------------------------------------------------------------ */

enum { NOTHING, TITLE, AUTHOR };
static int s_typing, s_typed;               /* which; and something was changed: one step to undo */
static char *typed_to(void) { return s_typing == TITLE ? s_now->map.title : s_now->map.author; }
int map_typing(void) { return s_typing; }
static void type_what(int what) {
    if (what && !s_typing) SDL_StartTextInput();
    if (!what && s_typing) SDL_StopTextInput();
    s_typing = what;
    s_typed = 0;
}
void map_type(const char *t) {
    if (!s_typing) return;
    for (; *t; t++) {
        size_t n = strlen(typed_to());
        if (n >= 40 || !((*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z') || (*t >= '0' && *t <= '9') || strchr(" -_.,!?'()&+", *t))) continue;
        if (!s_typed) { change(); s_typed = 1; }
        typed_to()[n] = *t;
        typed_to()[n + 1] = 0;
    }
}
int map_type_key(int key) {
    if (!s_typing) return 0;
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_ESCAPE || key == SDLK_TAB) type_what(key == SDLK_TAB ? s_typing == TITLE ? AUTHOR : TITLE : NOTHING);
    else if (key == SDLK_BACKSPACE && typed_to()[0]) {
        if (!s_typed) { change(); s_typed = 1; }
        typed_to()[strlen(typed_to()) - 1] = 0;
    }
    return 1;
}
static void word_row(int x, int y, int w, int what, const char *label, const char *value) {
    int most = (w - 6 * U) / (6 * U), n = (int)strlen(value), at, i;
    char buf[48];
    text(x, y, GREY, "%s", label);
    at = s_typing == what && n >= most ? n - most + 1 : 0;      /* the end, while it is written */
    snprintf(buf, sizeof(buf), "%s", value + at);
    i = button(x, y + 9 * U, w, s_typing == what, "");
    text_part(x + 3 * U, y + 11 * U, WHITE, buf, most);
    if (s_typing == what && SDL_GetTicks() / 400 % 2) ui_picture(SPR_OPTION_PASSWORD_CURSOR, x + (3 + 6 * (int)strlen(buf)) * U, y + 18 * U, 6 * U);
    if (i) type_what(s_typing == what ? NOTHING : what);
    else if (in.click && s_typing == what) type_what(NOTHING);
}

/* ---- the map as a whole ------------------------------------------------------- */

static MapIssue s_issues[24];
static int s_issueCount;
static const MapIssue *issues(void) {
    static unsigned of;
    if (of != editor_rev() && editor_calm()) { s_issueCount = map_check(s_now, s_issues, 24); of = editor_rev(); }
    return s_issues;
}
static unsigned issue_colour(int how) { return how == MAP_WRONG ? RED : how == MAP_ODD ? YELLOW : how == MAP_FINE ? GREEN : 0x80B0FFFF; }

/* A text in lines of that width; returns where the next one goes. */
int lines(int x, int y, int w, unsigned c, const char *t) {
    int most = w / (6 * U);
    if (most < 4) most = 4;
    while (*t) {
        int n = (int)strlen(t);
        if (n > most) { for (n = most; n > 0 && t[n] != ' '; n--) { } if (!n) n = most; }
        text_part(x, y, c, t, n);
        y += 9 * U;
        for (t += n; *t == ' '; t++) { }
    }
    return y;
}

static void meter(int x, int *y, int w, const char *name, int now, int most) {
    int full = now * w / most;
    text(x, *y, GREY, "%s", name);
    text(x + 40 * U, *y, now > most ? YELLOW : WHITE, "%d/%d", now, most);
    box(x, *y + 9 * U, w, 3 * U, 0x262634FF);
    box(x, *y + 9 * U, full < w ? full : w, 3 * U, now > most ? YELLOW : GREEN);
    *y += 14 * U;
}

static void resize(int dw, int dh) {
    int w = s_now->header.width + dw, h = s_now->header.height + dh;
    if (!dw && !dh) return;
    w = (int)limit(w, MAP_NARROW, MAP_WIDE);
    h = (int)limit(h, MAP_LOW, MAP_HIGH);
    if (w * h > MAP_CELLS) { note("A map can have %d tiles at most", MAP_CELLS); return; }
    change();
    if (canal_map(s_now)) { map_size(s_now, w, h, 0, 0); return; }
    map_size(s_now, w, h, 0, h - s_now->header.height);     /* at the top, so that the pit stays below */
}

void map_panel(int x, int y, int w) {
    const MapIssue *list = issues();
    MapLoad load;
    char buf[32];
    int i, d, start;
    if (play_mode_of(s_now)) { text(x, y, YELLOW, "Mode: %s", play_mode_of(s_now)->name); y += 12 * U; }
    word_row(x, y, w, TITLE, "Its name", s_now->map.title); y += 23 * U;
    word_row(x, y, w, AUTHOR, "Made by", s_now->map.author); y += 25 * U;
    snprintf(buf, sizeof(buf), "%d", s_now->header.width);
    d = number_row(x, y, w, "Width", buf); y += 12 * U;
    if (d) resize(d * (canal_map(s_now) ? 3 * CANAL : 10), 0);
    snprintf(buf, sizeof(buf), "%d", s_now->header.height);
    d = number_row(x, y, w, "Height", buf); y += 16 * U;
    if (d) resize(0, d * (canal_map(s_now) ? CANAL : 2));

    text(x, y, GREY, "A PlayStation's"); y += 9 * U;
    text(x, y, GREY, "limits (the most in"); y += 9 * U;
    text(x, y, GREY, "the original)"); y += 12 * U;
    map_load_of(s_now, &load);
    meter(x, &y, w, "Things", load.things, load.thingsMost);
    meter(x, &y, w, "Close", load.near, load.nearMost);
    meter(x, &y, w, "Tiles", load.tiles, load.tilesMost);
    meter(x, &y, w, "Size", load.area, load.areaMost);
    y += 3 * U;
    for (i = d = 0; i < s_issueCount; i++) d += list[i].how == MAP_WRONG;
    if (!s_issueCount) text(x, y, GREEN, "All is well.");
    else text(x, y, d ? RED : GREEN, d ? "Not finished:" : "It can be played.");
    y += 11 * U;
    for (d = 0; d < 2 * s_issueCount && y < s_map_b - 30 * U; d++) {      /* first what can be done here, then what is wrong */
        i = d % s_issueCount;
        if ((list[i].how == MAP_FINE) != (d < s_issueCount)) continue;
        start = y;
        y = lines(x + 4 * U, y, w - 4 * U, issue_colour(list[i].how), list[i].text) + 3 * U;
        box(x, start, 2 * U, y - start - 4 * U, issue_colour(list[i].how));
        if (list[i].x >= 0 && over(x, start, w, y - start) && in.click) editor_look(list[i].x, list[i].y);
    }
}
void map_marks(void) {
    const MapIssue *list;
    int i;
    if (!s_now->map.on || jumps_shown()) return;       /* those have frames of their own */
    list = issues();
    for (i = 0; i < s_issueCount; i++) {
        if (list[i].x < 0) continue;
        frame(to_x(list[i].x * TILE - 24), to_y(list[i].y * TILE - 24), 64 * s_zoom, 64 * s_zoom, 2 * U, issue_colour(list[i].how));
    }
}

/* ---- platforms ------------------------------------------------------------------ */

static int s_chosen = -1, s_look = 1;
static int s_pick, s_from, s_row, s_with;   /* what the mouse does since it went down */
enum { IDLE, DRAW, MOVE, LEFT_END, RIGHT_END, RUB };
void platform_drop(void) { s_chosen = -1; s_pick = IDLE; type_what(NOTHING); }

static struct { int x, y; } s_ghost;
static void ghost_tile(void *with, int layer, int x, int y, int cell) {
    int i;
    (void)with;
    for (i = 0; i < s_now->layerCount; i++) if ((s_now->map.on ? s_now->map.layerOf[i] : i) == layer) {
        const unsigned char *t = s_now->layers[i].colours[cell >> 12];
        glColor4ub(t[0], t[1], t[2], 255);
        tile_quad(cell, to_x((s_ghost.x + x) * TILE), to_y((s_ghost.y + y) * TILE), TILE * s_zoom);
    }
}
static int ghost(const Joiner *j, int x, int y, int width, int look) {
    static Platform p;
    static int hadWidth, hadLook;
    static const Joiner *of;
    if (of != j || hadWidth != width || hadLook != look) { joiner_make((Joiner *)j, width, look, &p); of = j; hadWidth = width; hadLook = look; }
    s_ghost.x = x;
    s_ghost.y = y;
    tiles_on(0);
    glBegin(GL_QUADS);
    joiner_each(j, &p, ghost_tile, NULL);
    glEnd();
    tiles_off();
    frame(to_x(x * TILE), to_y(y * TILE), p.width * TILE * s_zoom, TILE * s_zoom, U, YELLOW);
    text((int)to_x(x * TILE), (int)to_y(y * TILE) - 10 * U, YELLOW, "%d wide", p.width);
    return p.width;
}

/* Takes it out and puts it in as told; what it touches there becomes one with it. */
static void redo(Joiner *j, int i, int x, int y, int width, int look) {
    change();
    platform_remove(s_now, j, i);
    s_chosen = platform_add(s_now, j, x, y, width, look);
}
static void rub(int x0, int y0, int x1, int y1) {
    int i, x, y;
    Joiner *j = platform_joiner(s_now);
    change();
    for (i = s_now->map.platformCount - 1; j && i >= 0; i--) {      /* whole platforms, if their floor is in it */
        const MapPlatform *p = &s_now->map.platforms[i];
        if (p->y >= y0 && p->y <= y1 && p->x + p->got > x0 && p->x <= x1) platform_remove(s_now, j, i);
    }
    for (i = 0; i < s_now->layerCount; i++) {
        const StageLayer *l = &s_now->layers[i];
        if (s_now->map.on ? !s_now->map.ground[i] : l->scrollX != 0x10000 || l->scrollY != 0x10000) continue;
        for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) {
            if (x >= l->l && y >= l->t && x < l->l + l->r && y < l->t + l->b) s_now->cells[i][(y - l->t) * l->r + x - l->l] = 0;
        }
    }
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) if (x >= 0 && y >= 0 && x < s_now->header.width && y < s_now->header.height) stage_set_kind(s_now, x, y, 0);
    s_chosen = -1;
}

void platform_use(int here, int tx, int ty) {
    Joiner *j = platform_joiner(s_now);
    MapPlatform *p;
    int i, l, r;
    if (s_chosen >= s_now->map.platformCount) s_chosen = -1;
    if (!j) return;
    for (i = 0; i < s_now->map.platformCount; i++) {        /* all that can be taken */
        p = &s_now->map.platforms[i];
        if (i != s_chosen || s_pick) frame(to_x(p->x * TILE), to_y(p->y * TILE), p->got * TILE * s_zoom, TILE * s_zoom, 1, 0xFFFFFF50);
    }
    p = s_chosen >= 0 ? &s_now->map.platforms[s_chosen] : NULL;
    if (p && !s_pick) {
        double end = 5 * U, y = to_y(p->y * TILE), a = to_x(p->x * TILE), b = to_x((p->x + p->got) * TILE), high = TILE * s_zoom;
        frame(a, y, b - a, high, U, YELLOW);
        box(a - end / 2, y - 2 * U, end, high + 4 * U, YELLOW);
        box(b - end / 2, y - 2 * U, end, high + 4 * U, YELLOW);
        if (here && in.click && in.y >= y - 3 * U && in.y <= y + high + 3 * U) {
            if (abs(in.x - (int)a) <= 5 * U) s_pick = LEFT_END;
            else if (abs(in.x - (int)b) <= 5 * U) s_pick = RIGHT_END;
        }
    }
    if (!s_pick && here && in.click) {
        i = platform_at(s_now, tx, ty);
        s_chosen = i;
        s_pick = i >= 0 ? MOVE : DRAW;
        p = i >= 0 ? &s_now->map.platforms[i] : NULL;
        s_with = p ? tx - p->x : 0;
        s_from = tx;
        s_row = p ? ty - p->y : ty;
    }
    if (!s_pick && here && in.rclick) { s_pick = RUB; s_from = tx; s_row = ty; }
    switch (s_pick) {
    case DRAW:
        l = tx < s_from ? tx : s_from;
        r = tx < s_from ? s_from : tx;
        if (in.left) { if (r - l >= 1) ghost(j, l, s_row, r - l + 1, s_look); break; }
        s_pick = IDLE;
        if (r - l < 1) break;                               /* only a click */
        change();
        s_chosen = platform_add(s_now, j, l, s_row, r - l + 1, s_look++ | JOIN_NEAT | JOIN_ENDS);
        if (s_chosen >= 0 && abs(s_now->map.platforms[s_chosen].got - s_now->map.platforms[s_chosen].width) > 1) {
            note("The nearest that this stage has is %d wide", s_now->map.platforms[s_chosen].got);
        }
        break;
    case MOVE:
        if (!p) { s_pick = IDLE; break; }
        l = tx - s_with;
        r = ty - s_row;
        if (in.left) { if (l != p->x || r != p->y) ghost(j, l, r, p->width, p->look); break; }
        s_pick = IDLE;
        if (l != p->x || r != p->y) redo(j, s_chosen, l, r, p->width, p->look);
        break;
    case LEFT_END: case RIGHT_END:
        if (!p) { s_pick = IDLE; break; }
        l = s_pick == LEFT_END ? tx : p->x;
        r = s_pick == LEFT_END ? p->x + p->got : tx + 1;
        if (r - l < 2) { if (s_pick == LEFT_END) l = r - 2; else r = l + 2; }
        if (in.left) { ghost(j, l, p->y, r - l, p->look); break; }
        s_pick = IDLE;
        if (r - l != p->got) redo(j, s_chosen, l, p->y, r - l, p->look);
        break;
    case RUB: {
        int x0 = tx < s_from ? tx : s_from, x1 = tx < s_from ? s_from : tx, y0 = ty < s_row ? ty : s_row, y1 = ty < s_row ? s_row : ty;
        frame(to_x(x0 * TILE), to_y(y0 * TILE), (x1 - x0 + 1) * TILE * s_zoom, (y1 - y0 + 1) * TILE * s_zoom, U, RED);
        if (in.right) break;
        s_pick = IDLE;
        rub(x0, y0, x1, y1);
        break;
    }
    default:
        if (here) frame(to_x(tx * TILE), to_y(ty * TILE), TILE * s_zoom, TILE * s_zoom, U, YELLOW);
    }
}
static void another(void) {
    Joiner *j = platform_joiner(s_now);
    if (s_chosen < 0 || s_chosen >= s_now->map.platformCount) { s_look++; return; }
    if (j) redo(j, s_chosen, s_now->map.platforms[s_chosen].x, s_now->map.platforms[s_chosen].y, s_now->map.platforms[s_chosen].width, (s_look++ * 131 & 0xFFFFFF) | JOIN_NEAT | JOIN_ENDS);
}
static void away(void) {
    Joiner *j = platform_joiner(s_now);
    if (!j || s_chosen < 0 || s_chosen >= s_now->map.platformCount) return;
    change();
    platform_remove(s_now, j, s_chosen);
    s_chosen = -1;
}
int platform_key(int key) {
    if (key == SDLK_n) { another(); return 1; }
    if (key == SDLK_DELETE || key == SDLK_BACKSPACE) { away(); return 1; }
    if (key == SDLK_ESCAPE && (s_chosen >= 0 || s_pick)) { s_chosen = -1; s_pick = IDLE; return 1; }
    return 0;
}
void platform_panel(int x, int y, int w) {
    if (!platform_joiner(s_now)) { lines(x, y, w, WHITE, "This stage has no floor that platforms could be made of."); return; }
    y = lines(x, y, w, WHITE, "Drag on the map to draw a platform.") + 4 * U;
    y = lines(x, y, w, GREY, "Two on one line that touch become one.") + 4 * U;
    y = lines(x, y, w, GREY, "Drag with the right button to rub out.") + 6 * U;
    if (s_chosen >= 0 && s_chosen < s_now->map.platformCount) {
        const MapPlatform *p = &s_now->map.platforms[s_chosen];
        char buf[16];
        int d;
        snprintf(buf, sizeof(buf), "%d", p->got);
        d = number_row(x, y, w, "Width", buf);
        y += 13 * U;
        if (d && p->got + d >= 2) { redo(platform_joiner(s_now), s_chosen, p->x, p->y, p->got + d, p->look); return; }
        if (button(x, y, w, 0, "Another look (N)")) { another(); return; }
        y += 13 * U;
        if (button(x, y, w, 0, "Delete")) away();
        y += 18 * U;
    }
    text(x, y, GREY, "%d platforms", s_now->map.platformCount);
}

/* ---- canals ---------------------------------------------------------------------- */

enum { PUT_WATER, PUT_LAND, PUT_EXIT };
static int s_put, s_brush = 2, s_painting;                  /* 1 + what it paints with */
static int paint(int cx, int cy, int water) {
    int x, y, some = 0, from = -(s_brush - 1) / 2;
    for (y = cy + from; y < cy + from + s_brush; y++) for (x = cx + from; x < cx + from + s_brush; x++) {
        int was = canal_water(s_now, x, y);
        canal_set(s_now, x, y, water);
        some |= was != canal_water(s_now, x, y);
    }
    if (some) canal_lay(s_now, cx + from, cy + from, cx + from + s_brush, cy + from + s_brush);
    return some;
}
void canal_use(int here, int tx, int ty) {
    static int lastX, lastY;
    int cx = tx / CANAL, cy = ty / CANAL, from = -(s_brush - 1) / 2, wide = s_put == PUT_EXIT ? 1 : s_brush;
    double size = CANAL * TILE * s_zoom;
    int i;
    if (tx < 0 || ty < 0) here = 0;
    for (i = 0; i < s_now->zoneCount; i++) if (s_now->zones[i].kind == 0) {
        const StageZone *z = &s_now->zones[i];
        box(to_x(z->l), to_y(z->t), (z->r - z->l) * s_zoom, (z->b - z->t) * s_zoom, 0x30FF6040);
        frame(to_x(z->l), to_y(z->t), (z->r - z->l) * s_zoom, (z->b - z->t) * s_zoom, U, GREEN);
        text((int)to_x(z->l), (int)to_y(z->t) - 9 * U, GREEN, "EXIT");
    }
    if (here && !s_painting && s_put == PUT_EXIT && in.click) {
        if (!canal_water(s_now, cx, cy)) note("The exit has to be in the water");
        else { change(); canal_exit(s_now, cx, cy); }
    } else if (here && !s_painting && (in.click || in.rclick)) {
        change();
        s_painting = 1 + (in.rclick ? PUT_LAND : s_put);
        lastX = cx;
        lastY = cy;
    }
    if (s_painting) {
        /* The mouse can go farther than a cell between two pictures. */
        int n = abs(cx - lastX) > abs(cy - lastY) ? abs(cx - lastX) : abs(cy - lastY);
        for (i = 0; i <= n; i++) paint(lastX + (n ? (cx - lastX) * i / n : 0), lastY + (n ? (cy - lastY) * i / n : 0), s_painting == 1 + PUT_WATER);
        lastX = cx;
        lastY = cy;
        if (!in.left && !in.right) { s_painting = 0; changed_more(); }
    }
    if (s_put == PUT_EXIT) from = 0;
    if (here) frame(to_x((cx + from) * CANAL * TILE), to_y((cy + from) * CANAL * TILE), size * wide, size * wide, U, s_put == PUT_WATER ? 0x60A0FFFF : s_put == PUT_LAND ? YELLOW : GREEN);
}
int canal_key(int key) {
    if (key == SDLK_n) { s_put = (s_put + 1) % 3; return 1; }
    if (key == SDLK_LEFTBRACKET && s_brush > 1) { s_brush--; return 1; }
    if (key == SDLK_RIGHTBRACKET && s_brush < 8) { s_brush++; return 1; }
    return 0;
}
void canal_panel(int x, int y, int w) {
    char buf[16];
    y = lines(x, y, w, WHITE, "Draw the canals: he swims in them with Finn, seen from above.") + 4 * U;
    if (button(x, y, w, s_put == PUT_WATER, "Water")) s_put = PUT_WATER;
    y += 13 * U;
    if (button(x, y, w, s_put == PUT_LAND, "Land")) s_put = PUT_LAND;
    y += 13 * U;
    if (button(x, y, w, s_put == PUT_EXIT, "The exit")) s_put = PUT_EXIT;
    y += 17 * U;
    snprintf(buf, sizeof(buf), "%d", s_brush);
    s_brush = (int)limit(s_brush + number_row(x, y, w, "Brush", buf), 1, 8);
    y += 16 * U;
    y = lines(x, y, w, GREY, "The right button draws land. Banks and corners are made by themselves.") + 4 * U;
    lines(x, y, w, GREY, "He comes in swimming to the right. Leave him room there, and behind the exit.");
}

/* ---- the air --------------------------------------------------------------------- */

/* A preset says only what is not as in map_air_new(), by the words of the file. */
static const struct { const char *name, *air; } k_airs[] = {
    { "As its level",  "" },
    { "Clear",         "own 0" },
    { "Morning mist",  "own 0 fog 90 high 44 red 30 green 32 blue 36 wind 8 gusts 1 sky 2 thick 60 skyred 120 skygreen 130 skyblue 145" },
    { "Thick fog",     "own 0 fog 170 high 84 red 52 green 54 blue 58 size 140 wind 4 sky 2 thick 100 skysize 140 skyred 150 skygreen 156 skyblue 165" },
    { "Castle fog",    "own 0 fog 115 high 52 red 60 green 30 blue 27 speed 70" },
    { "Smog",          "own 0 fog 110 high 60 red 34 green 34 blue 12 size 130 wind 6 sky 2 thick 90 skyred 88 skygreen 86 skyblue 34" },
    { "Snow",          "own 0 wind 12 gusts 1 grains 1 count 1500 sky 1 thick 100" },
    { "Blizzard",      "own 0 fog 60 high 60 red 50 green 54 blue 62 speed 200 wind 46 gusts 1 swirl 40 grains 1 count 3000 large 40 sky 2 thick 100 skyspeed 250" },
    { "Jungle haze",   "own 0 fog 50 high 40 red 20 green 26 blue 10 wind 4 sky 2 thick 100 skyred 58 skygreen 62 skyblue 16 birds 60" },
    { "Embers",        "own 0 fog 70 high 40 red 48 green 24 blue 12 wind 8 up 4 swirl 40 grains 3 count 500 sky 2 thick 70 skyred 70 skygreen 34 skyblue 20" },
    { "Dust storm",    "own 0 fog 60 high 50 red 44 green 34 blue 20 speed 200 wind 40 gusts 2 gust 120 every 5 sway 20 swirl 40 grains 2 count 1500 sky 2 thick 90 skyspeed 250 skyred 130 skygreen 104 skyblue 64" },
    { "Sea of clouds", "own 0 wind 6 gusts 1 sky 1 thick 100 skysize 130 birds 45 flock 8" },
};
enum { AIRS = sizeof(k_airs) / sizeof(k_airs[0]) };
static int s_air_y;
static void air_row(int x, int w, const char *label, short *field, int step, const char *const *names) {
    char buf[16];
    int d;
    snprintf(buf, sizeof(buf), "%d", *field);
    d = number_row(x, s_air_y, w, label, names ? names[*field] : buf);
    s_air_y += 12 * U;
    if (!d) return;
    change();
    *field = (short)(*field + d * step);
    map_air_limit(&s_now->map.air);
}
static void air_colour(int x, int w, short *rgb, int step, int most, const char *none) {
    static const char *const names[3] = { "Red", "Green", "Blue" };
    int i, start = s_air_y;
    for (i = 0; i < 3; i++) air_row(x + 7 * U, w - 7 * U, names[i], &rgb[i], step, NULL);
    box(x, start, 5 * U, s_air_y - start - 3 * U, (unsigned)(rgb[0] * 255 / most) << 24 | (unsigned)(rgb[1] * 255 / most) << 16 | (unsigned)(rgb[2] * 255 / most) << 8 | 255);
    if (none && !rgb[0] && !rgb[1] && !rgb[2]) s_air_y = lines(x, s_air_y, w, GREY, none) + 3 * U;
}
void air_panel(int x, int y, int w) {
    static const char *const k_grains[AIR_GRAINS] = { "none", "snow", "dust", "sparks" }, *const k_sky[AIR_SKIES] = { "none", "cloud", "haze" },
                      *const k_winds[AIR_WINDS] = { "none", "sky", "own" }, *const k_parts[4] = { "Fog", "Wind", "Fall", "Sky" };
    static EvilAir made[AIRS];
    static int part;
    EvilAir *a = &s_now->map.air;
    int i, at = -1, to;
    if (!made[1].fogSize) for (i = 0; i < AIRS; i++) map_air_read(k_airs[i].air, &made[i]);
    text(x, y, GREY, "What is in the air"); y += 10 * U;
    for (i = 0; i < AIRS; i++) if (!memcmp(a, &made[i], sizeof(*a))) at = i;
    if (a->own) at = 0;
    to = at;
    if (button(x, y, 10 * U, 0, "<")) to = at <= 0 ? AIRS - 1 : at - 1;
    if (button(x + w - 10 * U, y, 10 * U, 0, ">")) to = (at + 1) % AIRS;
    text_part(x + 13 * U, y + 2 * U, YELLOW, at < 0 ? "Your own" : k_airs[at].name, (w - 26 * U) / (6 * U));
    y += 16 * U;
    if (to != at) { change(); *a = made[to]; return; }
    if (a->own) {
        lines(x, y, w, GREY, "What the level has that this is made of, as it is set in the options: clouds over the lake of Ynt Eggs, rain in Ynt Weeds, fog in the Castle. The arrows choose another.");
        return;
    }
    for (i = 0; i < 4; i++) if (button(x + w * i / 4, y, w / 4 - U, part == i, k_parts[i])) part = i;
    s_air_y = y + 18 * U;
    if (part == 0) {
        air_row(x, w, "Fog", &a->fog, 10, NULL);
        air_row(x, w, "High", &a->high, 4, NULL);
        air_row(x, w, "Size", &a->fogSize, 10, NULL);
        air_row(x, w, "Speed", &a->fogSpeed, 10, NULL);
        air_colour(x, w, &a->r, 2, 120, NULL);
        lines(x, s_air_y + 3 * U, w, GREY, "It lies on the floors, rolls off their ends, and goes with the wind.");
    } else if (part == 1) {
        air_row(x, w, "Wind", &a->wind, 2, NULL);
        air_row(x, w, "Rises", &a->up, 1, NULL);
        air_row(x, w, "Gusts", &a->weather, 1, k_winds);
        if (a->weather == AIR_GUSTS) air_row(x, w, "Harder", &a->gust, 10, NULL);
        if (a->weather == AIR_GUSTS || a->sway) air_row(x, w, "Every s", &a->every, 1, NULL);
        air_row(x, w, "Turns", &a->sway, 5, NULL);
        air_row(x, w, "Eddies", &a->swirl, 5, NULL);
        air_row(x, w, "Stirred", &a->stir, 10, NULL);
        lines(x, s_air_y + 3 * U, w, GREY, "Less than 0 blows to the left. Gusts can go with the clouds in the sky, or be its own. Stirred: how much Klaymen and the others move it.");
    } else if (part == 2) {
        air_row(x, w, "What", &a->grains, 1, k_grains);
        air_row(x, w, "Many", &a->count, 100, NULL);
        air_row(x, w, "Large %", &a->large, 5, NULL);
        lines(x, s_air_y + 3 * U, w, GREY, "It flies with the wind, and snow and dust lie where they land.");
    } else {
        air_row(x, w, "What", &a->sky, 1, k_sky);
        air_row(x, w, "Thick", &a->thick, 10, NULL);
        air_row(x, w, "Size", &a->skySize, 10, NULL);
        air_row(x, w, "Speed", &a->skySpeed, 10, NULL);
        air_colour(x, w, &a->skyR, 5, 220, "All 0: as the level");
        s_air_y += 4 * U;
        air_row(x, w, "Birds s", &a->birds, 5, NULL);
        air_row(x, w, "Flock", &a->most, 1, NULL);
        lines(x, s_air_y + 3 * U, w, GREY, "Between the far layers. Speed below 0 goes to the right. Birds: a flock every so many seconds, 0 = none.");
    }
}

/* ---- one out of nothing ------------------------------------------------------------ */

static MapRecipe s_recipe = { "SCIE", 2, 240, 80, 1, 0, 1, 2, 2, 0, "", 1, FLOW_WINDING, 2, 2, 2 };
static StageLevel s_levels[32];
static int s_levelCount;
static int level_of(const char *id) {
    int i;
    if (!s_levelCount) s_levelCount = stage_levels(s_levels, 32);
    for (i = 0; i < s_levelCount; i++) if (!strcmp(s_levels[i].id, id)) return i;
    return 0;
}
static Joiner *recipe_joiner(void) {
    static Stage probe;
    if (map_play_of(s_recipe.base) != MAP_FOOT) return NULL;
    probe.map.on = 1;
    strcpy(probe.map.base, s_recipe.base);
    probe.map.part = s_recipe.part;
    return platform_joiner(&probe);
}
static int s_empty;
/* A part of the game as it is, to go on from. */
static void make_copy(void) {
    char was[8] = "";
    int part = s_now->map.on && s_now->map.look[0] ? editor_look_of(was, sizeof(was)) : 0;
    Stage *m = part ? map_from_stage(s_recipe.base, s_recipe.part, was, part) : map_from_stage(s_recipe.base, s_recipe.part, s_recipe.base, s_recipe.part);
    if (!m) { note("This part of the level cannot be used"); return; }
    if (s_now->map.on) strcpy(m->map.author, s_now->map.author);
    editor_open_map(m, "");
    editor_tool(TOOL_MAKE);
    editor_whole();
}
static void make(void) {
    Joiner *j = recipe_joiner();
    Stage *m = s_empty || (!j && map_play_of(s_recipe.base) == MAP_FOOT) ? map_new(s_recipe.base, s_recipe.part, s_recipe.width, s_recipe.height) : map_generate(&s_recipe, j);
    if (!m) { note("This part of the level cannot be used"); return; }
    strcpy(m->map.play, s_recipe.play);
    if (!j && map_play_of(s_recipe.base) == MAP_FOOT) note("This part has no floor that platforms could be made of");
    if (s_now->map.on && s_now->map.look[0]) {              /* it keeps the tileset that was chosen */
        Stage *other = map_switched(m, s_now->map.look, s_now->map.lookPart, NULL);
        if (other) { stage_close(m); m = other; }
    }
    if (s_now->map.on && !strcmp(s_now->map.base, s_recipe.base) && s_now->map.part == s_recipe.part && !strcmp(s_now->map.look, m->map.look) && !strcmp(s_now->map.play, m->map.play)) editor_put(m);
    else {
        if (s_now->map.on) { strcpy(m->map.title, s_now->map.title); strcpy(m->map.author, s_now->map.author); }
        editor_open_map(m, "");
        editor_tool(TOOL_MAKE);
        editor_whole();
    }
}
static int roll(int n) { return (int)(SDL_GetPerformanceCounter() / 7 % (unsigned)n); }
static void step_level(char *id, int *part, int by, int foot) {
    int i = level_of(id);
    do i = (i + by + s_levelCount) % s_levelCount; while (!map_base_can(s_levels[i].id) || (foot && map_play_of(s_levels[i].id) != MAP_FOOT));
    strcpy(id, s_levels[i].id);
    *part = 1;
}
static void step_base(int by) { step_level(s_recipe.base, &s_recipe.part, by, 0); }
/* Which level, and which part of it: the arrows beside its name. */
static int level_rows(int x, int y, int w, char *id, int *part, int foot) {
    char buf[32];
    if (button(x, y, 10 * U, 0, "<")) step_level(id, part, -1, foot);
    if (button(x + w - 10 * U, y, 10 * U, 0, ">")) step_level(id, part, 1, foot);
    text_part(x + 13 * U, y + 2 * U, WHITE, s_levels[level_of(id)].name, (w - 26 * U) / (6 * U)); y += 12 * U;
    snprintf(buf, sizeof(buf), "%d/%d", *part, s_levels[level_of(id)].stages);
    *part = (int)limit(*part + number_row(x, y, w, "Part", buf), 1, s_levels[level_of(id)].stages);
    return y + 15 * U;
}

int tileset_rows(int x, int y, int w) {
    char id[8], was[8];
    int part, wasPart;
    if (canal_map(s_now) || !map_base_can(s_now->map.on ? s_now->map.base : s_now->id) || map_play_of(s_now->map.on ? s_now->map.base : s_now->id) != MAP_FOOT) return y;
    part = wasPart = editor_look_of(id, sizeof(id));
    strcpy(was, id);
    text(x, y, GREY, "Tileset"); y += 9 * U;
    y = level_rows(x, y, w, id, &part, 1);
    if (strcmp(id, was) || part != wasPart) editor_tileset(id, part);
    return y;
}

/* How it is played: like its level, or in one of the modes. */
static int mode_row(int x, int y, int w) {
    const PlayMode *m = s_recipe.play[0] ? play_mode_named(s_recipe.play) : NULL;
    int i, n = play_mode_count(), at = 0, d;
    if (!n) return y;
    for (i = 0; i < n; i++) if (play_mode_at(i) == m) at = i + 1;
    text(x, y, GREY, "Played"); y += 9 * U;
    d = button(x + w - 10 * U, y, 10 * U, 0, ">") - button(x, y, 10 * U, 0, "<");
    text_part(x + 13 * U, y + 2 * U, WHITE, m ? m->name : "as its level", (w - 26 * U) / (6 * U));
    if (d) {
        at = (at + d + n + 1) % (n + 1);
        m = play_mode_at(at - 1);
        snprintf(s_recipe.play, sizeof(s_recipe.play), "%s", m ? m->word : "");
        if (m) {
            if (m->base) { strcpy(s_recipe.base, m->base); s_recipe.part = 1; }
            s_recipe.width = m->width;
            s_recipe.height = m->height;
            s_recipe.closed = s_recipe.stage = 0;
        } else if (map_play_of(s_recipe.base) == MAP_WATER) { s_recipe.width = 200; s_recipe.height = 52; }
    }
    return y + 15 * U;
}

void make_panel(int x, int y, int w) {
    static const char *const how[4] = { "none", "few", "some", "many" }, *const rough[4] = { "easy", "some", "more", "wild" }, *const sparse[4] = { "close", "some", "wide", "far" }, *const ours[4] = { "none", "few", "as there", "many" };
    static char of[17];
    MapRecipe was;
    int d, half = w / 2 - U, again = 0, water;
    char buf[32];
    const PlayMode *mode;
    if (s_now->map.on && strcmp(of, s_now->map.key)) {          /* it goes on from the map that is open */
        strcpy(of, s_now->map.key);
        if (strcmp(s_recipe.base, s_now->map.base)) s_recipe.closed = 0;
        strcpy(s_recipe.base, s_now->map.base);
        s_recipe.part = s_now->map.part;
        strcpy(s_recipe.play, s_now->map.play);
        s_recipe.width = (int)limit(s_now->header.width, 40, MAP_WIDE);
        s_recipe.height = (int)limit(s_now->header.height, 26, MAP_HIGH);
    }
    was = s_recipe;
    y = mode_row(x, y, w);
    mode = s_recipe.play[0] ? play_mode_named(s_recipe.play) : NULL;
    if (!mode || !mode->base) {
        text(x, y, GREY, "Made of"); y += 9 * U;
        y = level_rows(x, y, w, s_recipe.base, &s_recipe.part, s_recipe.stage);
    }
    if (!mode && button(x, y, half, !s_recipe.stage, "By chance")) s_recipe.stage = 0;
    if (!mode && button(x + w / 2, y, half, s_recipe.stage, "As it is") && !s_recipe.stage) {
        s_recipe.stage = 1;
        if (map_play_of(s_recipe.base) != MAP_FOOT) step_level(s_recipe.base, &s_recipe.part, 1, 1);
    }
    if (!mode) y += 15 * U;
    if (s_recipe.stage) {
        lines(x, y, w, GREY, "This part of the game as it is, to change as you like. 1 Tiles has other tilesets for it.");
        if (memcmp(&was, &s_recipe, sizeof(was))) make_copy();
        return;
    }
    water = map_play_of(s_recipe.base) == MAP_WATER;
    if (water && !mode && map_play_of(was.base) != MAP_WATER) { s_recipe.closed = 0; s_recipe.height = 52; s_recipe.width = 200; }
    if (mode) { }
    else if (water) {
        if (button(x, y, half, !s_recipe.closed, "One way")) s_recipe.closed = 0;
        if (button(x + w / 2, y, half, s_recipe.closed, "Islands")) s_recipe.closed = 1;
    } else if (button(x, y, half, !s_recipe.closed, "Open") && s_recipe.closed) { s_recipe.closed = 0; s_recipe.flow = FLOW_WINDING; s_recipe.height = 80; s_recipe.width = 240; }
    if (!mode && !water && button(x + w / 2, y, half, s_recipe.closed, "Floors") && !s_recipe.closed) { s_recipe.closed = 1; s_recipe.height = 60; s_recipe.width = 80; }
    if (!mode) y += 15 * U;
    if (!mode && !water && !s_recipe.closed) {      /* where the way goes; each has a size that suits it, as on the disc */
        static const char *const flow[FLOWS] = { "along", "up", "down", "winding" };
        static const short k_size[FLOWS][2] = { { 180, 40 }, { 80, 160 }, { 80, 140 }, { 240, 80 } };
        d = number_row(x, y, w, "Way", flow[s_recipe.flow]); y += 12 * U;
        if (d) {
            s_recipe.flow = (s_recipe.flow + (d > 0 ? 1 : FLOWS - 1)) % FLOWS;
            s_recipe.width = k_size[s_recipe.flow][0];
            s_recipe.height = k_size[s_recipe.flow][1];
        }
    }
    snprintf(buf, sizeof(buf), "%d", s_recipe.width);
    d = number_row(x, y, w, "Width", buf); y += 12 * U;
    if (!mode) s_recipe.width = (int)limit(s_recipe.width + d * 10, 40, MAP_WIDE);
    snprintf(buf, sizeof(buf), "%d", s_recipe.height);
    d = number_row(x, y, w, "Height", buf); y += 12 * U;
    s_recipe.height = (int)limit(s_recipe.height + d * (mode ? 8 : 2), 26, MAP_HIGH);
    if (s_recipe.width * s_recipe.height > MAP_CELLS) { s_recipe.width = was.width; s_recipe.height = was.height; }
    d = number_row(x, y, w, water ? "Turns" : "Rough", rough[s_recipe.rough]); y += 12 * U;
    s_recipe.rough = (int)limit(s_recipe.rough + d, 0, 3);
    if (!water && !mode && !s_recipe.closed) {      /* how much of his jumps the way asks for */
        d = number_row(x, y, w, "Gaps", sparse[s_recipe.sparse]); y += 12 * U;
        s_recipe.sparse = (int)limit(s_recipe.sparse + d, 0, 3);
        d = number_row(x, y, w, "Movers", ours[s_recipe.movers]); y += 12 * U;
        s_recipe.movers = (int)limit(s_recipe.movers + d, 0, 3);
        d = number_row(x, y, w, "Clocks", ours[s_recipe.tricks]); y += 12 * U;       /* and switches */
        s_recipe.tricks = (int)limit(s_recipe.tricks + d, 0, 3);
        d = number_row(x, y, w, "Secrets", how[s_recipe.secrets]); y += 12 * U;
        s_recipe.secrets = (int)limit(s_recipe.secrets + d, 0, 3);
    }
    d = number_row(x, y, w, mode ? "Foes" : water ? "Mines" : "Monkeys", how[s_recipe.enemies]); y += 12 * U;
    s_recipe.enemies = (int)limit(s_recipe.enemies + d, 0, 3);
    d = number_row(x, y, w, "Treats", how[s_recipe.treats]); y += 12 * U;
    s_recipe.treats = (int)limit(s_recipe.treats + d, 0, 3);
    snprintf(buf, sizeof(buf), "%d", s_recipe.seed);
    d = number_row(x, y, w, "Number", buf); y += 16 * U;
    s_recipe.seed = (int)limit(s_recipe.seed + d, 1, 99999);
    if (button(x, y, w, 0, "Another one")) { s_recipe.seed = s_recipe.seed % 99999 + 1; again = 1; }
    y += 13 * U;
    if (button(x, y, w, 0, "Surprise me")) {
        int n = mode && mode->base ? -1 : roll(17);
        while (n-- >= 0) step_base(1);
        s_recipe.part = 1 + roll(s_levels[level_of(s_recipe.base)].stages);
        s_recipe.closed = roll(4) == 0;
        s_recipe.width = s_recipe.closed ? 60 + roll(5) * 10 : 120 + roll(16) * 10;
        s_recipe.height = s_recipe.closed ? 50 + roll(5) * 10 : 36 + roll(4) * 4;
        s_recipe.flow = roll(5) % FLOWS;
        if (!s_recipe.closed && s_recipe.flow == FLOW_WINDING) { s_recipe.width = 200 + roll(12) * 10; s_recipe.height = 70 + roll(4) * 10; }
        else if (!s_recipe.closed && s_recipe.flow != FLOW_ACROSS) { s_recipe.width = 60 + roll(5) * 10; s_recipe.height = 120 + roll(13) * 10; }
        if (map_play_of(s_recipe.base) == MAP_WATER) { s_recipe.width = 160 + roll(12) * 12; s_recipe.height = 44 + roll(6) * 8; }
        if (mode) { s_recipe.closed = 0; s_recipe.width = mode->width; s_recipe.height = mode->height - 40 + roll(20) * 8; }
        s_recipe.rough = roll(4);
        s_recipe.sparse = roll(4);
        s_recipe.movers = 1 + roll(3);
        s_recipe.tricks = 1 + roll(3);
        s_recipe.secrets = 1 + roll(2);
        s_recipe.enemies = 1 + roll(3);
        s_recipe.treats = 1 + roll(3);
        s_recipe.seed = 1 + roll(99999);
        again = 1;
    }
    y += 13 * U;
    if (button(x, y, w, s_empty, "Empty")) { s_empty = !s_empty; again = 1; }
    y += 17 * U;
    y = lines(x, y, w, GREY, "The same number makes the same map.") + 3 * U;
    lines(x, y, w, GREY, "What you changed by hand is gone with the next one: Undo has it.");
    if (memcmp(&was, &s_recipe, sizeof(was)) || again) {
        if (!again) s_empty = 0;
        make();
        if (was.width != s_recipe.width || was.height != s_recipe.height) editor_whole();
    }
}

/* ---- all of them --------------------------------------------------------------------- */

enum { MOST = 400 };
static MapEntry *s_maps;
static int s_mapCount, s_at = -1, s_scroll, s_sure;
static Stage *s_seen;                       /* the chosen one */
static char s_said[220];
static void choose(int i) {
    char why[200];
    stage_close(s_seen);
    s_seen = NULL;
    s_said[0] = 0;
    s_sure = 0;
    s_at = i;
    if (i < 0) return;
    s_seen = map_load(s_maps[i].path, why, sizeof(why));
    if (why[0]) snprintf(s_said, sizeof(s_said), "%s%s", s_seen ? "" : "It ", why);
}
void maps_show(const char *path) {
    int i, found = -1;
    if (!s_maps) s_maps = calloc(MOST, sizeof(*s_maps));
    s_mapCount = map_list(s_maps, MOST);
    for (i = 0; path && i < s_mapCount; i++) if (!strcmp(s_maps[i].path, path)) found = i;
    if (found < 0 && s_mapCount) found = 0;
    choose(found);
    if (found >= s_scroll + 6 || found < s_scroll) s_scroll = found > 2 ? found - 2 : 0;
    type_what(NOTHING);
    editor_maps = 1;
}
void maps_dropped(const char *path) {
    char to[1200], why[200];
    if (!map_import(path, to, sizeof(to), why, sizeof(why))) {
        maps_show(NULL);
        snprintf(s_said, sizeof(s_said), "%.60s %.150s", strrchr(path, '/') ? strrchr(path, '/') + 1 : path, why);
        return;
    }
    maps_show(to);
    if (why[0]) snprintf(s_said, sizeof(s_said), "Added. %s", why);
    else if (s_seen) snprintf(s_said, sizeof(s_said), "Added.");
}

/* What one can stand on, very small. */
static void small_picture(const Stage *s, int x, int y, int w, int h) {
    double by = (double)w / s->header.width;
    int i, k, tx, ty;
    box(x, y, w, h, 0x0A0A10FF);
    if (by * s->header.height > h) by = (double)h / s->header.height;
    x += (int)(w - by * s->header.width) / 2;
    y += (int)(h - by * s->header.height) / 2;
    box(x, y, by * s->header.width, by * s->header.height, 0x283048FF);
    for (ty = 0; ty < s->header.height; ty++) for (tx = 0; tx < s->header.width; tx = i) {
        i = tx + 1;
        if (!(k = stage_kind_at(s, tx, ty))) continue;
        while (i < s->header.width && stage_kind_at(s, i, ty) == k) i++;
        box(x + tx * by, y + ty * by, (i - tx) * by, by < 1 ? 1 : by, k == 0x5B ? 0x802020FF : 0xC8C8D8FF);
    }
    for (i = 0; i < s->objectCount; i++) {
        const StageObject *o = &s->objects[i];
        int layer = o->layer & 15, big = layer == 2 && (o->type == 42 || o->type == 10);
        box(x + o->x * by / TILE - U / 2, y + o->y * by / TILE - U / 2, big ? 2 * U : U, big ? 2 * U : U, layer == 1 ? RED : big ? GREEN : YELLOW);
    }
    box(x + s->header.startX * by - U, y + s->header.startY * by - U, 2 * U, 2 * U, WHITE);
}

void maps_window(void) {
    int w = 306 * U, h = 214 * U, x = (s_w - w) / 2, y = (s_h - h) / 2, i, rows = 7, lx = x + 6 * U, rx = x + 156 * U, rw = 144 * U;
    editor_drawing = WINDOW_MAPS;
    box(0, 0, s_w, s_h, 0x00000090);
    box(x, y, w, h, 0x202030FF);
    frame(x, y, w, h, U, LINE);
    pen(x + 6 * U, y + 4 * U, U * 0.75, YELLOW, "Maps");
    if (button(x + w - 14 * U, y + 3 * U, 11 * U, 0, "X")) editor_maps = 0;
    /* The list. */
    y += 18 * U;
    if (over(lx, y, 144 * U, rows * 21 * U) && in.wheel) s_scroll -= in.wheel * 2;
    s_scroll = (int)limit(s_scroll, 0, s_mapCount - rows);
    for (i = s_scroll; i < s_mapCount && i < s_scroll + rows; i++) {
        const MapEntry *e = &s_maps[i];
        int ry = y + (i - s_scroll) * 21 * U;
        if (button_raw(lx, ry, 142 * U, 20 * U, i == s_at, over(lx, ry, 142 * U, 20 * U), "")) choose(i);
        if (i == s_at) ui_picture(SPR_OBJECT_BALL_COLLECT_ONE, lx + 3 * U, ry + 4 * U, 12 * U);
        text_part(lx + 18 * U, ry + 2 * U, WHITE, e->title, 20);
        text(lx + 18 * U, ry + 11 * U, i == s_at ? WHITE : GREY, "%.14s %dx%d", e->play[0] ? play_mode_named(e->play) ? play_mode_named(e->play)->name : e->play : s_levels[level_of(e->base)].name, e->width, e->height);
    }
    if (s_mapCount > rows) box(lx + 143 * U, y + rows * 21 * U * s_scroll / s_mapCount, U, rows * 21 * U * rows / s_mapCount, GREY);
    if (!s_mapCount) lines(lx, y + 4 * U, 140 * U, GREY, "There are none yet. Make one with New map, or drop a file that ends in .smm on this window.");
    /* The chosen one. */
    if (s_seen) {
        MapIssue list[12];
        static const Stage *of;
        static int wrong, odd, pc;
        static char worst[100];
        int ry = y, third = rw / 3;
        if (of != s_seen) {
            int n = map_check(s_seen, list, 12);
            of = s_seen;
            wrong = odd = pc = 0;
            worst[0] = 0;
            if (n) strcpy(worst, list[0].text);
            for (i = 0; i < n; i++) { wrong += list[i].how == MAP_WRONG; odd += list[i].how == MAP_ODD; pc += list[i].how == MAP_PC_ONLY; }
        }
        small_picture(s_seen, rx, ry, rw, 62 * U); ry += 66 * U;
        text_part(rx, ry, YELLOW, s_seen->map.title, 24); ry += 10 * U;
        text(rx, ry, GREY, "%s%.21s", s_seen->map.author[0] ? "by " : "", s_seen->map.author); ry += 10 * U;
        if (wrong) ui_picture(SPR_OPTION_MONKEY_IDLE, rx + rw - 26 * U, ry - 12 * U, 26 * U);
        text(rx, ry, wrong ? RED : GREEN, wrong ? "Not finished" : odd ? "Can be played, but:" : pc ? "Good, for PC only" : "Good, also for a PSX"); ry += 10 * U;
        if (wrong || odd) ry = lines(rx, ry, rw, GREY, worst);
        ry = y + 132 * U;
        if (button(rx, ry, third - 2 * U, !wrong, "Play") && !wrong) {
            editor_open_map(stage_whole(s_seen), s_maps[s_at].path);
            if (!editor_maps) editor_play();
            return;
        }
        if (button(rx + third, ry, third - 2 * U, 0, "Edit")) { editor_open_map(stage_whole(s_seen), s_maps[s_at].path); return; }
        if (button(rx + 2 * third, ry, third, s_sure, s_sure ? "Sure?" : "Delete")) {
            if (!s_sure) s_sure = 1;
            else if (file_delete(s_maps[s_at].path)) { maps_show(NULL); return; }
            else snprintf(s_said, sizeof(s_said), "It cannot be deleted.");
        }
    }
    y += 150 * U;
    if (button(lx, y, 142 * U, 0, "New map")) {
        editor_maps = 0;
        s_recipe.seed = 1 + roll(99999);
        s_empty = 0;
        make();
        editor_tool(TOOL_MAKE);
        return;
    }
    if (s_said[0]) lines(rx, y - 2 * U, rw, YELLOW, s_said);
    lines(lx, y + 15 * U, 290 * U, GREY, "To add a map from someone else, drop its .smm file on this window. To give one away, send the file.");
}
