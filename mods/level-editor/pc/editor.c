/* =============================================================================
 * editor.c  --  the level editor
 * =============================================================================
 * It works on a copy of one stage (stage.h) and draws it itself, at any size.
 * Going back to the game starts the stage again with the changes in it.
 * What the mouse did since the last picture is in `in`; the panels are drawn and
 * asked at the same time (button, number_row).
 *
 * PORT_EDIT=1 opens it at the start. PORT_EDIT_SCRIPT names a file of test input,
 * one step a picture: see read_script.
 * ========================================================================== */
#include "disc_assets.h"
#include "editor.h"

#include <SDL2/SDL.h>
#include "port_gl.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor_ui.h"
#include "Game/asset_ids.h"
#include "host_options.h"
#include "joiner.h"
#include "maps.h"
#include "play_mode.h"
#include "port_files.h"
#include "port_hal.h"
#include "port_runtime.h"
#include "stage.h"
#include "title.h"

typedef unsigned char U8;
typedef unsigned short U16;
typedef unsigned U32;

enum { TILE = 16, SCREEN_W = 320, SCREEN_H = 240, TILE_BITS = 0xFFF, WHOLE = 0x10000 };
enum { STAMP = 64, UNDO = 80 };

/* ---- what is being edited ------------------------------------------------- */

Stage *s_disc, *s_now;
static char s_path[1200];                      /* of the map that s_now is; empty = it has no file yet */
static Stage *s_undo[UNDO], *s_redo[UNDO];
static int s_undos, s_redos;
static unsigned s_rev, s_saved, s_played, s_next_rev = 1;       /* of s_now */
static unsigned s_undo_rev[UNDO], s_redo_rev[UNDO];

static int s_tool, s_layer, s_hidden, s_show_ground, s_show_objects = 1, s_show_grid;
double s_x, s_y, s_zoom = 2;
static struct { int w, h, kinds; U16 cell[STAMP * STAMP]; U8 kind[STAMP * STAMP]; } s_stamp;
static int s_piece = -1, s_show_pieces, s_piece_scroll;     /* the set piece in hand */
static int s_with_ground, s_tint, s_kind = 2, s_object = -1, s_zone = -1, s_add = -1;
static int s_tile_scroll, s_list_scroll;
static char s_note[160];
static unsigned s_note_until;
static int s_leave, s_quit;                     /* 1 = back, 2 = play here, 3 = play from the start */
static Stage *s_ask_map;
static char s_ask_path[1200];
static int s_from_menu;                         /* opened there: it goes back there */
int editor_maps, editor_window, editor_drawing;
static int s_ask, s_ask_level, s_ask_stage;     /* not saved: 1 = another stage, 2 = the program ends, 3 = a map, 4 = back to the menu */

void note(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vsnprintf(s_note, sizeof(s_note), format, args);
    va_end(args);
    s_note_until = SDL_GetTicks() + 4000;
    port_log("editor: %s", s_note);
}

static void drop(Stage **list, int *count) {
    while (*count) stage_free_copy(list[--*count]);
}
/* Call this before every change. */
void change(void) {
    if (s_undos == UNDO) {
        stage_free_copy(s_undo[0]);
        memmove(s_undo, s_undo + 1, sizeof(s_undo[0]) * (UNDO - 1));
        memmove(s_undo_rev, s_undo_rev + 1, sizeof(s_undo_rev[0]) * (UNDO - 1));
        s_undos--;
    }
    s_undo_rev[s_undos] = s_rev;
    s_undo[s_undos++] = stage_copy(s_now);
    drop(s_redo, &s_redos);
    s_rev = s_next_rev++;
}
void changed_more(void) { s_rev = s_next_rev++; }
static void tiles_changed(void);
static const U8 *s_tiles_of;                 /* whose tiles are in the textures */
static void step_back(int forward) {
    Stage **from = forward ? s_redo : s_undo, **to = forward ? s_undo : s_redo;
    unsigned *fromRev = forward ? s_redo_rev : s_undo_rev, *toRev = forward ? s_undo_rev : s_redo_rev;
    int *fromCount = forward ? &s_redos : &s_undos, *toCount = forward ? &s_undos : &s_redos;
    if (!*fromCount) { note(forward ? "Nothing to redo" : "Nothing to undo"); return; }
    toRev[*toCount] = s_rev;
    to[(*toCount)++] = s_now;
    s_now = from[--*fromCount];
    s_rev = fromRev[*fromCount];
    s_object = s_zone = -1;
    if (s_tiles_of != s_now->tileFile) tiles_changed();
}

/* ---- drawing -------------------------------------------------------------- */

int U = 2;
int s_w, s_h, s_map_w, s_map_t, s_map_b;
static GLuint s_font_tex, s_tiles_tex[2];       /* half mixed, added */
enum { ATLAS = 1024, ATLAS_ROW = ATLAS / TILE };

static void colour(U32 c) { glColor4ub((GLubyte)(c >> 24), (GLubyte)(c >> 16), (GLubyte)(c >> 8), (GLubyte)c); }
static void quad(double x, double y, double w, double h) {
    glBegin(GL_QUADS);
    glVertex2d(x, y); glVertex2d(x + w, y); glVertex2d(x + w, y + h); glVertex2d(x, y + h);
    glEnd();
}
void box(double x, double y, double w, double h, U32 c) {
    glDisable(GL_TEXTURE_2D);
    colour(c);
    quad(x, y, w, h);
}
void frame(double x, double y, double w, double h, double thick, U32 c) {
    box(x, y, w, thick, c);
    box(x, y + h - thick, w, thick, c);
    box(x, y + thick, thick, h - 2 * thick, c);
    box(x + w - thick, y + thick, thick, h - 2 * thick, c);
}

static GLuint new_texture(int w, int h, const void *rgba) {
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return tex;
}

/* Small letters: those of the game's debug menu, which has capitals only. */
void text_part(int x, int y, U32 c, const char *text, int most) {
    int i;
    if (!s_font_tex) {
        static U8 px[8][64 * 6][4];
        int ch, col, row;
        for (ch = 33; ch < 96; ch++) {
            const unsigned char *ink = port_art_debug_letter(ch);
            for (row = 0; ink && row < 8; row++) for (col = 0; col < 5; col++) if (ink[row * 8 + col + 2]) memset(px[row][(ch - 32) * 6 + col], 255, 4);
        }
        s_font_tex = new_texture(64 * 6, 8, px);
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, s_font_tex);
    colour(c);
    glBegin(GL_QUADS);
    for (i = 0; text[i] && i < most; i++, x += 6 * U) {
        int ch = (text[i] >= 'a' && text[i] <= 'z' ? text[i] - 32 : text[i]) - 32;
        double l = ch * 6 / 384.0, r = (ch * 6 + 5) / 384.0;
        if (ch <= 0 || ch >= 64) continue;
        glTexCoord2d(l, 0); glVertex2i(x, y);
        glTexCoord2d(r, 0); glVertex2i(x + 5 * U, y);
        glTexCoord2d(r, 1); glVertex2i(x + 5 * U, y + 8 * U);
        glTexCoord2d(l, 1); glVertex2i(x, y + 8 * U);
    }
    glEnd();
}

/* Large ones: the pen of the game's own pages, as in the title menu. It has no signs but these. */
static struct { GLuint tex; int w; } s_pen[128];
static int pen_letter(int c) {
    static const U8 none;
    int i, w = 0, up = c >= 'a' && c <= 'z' ? c - 32 : c;
    const U8 *ink;
    U8 *px;
    if (up <= ' ' || up >= 128) return 0;
    if (s_pen[up].tex) return up;
    if (up == '.' || up == '\'' || up == '-') {
        static U8 dot[TITLE_LETTER_H * 4];
        int line = up == '.' ? TITLE_LINE - 2 : up == '-' ? TITLE_LINE - 6 : TITLE_LINE - 11, high = up == '\'' ? 4 : 2;
        w = up == '-' ? 4 : 2;
        memset(dot, 0, sizeof(dot));
        for (i = line * w; i < (line + high) * w; i++) dot[i] = 235;
        ink = dot;
    } else {
        ink = port_art_letter(up, &w);
    }
    if (!ink || ink == &none || !w) return 0;
    px = malloc((size_t)(w * TITLE_LETTER_H * 4));
    for (i = 0; i < w * TITLE_LETTER_H; i++) { memset(px + i * 4, 255, 3); px[i * 4 + 3] = ink[i]; }
    s_pen[up].tex = new_texture(w, TITLE_LETTER_H, px);
    s_pen[up].w = w;
    free(px);
    return up;
}
enum { PEN_SPACE = 6, PEN_TOP = 5 };            /* lines above a capital */
/* In dots of a letter; -1 = there is a sign in it that the pen lacks. */
int pen_width(const char *t) {
    int w = 0, c;
    for (; *t; t++) {
        if (*t == ' ') { w += PEN_SPACE; continue; }
        if (!(c = pen_letter((U8)*t))) return -1;
        w += s_pen[c].w + 1;
    }
    return w;
}
/* y: the top of its capitals, which are 12 dots high; size: pixels to a dot. */
void pen(double x, double y, double size, U32 c, const char *t) {
    int k;
    glEnable(GL_TEXTURE_2D);
    for (; *t; t++) {
        if (*t == ' ') { x += PEN_SPACE * size; continue; }
        if (!(k = pen_letter((U8)*t))) continue;
        glBindTexture(GL_TEXTURE_2D, s_pen[k].tex);
        colour(c);
        glBegin(GL_QUADS);
        glTexCoord2d(0, 0); glVertex2d(x, y - PEN_TOP * size);
        glTexCoord2d(1, 0); glVertex2d(x + s_pen[k].w * size, y - PEN_TOP * size);
        glTexCoord2d(1, 1); glVertex2d(x + s_pen[k].w * size, y + (TITLE_LETTER_H - PEN_TOP) * size);
        glTexCoord2d(0, 1); glVertex2d(x, y + (TITLE_LETTER_H - PEN_TOP) * size);
        glEnd();
        x += (s_pen[k].w + 1) * size;
    }
}
void text(int x, int y, U32 c, const char *format, ...) {
    char buf[200];
    va_list args;
    va_start(args, format);
    vsnprintf(buf, sizeof(buf), format, args);
    va_end(args);
    text_part(x, y, c, buf, 1000);
}

/* ---- pictures from the disc ----------------------------------------------- */

static U32 get16(const U8 *p) { return p[0] | p[1] << 8; }
static U32 get32(const U8 *p) { return get16(p) | get16(p + 2) << 16; }

/* Colours are already multiplied by how solid they are: added ones have alpha 0. */
static void put_colour(U8 *to, U32 c, int blend) {
    int k, half = blend && c >> 15 && blend != 2, added = blend == 2 && c >> 15;
    if (!c) { memset(to, 0, 4); return; }
    for (k = 0; k < 3; k++) {
        int v = (int)(c >> k * 5 & 31) * 255 / 31;
        to[k] = (U8)(half ? v / 2 : v);
    }
    to[3] = half ? 128 : added ? 0 : 255;
}

typedef struct Picture { unsigned id; int w, h, x, y; U8 *px; GLuint tex; } Picture;
static Picture s_pictures[400];
static int s_picture_count;

/* The first frame of a sprite; w = 0 if the stage does not have it. */
static const Picture *picture(unsigned id) {
    const U8 *f, *a, *at, *data, *palette, *runs;
    Picture *p;
    int i, n, x = 0, y = 0;
    for (i = 0; i < s_picture_count; i++) if (s_pictures[i].id == id) return &s_pictures[i];
    if (s_picture_count == 400) return &s_pictures[0];
    p = &s_pictures[s_picture_count++];
    memset(p, 0, sizeof(*p));
    p->id = id;
    f = id ? stage_sprite(s_disc, id) : NULL;
    if (id && !f) f = evil_find_sprite(id, 0);
    if (!f) return p;
    n = (int)get16(f);
    for (i = 0, a = f + 12; i < n && get32(a) != id; i++) a += 12;
    if (i == n || !get16(a + 4) || !get32(f + 8)) return p;
    at = f + get16(f + 2) + get16(a + 6);
    p->x = (short)get16(at + 6);
    p->y = (short)get16(at + 8);
    p->w = (int)get16(at + 10);
    p->h = (int)get16(at + 12);
    if (p->w < 1 || p->h < 1 || p->w > 512 || p->h > 512) { p->w = 0; return p; }
    runs = f + get32(f + 4) + get32(at + 32);
    palette = f + get32(f + 8);
    p->px = calloc((size_t)(p->w * p->h), 4);
    n = (int)get16(runs);
    data = runs + 2 + n * 2;
    for (i = 0; i < n; i++) {
        U32 run = get16(runs + 2 + i * 2);
        int copy = (int)(run & 255);
        if (run >> 15) { y++; x = 0; }
        for (x += (int)(run >> 8 & 127); copy > 0; copy--, x++, data++) {
            if (x < p->w && y < p->h) put_colour(p->px + (y * p->w + x) * 4, get16(palette + *data * 2), 0);
        }
    }
    p->tex = new_texture(p->w, p->h, p->px);
    return p;
}

static void make_tiles(void) {
    const U8 *pixels = stage_asset(s_now->tileFile, 300, NULL), *which = stage_asset(s_now->tileFile, 301, NULL);
    const U8 *flags = stage_asset(s_now->tileFile, 302, NULL), *palettes = stage_asset(s_now->tileFile, 400, NULL);
    const U8 *moving = stage_asset(s_now->tileFile, 303, NULL);
    const StageHeader *h = &s_now->header;
    int big = h->bigTiles, still = big + h->smallTiles, count = still + h->movingTiles, t, x, y, mode;
    static const unsigned SHEET = 0x21842018u;
    s_tiles_of = s_now->tileFile;
    if (count > ATLAS_ROW * ATLAS_ROW - 1) count = ATLAS_ROW * ATLAS_ROW - 1;
    for (mode = 0; mode < 2; mode++) {
        U8 *px = calloc(ATLAS * ATLAS, 4);
        if (s_tiles_tex[mode]) glDeleteTextures(1, &s_tiles_tex[mode]);
        for (t = 0; pixels && which && palettes && t < count; t++) {
            int blend = flags && flags[t] & 1 ? mode + 1 : 0;
            U8 *to = px + (((t + 1) / ATLAS_ROW) * TILE * ATLAS + ((t + 1) % ATLAS_ROW) * TILE) * 4;
            const U8 *palette = palettes + get32(palettes + 12 + which[t] * 12);
            if (t >= still) {           /* a square of the sheet of moving ones */
                const Picture *p = picture(SHEET);
                int n = moving ? (int)get32(moving + (t - still) * 4) - 1 : -1, across = (p->w + 15) / 16;
                if (!p->px || n < 0) continue;
                for (y = 0; y < TILE; y++) for (x = 0; x < TILE; x++) {
                    int sx = n % across * TILE + x, sy = n / across * TILE + y;
                    if (sx < p->w && sy < p->h) memcpy(to + (y * ATLAS + x) * 4, p->px + (sy * p->w + sx) * 4, 4);
                }
                continue;
            }
            for (y = 0; y < TILE; y++) for (x = 0; x < TILE; x++) {
                int c = t < big ? pixels[t * 256 + y * 16 + x]
                                : pixels[big * 256 + (t - big) * 128 + y * 8 + x / 2] >> (x & 1) * 4 & 15;
                put_colour(to + (y * ATLAS + x) * 4, get16(palette + c * 2), blend);
            }
        }
        s_tiles_tex[mode] = new_texture(ATLAS, ATLAS, px);
        free(px);
    }
}

/* ---- the mouse ------------------------------------------------------------ */

EditorIn in;
static int s_used;                              /* a panel took the click */

int over(int x, int y, int w, int h) {
    return editor_window == editor_drawing && in.x >= x && in.x < x + w && in.y >= y && in.y < y + h;
}
int button_raw(int x, int y, int w, int h, int lit, int hot, const char *label) {
    int most = (w - 2 * U) / (6 * U), wide = strlen(label) > 1 ? pen_width(label) : -1;
    double size = U / 2.0;
    box(x, y, w, h, lit ? LIT : hot ? 0x34344AFF : 0x262634FF);
    box(x, y + h - 1, w, 1, 0x00000060);
    if (wide > 0 && wide * size > w - 5 * U) size = (double)(w - 5 * U) / wide;
    if (wide > 0 && size >= U * 0.36) pen(x + 3 * U, y + (h - 12 * size) / 2, size, lit || hot ? WHITE : 0xDCDCE4FF, label);
    else text_part(x + (strlen(label) == 1 ? (w - 5 * U) / 2 : 3 * U), y + (h - 7 * U) / 2, WHITE, label, most);
    if (!hot || !in.click) return 0;
    s_used = 1;
    return 1;
}
int button(int x, int y, int w, int lit, const char *label) {
    int h = 11 * U;
    return button_raw(x, y, w, h, lit, over(x, y, w, h), label);
}

/* A number with - and +; the wheel changes it too. Returns by how much. */
int number_row(int x, int y, int w, const char *label, const char *value) {
    int b = 11 * U, by = in.ctrl ? 100 : in.shift ? 10 : 1, d = 0;
    text(x + U, y + 2 * U, GREY, "%s", label);
    text_part(x + 58 * U, y + 2 * U, WHITE, value, (w - 58 * U - 2 * b) / (6 * U));
    if (over(x, y, w, b) && in.wheel) { d = in.wheel * by; in.wheel = 0; }
    if (button(x + w - 2 * b, y, b - U, 0, "-")) d = -by;
    if (button(x + w - b, y, b - U, 0, "+")) d = by;
    return d;
}

/* ---- layers --------------------------------------------------------------- */

static int layer_shown(int i) {
    const StageLayer *l = &s_now->layers[i];
    return l->kind != 3 && !l->skip && !(s_hidden >> i & 1);
}
static int moves_with_map(int i) {
    const StageLayer *l = &s_now->layers[i];
    return l->scrollX == WHOLE && l->scrollY == WHOLE && !l->fromRight && !l->fromBottom;
}
static double limit(double v, double low, double high) { return v < low || high < low ? low : v > high ? high : v; }

/* How far a layer is from its place in the level, when the game's camera is on
 * the middle of the map. As World::MakeLayers and the layers' own Place do it. */
static void layer_shift(int i, double *dx, double *dy) {
    const StageLayer *l = &s_now->layers[i];
    double cx = floor(limit(s_x + s_map_w / s_zoom / 2 - SCREEN_W / 2, 0, s_now->header.width * TILE - SCREEN_W));
    double cy = floor(limit(s_y + (s_map_b - s_map_t) / s_zoom / 2 - SCREEN_H / 2, 0, s_now->header.height * TILE - SCREEN_H));
    double ox = floor(cx * l->scrollX / WHOLE), oy = floor(cy * l->scrollY / WHOLE);
    if (l->fromRight) ox = l->w * TILE - SCREEN_W - ox;
    if (l->fromBottom) oy = l->h * TILE - SCREEN_H - oy;
    *dx = moves_with_map(i) ? 0 : cx - ox;
    *dy = moves_with_map(i) ? 0 : cy - oy;
}
static int wrap(int v, int n) { v %= n; return v < 0 ? v + n : v; }

/* The cell of a layer under a place on the map. */
static int cell_at(int i, double wx, double wy, int *col, int *row) {
    const StageLayer *l = &s_now->layers[i];
    double dx, dy;
    layer_shift(i, &dx, &dy);
    *col = (int)floor((wx - dx) / TILE);
    *row = (int)floor((wy - dy) / TILE);
    if (l->repeatY && l->w > 0) *col = wrap(*col, l->w);
    if ((l->repeatX || l->stretchX) && l->h > 0) *row = wrap(*row, l->h);
    *col -= l->l;
    *row -= l->t;
    return *col >= 0 && *row >= 0 && *col < l->r && *row < l->b;
}

void tile_quad(int cell, double x, double y, double size) {
    int t = cell & TILE_BITS;
    double u = (t % ATLAS_ROW) / (double)ATLAS_ROW, v = (t / ATLAS_ROW) / (double)ATLAS_ROW, d = 1.0 / ATLAS_ROW;
    glTexCoord2d(u, v); glVertex2d(x, y);
    glTexCoord2d(u + d, v); glVertex2d(x + size, y);
    glTexCoord2d(u + d, v + d); glVertex2d(x + size, y + size);
    glTexCoord2d(u, v + d); glVertex2d(x, y + size);
}
/* A colour of 128 leaves a tile as it is, so everything is drawn doubled. */
void tiles_on(int mode) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, s_tiles_tex[mode]);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 2);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
void tiles_off(void) {
    glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

double to_x(double wx) { return floor((wx - s_x) * s_zoom + 0.5); }
double to_y(double wy) { return floor((wy - s_y) * s_zoom + 0.5) + s_map_t; }

static void draw_layer(int i) {
    const StageLayer *l = &s_now->layers[i];
    const U16 *cells = s_now->cells[i];
    int wx = l->repeatY ? l->w : 0, wy = l->repeatX || l->stretchX ? l->h : 0, c, r, c0, c1, r0, r1;
    double dx, dy, right = s_x + s_map_w / s_zoom, bottom = s_y + (s_map_b - s_map_t) / s_zoom;
    /* Other layers are dimmed while one is painted on. */
    int dim = s_tool == TOOL_TILES && i != s_layer && s_now->layerCount > 1;
    layer_shift(i, &dx, &dy);
    c0 = (int)floor((s_x - dx) / TILE); c1 = (int)floor((right - dx) / TILE);
    r0 = (int)floor((s_y - dy) / TILE); r1 = (int)floor((bottom - dy) / TILE);
    if (!wx) { if (c0 < l->l) c0 = l->l; if (c1 >= l->l + l->r) c1 = l->l + l->r - 1; }
    if (!wy) { if (r0 < l->t) r0 = l->t; if (r1 >= l->t + l->b) r1 = l->t + l->b - 1; }
    tiles_on(l->kind == 1);
    glBegin(GL_QUADS);
    for (r = r0; r <= r1; r++) {
        int row = (wy ? wrap(r, wy) : r) - l->t;
        if (row < 0 || row >= l->b) continue;
        for (c = c0; c <= c1; c++) {
            int col = (wx ? wrap(c, wx) : c) - l->l, cell;
            const U8 *t;
            if (col < 0 || col >= l->r || !((cell = cells[row * l->r + col]) & TILE_BITS)) continue;
            t = l->colours[cell >> 12];
            glColor3ub((GLubyte)(dim ? t[0] * 5 / 8 : t[0]), (GLubyte)(dim ? t[1] * 5 / 8 : t[1]), (GLubyte)(dim ? t[2] * 5 / 8 : t[2]));
            {
                double x = to_x(c * TILE + dx), y = to_y(r * TILE + dy);
                tile_quad(cell, x, y, to_x((c + 1) * TILE + dx) - x);
            }
        }
    }
    glEnd();
    tiles_off();
}

/* ---- the ground ----------------------------------------------------------- */

/* From Player::HitTile, IsPole and the like. */
static const struct { int kind; const char *name; U32 colour; } k_kinds[] = {
    { 0, "Nothing", GREY }, { 0x65, "Wall", 0x4890FFFF }, { 0x5B, "Pit: death", 0xFF2020FF },
    { 0x7D, "Pole", 0xFFB020FF }, { 0x53, "Lift", 0x40E0E0FF },
    { 0xB5, "Hurts, throws down right", RED }, { 0xB6, "Hurts, throws down", RED }, { 0xB7, "Hurts, throws down left", RED },
    { 0xC9, "Hurts, throws right", RED }, { 0xCB, "Hurts, throws left", RED },
    { 0xDD, "Hurts, throws up right", RED }, { 0xDE, "Hurts, throws up", RED }, { 0xDF, "Hurts, throws up left", RED },
};
enum { KINDS = sizeof(k_kinds) / sizeof(k_kinds[0]) };

static const char *kind_name(int kind) {
    static char buf[40];
    int i;
    for (i = 0; i < KINDS; i++) if (k_kinds[i].kind == kind) return k_kinds[i].name;
    if (kind < 0x3C) {
        int a = port_editor_slope(kind, 0), b = port_editor_slope(kind, 15);
        if (a == 16 && b == 16) return "Ground";
        if (a == b) snprintf(buf, sizeof(buf), "Ground, %d high", a);
        else snprintf(buf, sizeof(buf), "Slope, %d to %d", a, b);
        return buf;
    }
    snprintf(buf, sizeof(buf), "Kind %02X", kind);
    return buf;
}
static void draw_kind(int kind, double x, double y, double size, int alpha) {
    int i;
    U32 c = 0xC060FF00;
    if (!kind) return;
    if (kind < 0x3C) {
        box(x, y, 0, 0, 0x50D07000 | (U32)alpha);
        glBegin(GL_QUADS);
        for (i = 0; i < 16; i++) {
            double h = port_editor_slope(kind, i) * size / 16, l = x + i * size / 16, r = x + (i + 1) * size / 16;
            if (h > 0) { glVertex2d(l, y + size - h); glVertex2d(r, y + size - h); glVertex2d(r, y + size); glVertex2d(l, y + size); }
        }
        glEnd();
        return;
    }
    for (i = 0; i < KINDS; i++) if (k_kinds[i].kind == kind) c = k_kinds[i].colour & 0xFFFFFF00;
    box(x, y, size, size, c | (U32)alpha);
    if (size >= 14 * U) text((int)x + U, (int)y + U, WHITE, "%02X", kind);
}
static void draw_ways(void);
static void draw_ground(int alpha) {
    int x, y, r = (int)((s_x + s_map_w / s_zoom) / TILE), b = (int)((s_y + (s_map_b - s_map_t) / s_zoom) / TILE);
    for (y = (int)limit(floor(s_y / TILE), 0, 1e6); y <= b && y < s_now->header.height; y++) {
        for (x = (int)limit(floor(s_x / TILE), 0, 1e6); x <= r && x < s_now->header.width; x++) {
            int kind = stage_kind_at(s_now, x, y);
            if (kind) draw_kind(kind, to_x(x * TILE), to_y(y * TILE), to_x((x + 1) * TILE) - to_x(x * TILE), alpha);
        }
    }
}

/* ---- objects -------------------------------------------------------------- */

const ObjectKind *object_kind(const StageObject *o) {
    const ObjectKind *found = NULL;
    int i;
    for (i = 0; i < kind_count(); i++) {
        const ObjectKind *k = kind_at(i);
        if (k->type != o->type || k->layer != (o->layer & 15)) continue;
        if (k->group == o->group || k->group < 0) return k;
        if (!found) found = k;
    }
    return found;
}
/* What a player would call them; the others are as in object_list.c. page: where they are in the list. */
enum { PAGE_ENEMIES, PAGE_TREATS, PAGE_MOVING, PAGE_ALL, PAGES };
static const struct { U8 layer, type, page; const char *name; } k_called[] = {
    { 1, 25, PAGE_ENEMIES, "Skullmonkey, walks a bit" }, { 1, 26, PAGE_ENEMIES, "Skullmonkey, walks" }, { 1, 27, PAGE_ENEMIES, "Skullmonkey, walks far" },
    { 1, 8, PAGE_ENEMIES, "Blue one, walks a bit" }, { 1, 9, PAGE_ENEMIES, "Blue one, walks" }, { 1, 10, PAGE_ENEMIES, "Blue one, walks far" },
    { 1, 5, PAGE_ENEMIES, "Hot one, walks a bit" }, { 1, 6, PAGE_ENEMIES, "Hot one, walks" }, { 1, 7, PAGE_ENEMIES, "Hot one, walks far" },
    { 1, 35, PAGE_ENEMIES, "Ynt, walks a bit" }, { 1, 36, PAGE_ENEMIES, "Ynt, walks" }, { 1, 37, PAGE_ENEMIES, "Ynt, walks far" },
    { 1, 45, PAGE_ENEMIES, "Jumping monkey" }, { 1, 21, PAGE_ENEMIES, "Jumping monkey, bursts" }, { 1, 28, PAGE_ENEMIES, "Monkey in a hole" }, { 1, 29, PAGE_ENEMIES, "Monkey with a spear" },
    { 1, 23, PAGE_ENEMIES, "Flying monkey" }, { 1, 24, PAGE_ENEMIES, "Flying monkey, strong" }, { 1, 22, PAGE_ENEMIES, "Flying one, comes back" },
    { 1, 33, PAGE_ENEMIES, "Flying ynt" }, { 1, 34, PAGE_ENEMIES, "Flying ynt, strong" }, { 1, 102, PAGE_ENEMIES, "Flying bird" },
    { 1, 101, PAGE_ENEMIES, "Small bird" }, { 1, 103, PAGE_ENEMIES, "Small bird, second" },
    { 1, 48, PAGE_ENEMIES, "Ball eater" }, { 1, 49, PAGE_ENEMIES, "Ball eater, second" }, { 1, 50, PAGE_ENEMIES, "Ball eater, third" },
    { 1, 105, PAGE_ENEMIES, "Snow blower" }, { 1, 106, PAGE_ENEMIES, "Snow blower, second" }, { 1, 107, PAGE_ENEMIES, "Snow blower, third" }, { 1, 127, PAGE_ENEMIES, "Snow blower, frozen" }, { 1, 67, PAGE_ENEMIES, "Shooter" },
    { 1, 68, PAGE_ENEMIES, "Head shooter" }, { 1, 109, PAGE_ENEMIES, "Hovering robot" }, { 1, 30, PAGE_ENEMIES, "Mine that waits" }, { 3, 25, PAGE_ENEMIES, "Mine" },
    { 1, 81, PAGE_ENEMIES, "Fire ball" }, { 1, 82, PAGE_ENEMIES, "Fire vent" }, { 1, 85, PAGE_ENEMIES, "Fire vent, large" },
    { 2, 42, PAGE_TREATS, "Exit" }, { 2, 10, PAGE_TREATS, "Checkpoint" }, { 2, 2, PAGE_TREATS, "Clay ball" }, { 2, 3, PAGE_TREATS, "Green bullets" }, { 2, 9, PAGE_TREATS, "Extra life" },
    { 2, 8, PAGE_TREATS, "Halo" }, { 2, 24, PAGE_TREATS, "Swirly Q" }, { 2, 23, PAGE_TREATS, "1970's icon" }, { 2, 41, PAGE_TREATS, "Surprise ball" }, { 2, 12, PAGE_TREATS, "Universe Enema" },
    { 2, 13, PAGE_TREATS, "Phart Head" }, { 2, 16, PAGE_TREATS, "Phoenix Hand" }, { 2, 14, PAGE_TREATS, "Super Willie" }, { 2, 26, PAGE_TREATS, "Hamster" }, { 2, 11, PAGE_TREATS, "Yellow bird" },
    { 2, 21, PAGE_TREATS, "Makes him small" }, { 2, 22, PAGE_TREATS, "Makes him large" }, { 2, 43, PAGE_TREATS, "Exit (3 Swirly Qs)" }, { 2, 44, PAGE_TREATS, "Exit (1970's)" }, { 2, 45, PAGE_TREATS, "Sign" },
};
enum { CALLED = sizeof(k_called) / sizeof(k_called[0]) };
static int called(const ObjectKind *k) {
    int i;
    for (i = 0; i < CALLED; i++) if (k_called[i].layer == k->layer && k_called[i].type == k->type) return i;
    return -1;
}
static const char *kind_called(const ObjectKind *k) { int i = called(k); return i < 0 ? k->name : k_called[i].name; }
static const char *object_name(const StageObject *o) {
    static char buf[32];
    const ObjectKind *k = object_kind(o);
    if (k) return kind_called(k);
    snprintf(buf, sizeof(buf), "%d:%d, not used", o->layer, o->type);
    return buf;
}
/* What to draw and click, in the level. */
static const Picture *object_box(const StageObject *o, double *x, double *y, double *w, double *h) {
    const ObjectKind *k = object_kind(o);
    const Picture *p = k ? picture(k->sprite) : NULL;
    if (p && p->w) {
        *x = o->x + p->x; *y = o->y + p->y; *w = p->w; *h = p->h;
        return p;
    }
    *x = o->x - 8; *y = o->y - 8; *w = *h = 16;
    return NULL;
}
static void draw_picture(const Picture *p, double x, double y, double w, double h, U32 c) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, p->tex);
    colour(c);
    glBegin(GL_QUADS);
    glTexCoord2d(0, 0); glVertex2d(x, y);
    glTexCoord2d(1, 0); glVertex2d(x + w, y);
    glTexCoord2d(1, 1); glVertex2d(x + w, y + h);
    glTexCoord2d(0, 1); glVertex2d(x, y + h);
    glEnd();
}
/* The first picture of a sprite as a part of a window, in a square of so many pixels, at most as large as the game's own. */
void ui_picture(unsigned id, int x, int y, int size) {
    const Picture *p = picture(id);
    double by, most;
    if (!p->w) return;
    most = p->w > p->h ? p->w : p->h;
    by = most * U > size ? size / most : U;
    draw_picture(p, x, y, p->w * by, p->h * by, WHITE);
}
static void draw_objects(void) {
    int i, faint = s_tool != TOOL_OBJECTS;
    for (i = 0; i < s_now->objectCount; i++) {
        const StageObject *o = &s_now->objects[i];
        double x, y, w, h;
        const Picture *p = object_box(o, &x, &y, &w, &h);
        double l = to_x(x), t = to_y(y);
        w *= s_zoom; h *= s_zoom;
        if (l > s_map_w || t > s_map_b || l + w < 0 || t + h < s_map_t) continue;
        if (p) {
            draw_picture(p, l, t, w, h, faint ? 0xFFFFFFB0 : WHITE);
        } else {
            box(l, t, w, h, 0xC060FF60);
            frame(l, t, w, h, 1, 0xC060FFFF);
            if (s_zoom >= 1.5) text((int)l, (int)(t + h) + 1, 0xE0B0FFFF, "%s", object_name(o));
        }
        if (faint) continue;
        if (i == s_object) {
            frame(l - 2, t - 2, w + 4, h + 4, 2, YELLOW);
            frame(to_x(o->l), to_y(o->t), (o->r - o->l) * s_zoom, (o->b - o->t) * s_zoom, 1, 0xFFD840A0);
        } else if (in.x >= l && in.x < l + w && in.y >= t && in.y < t + h && in.x < s_map_w && s_add < 0) {
            frame(l - 1, t - 1, w + 2, h + 2, 1, WHITE);
        }
    }
}
static int object_at(double wx, double wy) {
    int i;
    for (i = s_now->objectCount - 1; i >= 0; i--) {
        double x, y, w, h;
        object_box(&s_now->objects[i], &x, &y, &w, &h);
        if (wx >= x && wx < x + w && wy >= y && wy < y + h) return i;
    }
    return -1;
}
static void move_object(StageObject *o, int x, int y) {
    int dx = x - o->x, dy = y - o->y;
    o->x = (short)x; o->y = (short)y;
    o->l = (short)(o->l + dx); o->r = (short)(o->r + dx);
    o->t = (short)(o->t + dy); o->b = (short)(o->b + dy);
}
static void add_object(const StageObject *o) {
    if (s_now->objectCount == STAGE_OBJECTS) { note("The stage is full"); return; }
    s_object = s_now->objectCount++;
    s_now->objects[s_object] = *o;
    s_now->from[s_object] = -1;
}
static void remove_object(int i) {
    int n = s_now->objectCount - i - 1;
    memmove(&s_now->objects[i], &s_now->objects[i + 1], (size_t)n * sizeof(StageObject));
    memmove(&s_now->from[i], &s_now->from[i + 1], (size_t)n * sizeof(short));
    s_now->objectCount--;
    s_object = -1;
}
/* A new one is like one that the stage has already: its group and channel mean
 * something there. */
static void place_new(const ObjectKind *k, int x, int y) {
    StageObject o;
    int i;
    memset(&o, 0, sizeof(o));
    for (i = 0; i < s_disc->objectCount; i++) if (object_kind(&s_disc->objects[i]) == k) break;
    if (i < s_disc->objectCount) {
        o = s_disc->objects[i];
    } else {
        o.type = k->type;
        o.layer = k->layer;
        o.channel = k->channel;
        o.group = k->group < 0 ? 0 : k->group;
        o.l = k->l; o.t = k->t; o.r = k->r; o.b = k->b;
    }
    move_object(&o, x, y);
    if (s_now->map.on && path_kind(&o) == PATH_FLIES) path_new(s_now, &o, NULL);
    else if (s_now->map.on && path_kind(&o)) o.group = 0;
    if (thing_wait(&o)) o.group = (x / 8) % thing_wait(&o);         /* not all at once */
    add_object(&o);
}
/* Only what a level of some disc has pictures for, or the stage uses, can be added. */
enum { BOSSES = 141 };                          /* the end of a level hangs on them */
static int object_offered(const ObjectKind *k) {
    int i;
    if (k->layer == 3 && k->type >= PLAY_THING) return play_kind_mine(s_now, k->layer, k->type);
    if (canal_map(s_now)) {
        StageObject o = { 0 };
        o.layer = k->layer;
        o.type = k->type;
        if (!canal_thing(&o)) return 0;
    }
    if (k->sprite && (k->type < BOSSES || stage_sprite(s_disc, k->sprite))) return picture(k->sprite)->w != 0;
    for (i = 0; i < s_disc->objectCount; i++) if (object_kind(&s_disc->objects[i]) == k) return 1;
    return 0;
}

/* ---- zones ---------------------------------------------------------------- */

/* From Player::CheckTiles and GameState::ZoneTint. */
static const char *zone_name(unsigned kind) {
    static char buf[32];
    switch (kind) {
    case 0: return "To another stage";
    case 0x2D: return "Out, or 3 Swirly Qs";
    case 42: return "Slide";
    case 61: return "Wind left";
    case 62: return "Wind right";
    case 63: return "Strong wind left";
    case 64: return "Strong wind right";
    case 65: return "Updraught";
    case 81: return "Camera across: 1";
    case 101: return "Camera across: 0";
    case 121: return "Camera across: 2";
    case 82: return "Camera up/down: 1";
    case 102: return "Camera up/down: 0";
    case 122: return "Camera up/down: 2";
    }
    if (kind >= 2 && kind <= 7) snprintf(buf, sizeof(buf), "Voices: mode %u", kind - 2);
    else if (kind >= 21 && kind <= 40) snprintf(buf, sizeof(buf), "Player's colour %u", kind - 21);
    else if (kind >= 50 && kind <= 59) snprintf(buf, sizeof(buf), "Secret %u", kind - 50);
    else snprintf(buf, sizeof(buf), "Zone %u", kind);
    return buf;
}
static void draw_zones(void) {
    int i;
    for (i = 0; i < s_now->zoneCount; i++) {
        const StageZone *z = &s_now->zones[i];
        double x = to_x(z->l), y = to_y(z->t), w = to_x(z->r) - x, h = to_y(z->b) - y;
        U32 c = z->kind == 0 || z->kind == 0x2D ? 0x50FF80FF : z->kind == 42 || (z->kind >= 61 && z->kind <= 65) ? 0x60C0FFFF : 0xFF9040FF;
        box(x, y, w, h, (c & 0xFFFFFF00) | (i == s_zone ? 0x50 : 0x22));
        frame(x, y, w, h, i == s_zone ? 2 : 1, i == s_zone ? YELLOW : c);
        if (w > 60 * U || i == s_zone) text((int)x + 3, (int)y + 3, WHITE, "%s", zone_name(z->kind));
        if (i == s_zone) box(x + w - 5 * U, y + h - 5 * U, 5 * U, 5 * U, YELLOW);
    }
}
static int zone_at(double x, double y) {
    int i, best = -1, size = 0;                 /* the smallest one */
    for (i = 0; i < s_now->zoneCount; i++) {
        const StageZone *z = &s_now->zones[i];
        int area = (z->r - z->l) * (z->b - z->t);
        if (x < z->l || y < z->t || x >= z->r || y >= z->b || (best >= 0 && area > size)) continue;
        best = i;
        size = area;
    }
    return best;
}
static void remove_zone(int i) {
    int n = s_now->zoneCount - i - 1;
    memmove(&s_now->zones[i], &s_now->zones[i + 1], (size_t)n * sizeof(StageZone));
    memmove(&s_now->zoneFrom[i], &s_now->zoneFrom[i + 1], (size_t)n * sizeof(short));
    s_now->zoneCount--;
    s_zone = -1;
}

/* ---- opening and saving --------------------------------------------------- */

int dirty(void) { return s_now && s_rev != s_saved; }

static void look_at(double x, double y) {
    s_x = x - s_map_w / s_zoom / 2;
    s_y = y - (s_map_b - s_map_t) / s_zoom / 2;
}

/* The tilesets that this map has had since it was opened: what it was like then, and the file with the tiles,
 * which steps to undo go on using. */
typedef struct Look { char id[5]; int part; Stage *first, *last; unsigned char *tiles; } Look;
enum { LOOKS = 160 };
static Look s_looks[LOOKS];
static int s_look_count;

/* Other tiles, other layers: nothing in hand fits any more. */
static void tiles_changed(void) {
    int i, most = -1;
    s_hidden = s_tile_scroll = 0;
    memset(&s_stamp, 0, sizeof(s_stamp));
    s_stamp.w = s_stamp.h = 1;
    s_piece = -1;
    s_piece_scroll = 0;
    s_layer = 0;
    for (i = 0; i < s_now->layerCount; i++) {   /* the busiest that moves with the map */
        int n = moves_with_map(i) && layer_shown(i) ? s_now->layers[i].tiles : 0;
        if (n > most) { most = n; s_layer = i; }
    }
    make_tiles();
}
static Look *look_of(const char *id, int part) {
    int i;
    for (i = 0; i < s_look_count; i++) if (!strcmp(s_looks[i].id, id) && s_looks[i].part == part) return &s_looks[i];
    if (s_look_count == LOOKS) return NULL;
    memset(&s_looks[s_look_count], 0, sizeof(s_looks[0]));
    snprintf(s_looks[s_look_count].id, sizeof(s_looks[0].id), "%s", id);
    s_looks[s_look_count].part = part;
    return &s_looks[s_look_count++];
}

static void open_as(Stage *disc, Stage *now) {
    int i;
    if (s_now) stage_set_live(NULL, -1, 0);
    while (s_look_count) {
        stage_free_copy(s_looks[--s_look_count].last);
        stage_close(s_looks[s_look_count].first);
    }
    drop(s_undo, &s_undos);
    drop(s_redo, &s_redos);
    stage_free_copy(s_now);
    stage_close(s_disc);
    for (i = 0; i < s_picture_count; i++) {
        if (s_pictures[i].tex) glDeleteTextures(1, &s_pictures[i].tex);
        free(s_pictures[i].px);
    }
    s_picture_count = 0;
    s_disc = disc;
    s_now = now;
    s_rev = s_saved = s_next_rev++;
    s_played = 0;                               /* the game may be somewhere else */
    s_object = s_zone = s_add = -1;
    platform_drop();
    s_list_scroll = 0;
    tiles_changed();
    look_at(s_now->header.startX * TILE + 8, s_now->header.startY * TILE - 40);
}
static int open_stage(int level, int stage) {
    Stage *disc = stage_open(level, stage), *now;
    int bad = 0;
    if (!disc) { note("This stage cannot be read"); return 0; }
    now = stage_copy(disc);
    if (!disc->map.on) bad = stage_load(now, stage_file(disc->id, stage));
    open_as(disc, now);
    s_path[0] = 0;
    if (disc->map.on) snprintf(s_path, sizeof(s_path), "%s", map_used_path());
    if (!disc->map.on && stage_newer(stage_file(disc->id, stage))) note("The stage file is from a newer version of this program");
    if (bad > 0) note("%d lines of the stage file were not understood", bad);
    if (!disc->map.on && s_tool >= TOOL_MAP) s_tool = TOOL_TILES;
    return 1;
}
static void open_map(Stage *map, const char *path) {
    open_as(map, stage_copy(map));
    snprintf(s_path, sizeof(s_path), "%s", path);
    s_tool = TOOL_PLATFORMS;
}
void editor_open_map(Stage *map, const char *path) {
    if (dirty()) {
        stage_close(s_ask_map);
        s_ask_map = map;
        snprintf(s_ask_path, sizeof(s_ask_path), "%s", path);
        s_ask = 3;
    } else {
        open_map(map, path);
        editor_maps = 0;
    }
}
void editor_put(Stage *made) {
    Stage *n = stage_copy(made);
    change();
    n->tileFile = s_now->tileFile;
    n->mapFile = s_disc->mapFile;
    n->levelFile = s_disc->levelFile;
    n->map = made->map;
    strcpy(n->map.title, s_now->map.title);
    strcpy(n->map.author, s_now->map.author);
    strcpy(n->map.key, s_now->map.key);
    n->map.air = s_now->map.air;
    stage_free_copy(s_now);
    s_now = n;
    s_object = s_zone = -1;
    platform_drop();
    stage_close(made);
}
int editor_look_of(char *id, size_t size) {
    const char *base = s_now->map.on ? s_now->map.look[0] ? s_now->map.look : s_now->map.base : s_now->id;
    snprintf(id, size, "%s", base);
    return s_now->map.on ? s_now->map.look[0] ? s_now->map.lookPart : s_now->map.part : s_now->stage;
}
void editor_tileset(const char *id, int part) {
    char now[8];
    int nowPart = editor_look_of(now, sizeof(now));
    Look *was, *to;
    Stage *made;
    double x, y, zoom;
    if (!strcmp(now, id) && nowPart == part) return;
    if (!s_now->map.on) {
        made = map_switched(s_now, id, part, NULL);
        if (!made) { note("This stage cannot have another tileset"); return; }
        x = s_x; y = s_y; zoom = s_zoom;
        editor_open_map(made, "");
        if (s_now->map.on) { s_tool = TOOL_TILES; s_x = x; s_y = y; s_zoom = zoom; note("This is a map of your own now. The stage stays as it is"); }
        return;
    }
    was = look_of(now, nowPart);
    to = look_of(id, part);
    if (!was || !to) { note("Save the map and open it again first"); return; }
    if (!was->tiles) was->tiles = s_now->tileFile;
    stage_free_copy(was->last);
    was->last = stage_copy(s_now);
    made = map_switched(s_now, id, part, to->last);
    if (!made) { note("This tileset cannot be used"); return; }
    if (to->tiles) {
        Stage *n = stage_copy(made);
        stage_close(made);
        made = n;
    } else {
        to->first = made;
        to->tiles = made->tileFile;
        made = stage_copy(made);
    }
    made->tileFile = to->tiles;
    made->mapFile = s_now->mapFile;
    made->levelFile = s_now->levelFile;
    change();
    stage_free_copy(s_now);
    s_now = made;
    platform_drop();
    tiles_changed();
}
unsigned editor_rev(void) { return s_rev; }
int editor_calm(void) {
    static unsigned of, since;
    if (of != s_rev) { of = s_rev; since = SDL_GetTicks(); }
    return !in.left && !in.right && (s_rev < 2 || SDL_GetTicks() - since > 250);
}
void editor_tool(int tool) { s_tool = tool; s_add = -1; }
void editor_play(void) { s_leave = 3; }
void editor_look(int tx, int ty) { look_at(tx * TILE, ty * TILE); }
void editor_whole(void) {
    double w = s_map_w / (s_now->header.width * 16.0 + 32), h = (s_map_b - s_map_t) / (s_now->header.height * 16.0 + 32);
    s_zoom = limit(w < h ? w : h, 0.125, 3);
    look_at(s_now->header.width * TILE / 2, s_now->header.height * TILE / 2);
}


void save(void) {
    const char *path;
    if (s_now->map.on) {
        if (!map_save_own(s_now, s_path, sizeof(s_path))) { note("The map could not be written"); return; }
        s_saved = s_rev;
        note("Saved %s", s_path);
        return;
    }
    path = stage_path(s_now->id, s_now->stage);
    if (!path) { note("There is nowhere to save (set PORT_STAGES)"); return; }
    if (stage_newer(path)) { note("Not saved: the file there is from a newer version of this program"); return; }
    if (!stage_save(s_now, s_disc, path)) { note("Could not write %s", path); return; }
    s_saved = s_rev;
    note("Saved %s", path);
}
void port_editor_rescue(void) {
    char path[1300];
    const char *p = s_now && !s_now->map.on ? stage_path(s_now->id, s_now->stage) : NULL;
    if (dirty() && s_now->map.on && map_folder()) {
        path[0] = 0;
        if (strlen(s_now->map.title) < 32) strcat(s_now->map.title, " UNSAVED");
        if (map_save_own(s_now, path, sizeof(path))) port_log("editor: changes that were not saved are in %s", path);
        return;
    }
    if (!p || !dirty()) return;
    snprintf(path, sizeof(path), "%.*s.unsaved.txt", (int)strlen(p) - 4, p);
    if (stage_save(s_now, s_disc, path)) port_log("editor: changes that were not saved are in %s", path);
}

static void go_to(int level, int stage) {
    if (dirty()) {
        s_ask = 1;
        s_ask_level = level;
        s_ask_stage = stage;
    } else {
        open_stage(level, stage);
    }
}

/* ---- the panels ----------------------------------------------------------- */

static StageLevel s_levels[32];
static int s_level_count;

static void draw_bar(void) {
    static const char *const names[TOOLS] = { "1 Tiles", "2 Ground", "3 Things", "4 Zones", "5 Start", "6 Platforms", "7 Map", "8 Air", "9 Make" };
    int x = 2 * U, y = 2 * U, i, level = s_now->level, stages = s_levels[level].stages;
    char buf[64];
    box(0, 0, s_w, s_map_t, DARK);
    if (s_now->map.on) {
        MapLoad load;
        snprintf(buf, sizeof(buf), "%s%s", s_now->map.title, dirty() ? " *" : "");
        text_part(x + 2 * U, y + 2 * U, YELLOW, buf, 42);
        map_load_of(s_now, &load);
        if (load.things > load.thingsMost || load.near > load.nearMost || load.tiles > load.tilesMost || load.area > load.areaMost) {
            if (button(x + 262 * U, y, 47 * U, 0, "PC only")) editor_tool(TOOL_MAP);
        }
    } else {
        if (button(x, y, 10 * U, 0, "<")) go_to((level + s_level_count - 1) % s_level_count, 1);
        x += 11 * U;
        snprintf(buf, sizeof(buf), "%s %s%s", s_now->id, s_now->name, dirty() ? " *" : "");
        text_part(x + 2 * U, y + 2 * U, YELLOW, buf, 18);
        x += 112 * U;
        if (button(x, y, 10 * U, 0, ">")) go_to((level + 1) % s_level_count, 1);
        x += 13 * U;
        for (i = 1; i <= stages; i++, x += 11 * U) {
            snprintf(buf, sizeof(buf), "%d", i);
            if (button(x, y, 10 * U, i == s_now->stage, buf) && i != s_now->stage) go_to(level, i);
        }
    }
    y += 13 * U;
    x = 2 * U;
    for (i = 0; i < TOOLS; i++) {
        const char *name = i == TOOL_PLATFORMS && canal_map(s_now) ? "6 Canals" : names[i];
        int w = pen_width(name) * U / 2 + 6 * U;
        if (i >= TOOL_MAP && !s_now->map.on) break;
        if (button(x, y, w, s_tool == i, name)) { s_tool = i; s_add = -1; }
        x += w + U;
    }
    x += 4 * U;
    if (button(x, y, 29 * U, 0, "Undo")) step_back(0);
    x += 30 * U;
    if (button(x, y, 29 * U, 0, "Redo")) step_back(1);
    x += 30 * U;
    if (button(x, y, 29 * U, dirty(), "Save")) save();
    if (button(x + 34 * U, y, 29 * U, 0, "Maps")) maps_show(s_path[0] ? s_path : NULL);
    x = s_w - 2 * U;
    if (button(x -= 53 * U, 2 * U, 52 * U, 0, "F5 Here")) s_leave = 2;
    if (button(x -= 59 * U, 2 * U, 58 * U, 0, "F6 Start")) s_leave = 3;
}

/* Shows a list; draws a row through `row`, which returns 1 if it was chosen. */
static void list(int x, int y, int w, int h, int count, int height, int (*row)(int i, int x, int y, int w)) {
    int shown = h / height, i;
    if (over(x, y, w, h) && in.wheel) { s_list_scroll -= in.wheel * 3; in.wheel = 0; }
    s_list_scroll = (int)limit(s_list_scroll, 0, count - shown);
    for (i = 0; i < shown && i + s_list_scroll < count; i++) row(i + s_list_scroll, x, y + i * height, w - 3 * U);
    if (count > shown) {
        box(x + w - 2 * U, y, 2 * U, h, 0x262634FF);
        box(x + w - 2 * U, y + h * s_list_scroll / count, 2 * U, h * shown / count, GREY);
    }
}

static void draw_piece(const Piece *p, double x, double y, double size) {
    int done, i, cx, cy, best;
    /* The one that is farthest away first. */
    for (done = 0; done < p->layers; done++) {
        for (best = -1, i = 0; i < s_now->layerCount; i++) {
            int rank = 0, k, m, at = -1;
            for (k = 0; k < p->layers; k++) if (piece_layer(s_now, p->layer[k]) == i) at = k;
            if (at < 0) continue;
            for (k = 0; k < p->layers; k++) {
                m = piece_layer(s_now, p->layer[k]);
                rank += m >= 0 && m != i && (s_now->layers[m].z < s_now->layers[i].z || (s_now->layers[m].z == s_now->layers[i].z && m < i));
            }
            if (rank == done) best = at;
        }
        if (best < 0) continue;
        i = piece_layer(s_now, p->layer[best]);
        tiles_on(s_now->layers[i].kind == 1);
        glBegin(GL_QUADS);
        for (cy = 0; cy < p->h; cy++) for (cx = 0; cx < p->w; cx++) {
            int cell = p->cells[best][cy * p->w + cx];
            const U8 *t = s_now->layers[i].colours[cell >> 12];
            if (!(cell & TILE_BITS)) continue;
            glColor3ub(t[0], t[1], t[2]);
            tile_quad(cell, x + cx * size, y + cy * size, size);
        }
        glEnd();
        tiles_off();
    }
}
/* Two beside each other; behind them a grey, as many are black. */
static void pieces_panel(int x, int y, int w) {
    int count, i, half = w / 2 - U, high = 34 * U, rows, h;
    const Piece *all = pieces_of(s_now, &count);
    if (!count) { lines(x, y, w, GREY, "This part has none that stand alone."); return; }
    y = lines(x, y, w, GREY, "Click one, then the map. The right button puts it back.") + 2 * U;
    h = s_map_b - y - 2 * U;
    rows = h / high;
    if (over(x, y, w, h) && in.wheel) { s_piece_scroll -= in.wheel; in.wheel = 0; }
    s_piece_scroll = (int)limit(s_piece_scroll, 0, (count + 1) / 2 - rows);
    for (i = s_piece_scroll * 2; i < count && i < (s_piece_scroll + rows) * 2; i++) {
        const Piece *p = &all[i];
        int px = x + (i & 1) * (half + 2 * U), py = y + (i / 2 - s_piece_scroll) * high;
        double size = (half - 4.0 * U) / p->w, other = (high - 6.0 * U) / p->h;
        if (other < size) size = other;
        if (size > TILE * U / 2.0) size = TILE * U / 2.0;
        box(px, py, half, high - 2 * U, 0x68707CFF);
        draw_piece(p, px + (half - p->w * size) / 2, py + (high - 2 * U - p->h * size) / 2, size);
        if (i == s_piece || over(px, py, half, high - 2 * U)) frame(px, py, half, high - 2 * U, U, i == s_piece ? YELLOW : WHITE);
        if (over(px, py, half, high - 2 * U) && in.click) { s_piece = i == s_piece ? -1 : i; s_used = 1; }
    }
}
static void tiles_panel(int x, int y, int w) {
    StageLayer *l;
    int i, each = 16 * U / 2 + U / 2, across, rows, total, r, c, h, n;
    static int from = -1;
    char buf[64];
    double scale;
    y = tileset_rows(x, y, w);
    text(x, y, GREY, "Front layer first");
    y += 10 * U;
    for (n = 0; n < s_now->layerCount; n++) {   /* the frontmost first */
        int rank;
        for (i = 0; i < s_now->layerCount; i++) {
            const StageLayer *a = &s_now->layers[i];
            for (rank = r = 0; r < s_now->layerCount; r++) {
                const StageLayer *b = &s_now->layers[r];
                if (r != i && (b->z > a->z || (b->z == a->z && r > i))) rank++;
            }
            if (rank == n) break;
        }
        l = &s_now->layers[i];
        if (y > s_map_b - 150 * U) break;
        if (button(x, y, 10 * U, 0, l->kind == 3 || l->skip ? "-" : s_hidden >> i & 1 ? " " : "o")) s_hidden ^= 1 << i;
        snprintf(buf, sizeof(buf), "%d: %dx%d%s", i, l->r, l->b, moves_with_map(i) ? " map" : "");
        if (button(x + 11 * U, y, w - 11 * U, i == s_layer, buf)) { s_layer = i; s_hidden &= ~(1 << i); }
        y += 12 * U;
    }
    l = &s_now->layers[s_layer];
    if (s_now->map.on && !canal_map(s_now)) {
        if (button(x, y, 45 * U, !s_show_pieces, "Tiles")) { s_show_pieces = 0; s_piece = -1; }
        if (button(x + 47 * U, y, 51 * U, s_show_pieces, "Set pieces")) s_show_pieces = 1;
        y += 13 * U;
    } else { s_show_pieces = 0; s_piece = -1; }
    if (button(x, y, 54 * U, s_with_ground, "With ground")) s_with_ground = !s_with_ground;
    if (s_show_pieces) { pieces_panel(x, y + 13 * U, w); return; }
    if (button(x + 56 * U, y, 42 * U, s_stamp.w == 1 && s_stamp.h == 1 && !s_stamp.cell[0], "Erase")) {
        s_stamp.w = s_stamp.h = 1;
        s_stamp.cell[0] = 0;
        s_stamp.kinds = 0;
    }
    y += 13 * U;
    snprintf(buf, sizeof(buf), "%d", s_tint);
    n = number_row(x, y, w, "Colour", buf);
    box(x + 74 * U, y + U, 9 * U, 9 * U, (U32)(l->colours[s_tint][0] * 255 / 255) << 24 | (U32)l->colours[s_tint][1] << 16 | (U32)l->colours[s_tint][2] << 8 | 255);
    if (n) {
        s_tint = (s_tint + (n > 0 ? 1 : 15)) & 15;
        for (i = 0; i < s_stamp.w * s_stamp.h; i++) {
            if (s_stamp.cell[i]) s_stamp.cell[i] = (U16)((s_stamp.cell[i] & TILE_BITS) | s_tint << 12);
        }
    }
    y += 13 * U;
    /* All the tiles of the stage. */
    h = s_map_b - y - 2 * U;
    across = (w - 3 * U) / each;
    total = s_now->header.bigTiles + s_now->header.smallTiles + s_now->header.movingTiles;
    rows = h / each;
    if (over(x, y, w, h) && in.wheel) { s_tile_scroll -= in.wheel * 2; in.wheel = 0; }
    s_tile_scroll = (int)limit(s_tile_scroll, 0, total / across + 1 - rows);
    scale = each - 1;
    tiles_on(0);
    glColor3ub(l->colours[s_tint][0], l->colours[s_tint][1], l->colours[s_tint][2]);
    glBegin(GL_QUADS);
    for (r = 0; r < rows; r++) for (c = 0; c < across; c++) {
        n = (r + s_tile_scroll) * across + c;
        if (n > 0 && n <= total) tile_quad(n, x + c * each, y + r * each, scale);
    }
    glEnd();
    tiles_off();
    if (over(x, y, across * each, rows * each)) {
        c = (in.x - x) / each;
        r = (in.y - y) / each + s_tile_scroll;
        n = r * across + c;
        frame(x + c * each - 1, y + (r - s_tile_scroll) * each - 1, each + 1, each + 1, 1, WHITE);
        if (in.click) { from = n; s_used = 1; }
        if (from >= 0 && in.left) {             /* drag for a block of them */
            int c0 = from % across < c ? from % across : c, c1 = from % across > c ? from % across : c;
            int r0 = from / across < r ? from / across : r, r1 = from / across > r ? from / across : r;
            s_stamp.w = c1 - c0 + 1;
            s_stamp.h = r1 - r0 + 1 < STAMP ? r1 - r0 + 1 : STAMP;
            s_stamp.kinds = 0;
            for (r = 0; r < s_stamp.h; r++) for (c = 0; c < s_stamp.w; c++) {
                n = (r0 + r) * across + c0 + c;
                s_stamp.cell[r * s_stamp.w + c] = (U16)(n > 0 && n <= total ? n | s_tint << 12 : 0);
            }
        }
    }
    if (!in.left) from = -1;
    if (s_stamp.w * s_stamp.h == 1 && s_stamp.cell[0]) {
        n = s_stamp.cell[0] & TILE_BITS;
        r = n / across - s_tile_scroll;
        if (r >= 0 && r < rows) frame(x + n % across * each - 1, y + r * each - 1, each + 1, each + 1, U, YELLOW);
    }
}

static int kind_row(int i, int x, int y, int w) {
    static int order[256], count;
    int k;
    char buf[48];
    if (!count) {
        for (k = 0; k < KINDS; k++) order[count++] = k_kinds[k].kind;
        for (k = 2; k < 0x3C; k++) {
            int c, any = 0;
            for (c = 0; c < 16; c++) any |= port_editor_slope(k, c);
            if (any) order[count++] = k;
        }
    }
    if (i < 0) return count;
    k = order[i];
    snprintf(buf, sizeof(buf), "  %s", kind_name(k));
    if (button(x, y, w, s_kind == k, buf)) s_kind = k;
    draw_kind(k, x + U, y + U, 9 * U, 255);
    return 0;
}

static int s_offered[400], s_offered_count;
static int s_page;
/* In the order of k_called; first who lives in the base's level, then all others. */
static int offer_place(const ObjectKind *k) {
    int i = called(k);
    if (!s_now->map.on || (k->layer == 3 && k->type >= PLAY_THING)) return 0;
    if (s_page == PAGE_TREATS && i >= 0) return i;
    return (i < 0 ? CALLED : i) + (k->sprite && stage_sprite(s_disc, k->sprite) ? 0 : 200);
}
static int on_page(const ObjectKind *k) {
    int i = called(k);
    if (!s_now->map.on || s_page == PAGE_ALL) return 1;
    if (k->layer == 3 && k->type >= PLAY_THING) return s_page == (k->type >= PLAY_TREAT ? PAGE_TREATS : PAGE_ENEMIES);
    if (s_page == PAGE_MOVING) return k->layer == 3 && i < 0;
    return i >= 0 && k_called[i].page == s_page;
}
/* Over the nearest floor below, as high as the original has it; for a map only. */
static int stand_above(const ObjectKind *k) {
    StageObject o = { 0 };
    o.layer = k->layer;
    o.type = k->type;
    if (path_kind(&o) == PATH_FLIES || (k->layer == 1 && k->type == 109)) return -1;
    if (k->layer == 1) return 0;
    if (k->layer != 2) return -1;
    switch (k->type) {
    case 42: case 43: case 44: return 96;
    case 10: return 16;
    case 45: return 48;
    case 3: case 9: case 8: case 24: case 23: case 12: case 13: case 14: case 16: case 26: return 40;
    }
    return -1;
}
static int on_floor(const ObjectKind *k, int x, int y) {
    int above = stand_above(k), t;
    if (!s_now->map.on || above < 0) return y;
    for (t = y / TILE; t < y / TILE + 12 && t < s_now->header.height; t++) {
        int kind = t >= 0 ? stage_kind_at(s_now, x / TILE, t) : 0;
        if (kind == 0x65 || (kind && kind < 0x3C)) return t * TILE - above;
    }
    return y;
}
static int object_row(int i, int x, int y, int w) {
    const ObjectKind *k = kind_at(s_offered[i]);
    const Picture *p = picture(k->sprite);
    int h = 20 * U;
    if (button_raw(x, y, w, h - U, s_add == s_offered[i], over(x, y, w, h - U), "")) s_add = s_add == s_offered[i] ? -1 : s_offered[i];
    if (p->w) {
        double size = 18.0 * U / (p->w > p->h ? p->w : p->h);
        if (size > U) size = U;
        draw_picture(p, x + 10 * U - p->w * size / 2, y + 9.5 * U - p->h * size / 2, p->w * size, p->h * size, WHITE);
    }
    {
        const char *name = kind_called(k);
        int most = (w - 22 * U) / (6 * U);
        int cut = (int)strlen(name) > most ? most : (int)strlen(name);
        while (name[cut] && cut > 1 && name[cut] != ' ') cut--;         /* between two words */
        text_part(x + 22 * U, y + 2 * U, WHITE, name, cut);
        if (name[cut]) text_part(x + 22 * U, y + 11 * U, WHITE, name + cut + 1, most);
    }
    return 0;
}

static void value_row(int x, int *y, int w, const char *label, void *field, int bytes) {
    int v = bytes == 1 ? *(U8 *)field : bytes == 2 ? *(short *)field : *(int *)field, d;
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", v);
    d = number_row(x, *y, w, label, buf);
    *y += 12 * U;
    if (!d) return;
    /* `field` is in s_now, and change() copies away from it. */
    change();
    v += d;
    if (bytes == 1) *(U8 *)field = (U8)limit(v, 0, 255);
    else if (bytes == 2) *(short *)field = (short)limit(v, -32768, 32767);
    else *(int *)field = v;
}

/* ---- the way of what flies ---- */
static int s_drawing;                       /* 1 = the next line drawn on the map is its way */
static short s_line[2000][2];
static int s_lineCount;
static const char *const k_shapes[PATH_SHAPES] = { "Side to side", "Up and down", "Circle", "Eight", "Swoop", "Drawn", "Drawn, round" };
static void thing_panel(StageObject *o, int x, int *y, int w) {
    int d, wait = thing_wait(o), step;
    MapPath *way = path_of(s_now, o);
    char buf[24];
    if (wait) {                             /* 50 steps are a second */
        snprintf(buf, sizeof(buf), "%.1f", o->group / 50.0);
        d = number_row(x, *y, w, "Waits s", buf);
        *y += 12 * U;
        if (d) { change(); o->group = (int)limit(o->group + d * 5, 0, wait - 1); }
    }
    if (!path_kind(o)) {
        if ((o->layer & 15) == 2 && (o->type == 41 || o->type == 45)) value_row(x, y, w, "Which", &o->group, 4);
        *y += 2 * U;
        return;
    }
    text(x, *y, GREY, "Its way:"); *y += 9 * U;
    step = button(x + w - 10 * U, *y, 10 * U, 0, ">") - button(x, *y, 10 * U, 0, "<");
    snprintf(buf, sizeof(buf), "The level's %d", o->group);
    text_part(x + 13 * U, *y + 2 * U, WHITE, way ? k_shapes[way->shape] : o->group ? buf : "Stays there", (w - 26 * U) / (6 * U));
    *y += 14 * U;
    if (step) {                             /* none, the five shapes, and what was drawn if there is something */
        int at = way ? way->shape : -1, last = way && way->nodes > 1 ? PATH_SHAPES : PATH_LINE;
        change();
        at += step;
        if (at < -1) at = last - 1;
        if (at >= last) at = -1;
        if (at < 0) { if (way && way->nodes > 1) { way->shape = PATH_ACROSS; } else o->group = 0; }
        else if (way || (way = path_new(s_now, o, NULL))) way->shape = (short)at;
        return;
    }
    if (way) {
        if (way->shape < PATH_LINE) {
            if (way->shape != PATH_DOWN) value_row(x, y, w, "Wide", &way->w, 2);
            if (way->shape != PATH_ACROSS) value_row(x, y, w, "High", &way->h, 2);
        }
        value_row(x, y, w, "Fast", &way->speed, 2);
        path_limit(way);
    }
    if (button(x, *y, w, s_drawing, s_drawing ? "Draw it on the map" : "Draw its way")) s_drawing = !s_drawing;
    *y += 15 * U;
}
/* All ways, the chosen one bright; what flies goes along. */
static void draw_ways(void) {
    static short p[300][2];
    int i, k, n;
    if (!s_now->map.on) return;
    for (i = 0; i < s_now->objectCount; i++) {
        const StageObject *o = &s_now->objects[i];
        double t, x, y;
        int on = i == s_object, leg;
        U32 c = on ? YELLOW : 0xFFD04070;
        if (!path_kind(o) || !o->group || !(n = path_seen(s_now, o, p, 300))) continue;
        glDisable(GL_TEXTURE_2D);
        colour(c);
        glBegin(GL_LINE_LOOP);
        for (k = 0; k < n; k++) glVertex2d(to_x(o->x + p[k][0]), to_y(o->y + p[k][1]));
        glEnd();
        for (k = 0; on && k < n; k++) box(to_x(o->x + p[k][0]) - U / 2, to_y(o->y + p[k][1]) - U / 2, U, U, c);     /* the closer, the slower */
        t = SDL_GetTicks() / 1000.0 * 50 / 8;
        leg = (int)t % n;
        t -= floor(t);
        x = p[leg][0] + (p[(leg + 1) % n][0] - p[leg][0]) * t;
        y = p[leg][1] + (p[(leg + 1) % n][1] - p[leg][1]) * t;
        box(to_x(o->x + x) - 2 * U, to_y(o->y + y) - 2 * U, 4 * U, 4 * U, c);
        if (on) {
            const MapPath *way = path_of(s_now, o);
            for (k = 0; way && way->shape >= PATH_LINE && k < way->nodes; k++) box(to_x(o->x + way->node[k][0]) - 3 * U / 2, to_y(o->y + way->node[k][1]) - 3 * U / 2, 3 * U, 3 * U, WHITE);
        }
    }
    if (s_lineCount > 1) {
        colour(WHITE);
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_LINE_STRIP);
        for (k = 0; k < s_lineCount; k++) glVertex2d(to_x(s_line[k][0]), to_y(s_line[k][1]));
        glEnd();
    }
}
/* What was drawn becomes its way: a ring if it ends near where it began, else there and back. */
static void drawn(void) {
    StageObject *o = &s_now->objects[s_object];
    MapPath way = { PATH_LINE, 96, 48, 4, 0, { { 0 } } }, *had = path_of(s_now, o);
    double all = 0, gone = 0, ex, ey;
    int i, n, k = 0;
    for (i = 1; i < s_lineCount; i++) all += hypot(s_line[i][0] - s_line[i - 1][0], s_line[i][1] - s_line[i - 1][1]);
    if (all < 24) { s_lineCount = 0; note("Draw a longer line"); return; }
    ex = s_line[s_lineCount - 1][0] - s_line[0][0];
    ey = s_line[s_lineCount - 1][1] - s_line[0][1];
    if (hypot(ex, ey) < 24 + all / 10 && all > 80) way.shape = PATH_RING;
    n = (int)limit(all / 32 + 2, 3, PATH_NODES);
    if (had) { way.w = had->w; way.h = had->h; way.speed = had->speed; }
    for (i = 0; i < s_lineCount && k < n; i++) {
        double want = all * k / (way.shape == PATH_RING ? n : n - 1);
        if (i) gone += hypot(s_line[i][0] - s_line[i - 1][0], s_line[i][1] - s_line[i - 1][1]);
        if (gone + 0.01 < want) continue;
        way.node[k][0] = (short)(s_line[i][0] - o->x);
        way.node[k++][1] = (short)(s_line[i][1] - o->y);
    }
    way.nodes = (short)k;
    s_lineCount = 0;
    change();
    o = &s_now->objects[s_object];
    had = path_of(s_now, o);
    path_limit(&way);
    if (had) *had = way;
    else if (!path_new(s_now, o, &way)) note("There are too many ways");
}

static void objects_panel(int x, int y, int w) {
    int i;
    if (s_object >= 0) {
        StageObject *o = &s_now->objects[s_object];
        int ox = o->x, oy = o->y, half = w / 2 - U;
        text(x, y, YELLOW, "%s", object_name(o));
        y += 10 * U;
        if (!s_now->map.on) text(x, y, GREY, "layer %d type %d", o->layer, o->type);
        y += 10 * U;
        if (s_now->map.on) y -= 10 * U;
        value_row(x, &y, w, "X", &o->x, 2);
        value_row(x, &y, w, "Y", &o->y, 2);
        if (o->x != ox || o->y != oy) {         /* where it is made goes along */
            int nx = o->x, ny = o->y;
            o->x = (short)ox; o->y = (short)oy;
            move_object(o, nx, ny);
        }
        if (s_now->map.on) thing_panel(o, x, &y, w);
        else {
            value_row(x, &y, w, "Group", &o->group, 4);
            value_row(x, &y, w, "Channel", &o->channel, 1);
            text(x, y + U, GREY, "Made when seen:");
            y += 10 * U;
            value_row(x, &y, w, "Left", &o->l, 2);
            value_row(x, &y, w, "Top", &o->t, 2);
            value_row(x, &y, w, "Right", &o->r, 2);
            value_row(x, &y, w, "Bottom", &o->b, 2);
        }
        o = &s_now->objects[s_object];
        if (button(x, y, half, 0, "Copy")) {
            StageObject n = *o;
            MapPath *way = path_of(s_now, o), was;
            if (way) was = *way;
            change();
            move_object(&n, n.x + 16, n.y);
            if (way) path_new(s_now, &n, &was);
            add_object(&n);
        }
        if (button(x + w / 2, y, half, 0, "Delete")) { change(); remove_object(s_object); }
        y += 15 * U;
    }
    text(x, y, GREY, "Add (%d in stage)", s_now->objectCount);
    y += 10 * U;
    if (s_now->map.on) {
        static const char *const pages[PAGES] = { "Foes", "Treats", "Moving", "All" };
        for (i = 0; i < PAGES; i++) if (button(x + w * i / 4, y, w / 4 - U, s_page == i, pages[i])) { s_page = i; s_list_scroll = 0; s_add = -1; }
        y += 14 * U;
    }
    for (i = s_offered_count = 0; i < kind_count() && s_offered_count < 400; i++) {
        if (on_page(kind_at(i)) && object_offered(kind_at(i))) s_offered[s_offered_count++] = i;
    }
    for (i = 1; i < s_offered_count; i++) {
        int k, one = s_offered[i], place = offer_place(kind_at(one));
        for (k = i; k > 0 && offer_place(kind_at(s_offered[k - 1])) > place; k--) s_offered[k] = s_offered[k - 1];
        s_offered[k] = one;
    }
    list(x, y, w, s_map_b - y - 2 * U, s_offered_count, 20 * U, object_row);
}

static void zones_panel(int x, int y, int w) {
    if (button(x, y, w, 0, "New zone")) {
        StageZone z = { 0, 0, 0, 0, 102, 0 };
        z.l = (short)(((int)(s_x + s_map_w / s_zoom / 2) & ~15) - 32);
        z.t = (short)(((int)(s_y + (s_map_b - s_map_t) / s_zoom / 2) & ~15) - 32);
        z.r = (short)(z.l + 64);
        z.b = (short)(z.t + 64);
        if (s_now->zoneCount < STAGE_ZONES) {
            change();
            s_zone = s_now->zoneCount++;
            s_now->zones[s_zone] = z;
            s_now->zoneFrom[s_zone] = -1;
        }
    }
    y += 15 * U;
    if (s_zone >= 0) {
        StageZone *z = &s_now->zones[s_zone];
        text(x, y, YELLOW, "%s", zone_name(z->kind));
        y += 10 * U;
        value_row(x, &y, w, "Kind", &z->kind, 4);
        value_row(x, &y, w, z->kind == 0 ? "Stage" : "Value", &z->arg, 4);
        value_row(x, &y, w, "Left", &z->l, 2);
        value_row(x, &y, w, "Top", &z->t, 2);
        value_row(x, &y, w, "Right", &z->r, 2);
        value_row(x, &y, w, "Bottom", &z->b, 2);
        if (button(x, y, w / 2, 0, "Delete")) { change(); remove_zone(s_zone); }
        y += 15 * U;
    }
    text(x, y, GREY, "%d zones.", s_now->zoneCount);
    text(x, y + 10 * U, GREY, "The first one in");
    text(x, y + 19 * U, GREY, "the list counts.");
}

static void draw_panel(void) {
    int x = s_map_w + 3 * U, w = s_w - x - 2 * U, y = s_map_t + 3 * U;
    box(s_map_w, s_map_t, s_w - s_map_w, s_h - s_map_t, DARK);
    box(s_map_w, s_map_t, 1, s_h - s_map_t, LINE);
    switch (s_tool) {
    case TOOL_TILES: tiles_panel(x, y, w); break;
    case TOOL_GROUND: list(x, y, w, s_map_b - y - 2 * U, kind_row(-1, 0, 0, 0), 12 * U, kind_row); break;
    case TOOL_OBJECTS: objects_panel(x, y, w); break;
    case TOOL_ZONES: zones_panel(x, y, w); break;
    case TOOL_PLATFORMS: if (canal_map(s_now)) canal_panel(x, y, w); else platform_panel(x, y, w); break;
    case TOOL_MAP: map_panel(x, y, w); break;
    case TOOL_AIR: air_panel(x, y, w); break;
    case TOOL_MAKE: make_panel(x, y, w); break;
    case TOOL_START:
        text(x, y, WHITE, "Click where the");
        text(x, y + 9 * U, WHITE, "stage starts.");
        text(x, y + 22 * U, GREY, "Now %d, %d", s_now->header.startX, s_now->header.startY);
        break;
    }
}

static void draw_ask(void) {
    int w = 220 * U, h = 50 * U, x = (s_w - w) / 2, y = (s_h - h) / 2, i;
    static const char *const names[3] = { "Save", "Don't save", "Cancel" };
    box(0, 0, s_w, s_h, 0x00000090);
    box(x, y, w, h, 0x202030FF);
    frame(x, y, w, h, U, LINE);
    ui_picture(SPR_OPTION_MONKEY_IDLE, x + w - 32 * U, y - 14 * U, 41 * U);
    if (s_now->map.on) text(x + 8 * U, y + 9 * U, WHITE, "This map has changes.");
    else text(x + 8 * U, y + 9 * U, WHITE, "%s stage %d has changes.", s_now->id, s_now->stage);
    for (i = 0; i < 3; i++) {
        int bx = x + (8 + 70 * i) * U, by = y + 28 * U, hot = in.x >= bx && in.x < bx + 66 * U && in.y >= by && in.y < by + 13 * U;
        if (!button_raw(bx, by, 66 * U, 13 * U, 0, hot, names[i])) continue;
        if (i == 0) save();
        if (i == 0 && dirty()) i = 2;           /* it did not work */
        if (i == 2) { s_ask = 0; return; }
        s_saved = s_rev;
        if (s_ask == 1) open_stage(s_ask_level, s_ask_stage);
        else if (s_ask == 3) { open_map(s_ask_map, s_ask_path); s_ask_map = NULL; editor_maps = 0; }
        else if (s_ask == 4) s_leave = 1;
        else s_quit = 1;
        s_ask = 0;
        return;
    }
}

/* ---- working on the map --------------------------------------------------- */

static void paint_stamp(int col, int row, int startCol, int startRow) {
    StageLayer *l = &s_now->layers[s_layer];
    int x, y;
    for (y = 0; y < s_stamp.h; y++) for (x = 0; x < s_stamp.w; x++) {
        int c = col + x, r = row + y, i;
        if (c < 0 || r < 0 || c >= l->r || r >= l->b) continue;
        /* Kept in step with where the stroke began, so a pattern joins up. */
        i = wrap(r - startRow, s_stamp.h) * s_stamp.w + wrap(c - startCol, s_stamp.w);
        s_now->cells[s_layer][r * l->r + c] = s_stamp.cell[i];
        if (s_with_ground && moves_with_map(s_layer) && (s_stamp.kinds || !s_stamp.cell[i])) {
            stage_set_kind(s_now, c + l->l, r + l->t, s_stamp.kinds ? s_stamp.kind[i] : 0);
        }
    }
}

static void use_map(void) {
    static int drag, dx, dy, startCol, startRow, pushed, moved, panX, panY, resize, node;
    double wx = s_x + in.x / s_zoom, wy = s_y + (in.y - s_map_t) / s_zoom;
    int here = !editor_window && in.x < s_map_w && in.y >= s_map_t && in.y < s_map_b;
    int tx = (int)floor(wx / TILE), ty = (int)floor(wy / TILE), col, row;
    int space = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_SPACE];
    enum { NONE, PAN, PAINT, PICK, MOVE, KIND, LINE, NODE };

    if (here && in.wheel) {
        static const double steps[] = { 0.125, 0.25, 0.5, 1, 1.5, 2, 3, 4, 6, 8 };
        int i, n = 0;
        for (i = 0; i < 10; i++) if (fabs(steps[i] - s_zoom) < fabs(steps[n] - s_zoom)) n = i;
        s_zoom = steps[(int)limit(n + (in.wheel > 0 ? 1 : -1), 0, 9)];
        s_x = wx - in.x / s_zoom;
        s_y = wy - (in.y - s_map_t) / s_zoom;
    }
    if (drag == NONE && here && (in.middle || (space && in.left))) { drag = PAN; panX = in.x; panY = in.y; }
    if (drag == PAN) {
        s_x -= (in.x - panX) / s_zoom;
        s_y -= (in.y - panY) / s_zoom;
        panX = in.x;
        panY = in.y;
        if (!in.middle && !in.left) drag = NONE;
        return;
    }
    if (s_used) return;

    switch (s_tool) {
    case TOOL_TILES: {
        const StageLayer *l = &s_now->layers[s_layer];
        int count = 0;
        const Piece *all = s_piece >= 0 ? pieces_of(s_now, &count) : NULL;
        if (s_piece >= count) s_piece = -1;
        if (s_piece >= 0) {                     /* its middle is at the mouse, its foot below it */
            const Piece *p = &all[s_piece];
            int px = tx - p->w / 2, py = ty - (p->how == PIECE_STANDS ? p->foot : p->how == PIECE_INSIDE ? p->h / 2 : p->h - 1);
            if (!here) break;
            if (in.rclick) { s_piece = -1; break; }
            draw_piece(p, to_x(px * TILE), to_y(py * TILE), TILE * s_zoom);
            if (in.click) { change(); piece_put(s_now, p, px, py, s_with_ground); }
            break;
        }
        double sx, sy;
        layer_shift(s_layer, &sx, &sy);
        cell_at(s_layer, wx, wy, &col, &row);
        if (drag == NONE && here && in.click) {
            if (!layer_shown(s_layer)) { note("This layer is hidden"); break; }
            drag = PAINT;
            change();
            startCol = col;
            startRow = row;
        } else if (drag == NONE && here && in.rclick) {
            drag = PICK;
            startCol = col;
            startRow = row;
        }
        if (drag == PAINT) paint_stamp(col, row, startCol, startRow);
        if (here || drag) {                     /* what would be painted or picked */
            int c = drag == PICK && startCol < col ? startCol : col, r = drag == PICK && startRow < row ? startRow : row;
            int w = drag == PICK ? abs(startCol - col) + 1 : s_stamp.w, h = drag == PICK ? abs(startRow - row) + 1 : s_stamp.h;
            double x0 = (floor((wx - sx) / TILE) + c - col) * TILE + sx, y0 = (floor((wy - sy) / TILE) + r - row) * TILE + sy;
            int x, y;
            if (drag == NONE) {
                tiles_on(l->kind == 1);
                glBegin(GL_QUADS);
                for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                    int cell = s_stamp.cell[y * w + x];
                    const U8 *t = l->colours[cell >> 12];
                    if (!(cell & TILE_BITS)) continue;
                    glColor3ub(t[0], t[1], t[2]);
                    tile_quad(cell, to_x(x0 + x * TILE), to_y(y0 + y * TILE), TILE * s_zoom);
                }
                glEnd();
                tiles_off();
            }
            frame(to_x(x0), to_y(y0), w * TILE * s_zoom, h * TILE * s_zoom, U, drag == PICK ? GREEN : YELLOW);
            if (drag == PICK && !in.right) {
                s_stamp.w = w < STAMP ? w : STAMP;
                s_stamp.h = h < STAMP ? h : STAMP;
                s_stamp.kinds = moves_with_map(s_layer);
                for (y = 0; y < s_stamp.h; y++) for (x = 0; x < s_stamp.w; x++) {
                    int cx = c + x, cy = r + y, in_it = cx >= 0 && cy >= 0 && cx < l->r && cy < l->b;
                    s_stamp.cell[y * s_stamp.w + x] = in_it ? s_now->cells[s_layer][cy * l->r + cx] : 0;
                    s_stamp.kind[y * s_stamp.w + x] = (U8)stage_kind_at(s_now, cx + l->l, cy + l->t);
                }
                s_tint = s_stamp.cell[0] >> 12;
                drag = NONE;
            }
        }
        break;
    }
    case TOOL_GROUND:
        if (drag == NONE && here && in.click) { drag = KIND; change(); }
        if (here && in.rclick) s_kind = stage_kind_at(s_now, tx, ty);
        if (drag == KIND) stage_set_kind(s_now, tx, ty, s_kind);
        if (here) frame(to_x(tx * TILE), to_y(ty * TILE), TILE * s_zoom, TILE * s_zoom, U, YELLOW);
        break;
    case TOOL_OBJECTS: {
        MapPath *way = s_object >= 0 ? path_of(s_now, &s_now->objects[s_object]) : NULL;
        if (here && in.rclick) s_add = -1, s_drawing = 0;
        if (s_object < 0) s_drawing = 0;
        if (s_drawing && drag == NONE && here && in.click) { drag = LINE; s_lineCount = 0; s_add = -1; }
        if (drag == LINE) {
            if (s_lineCount < 2000 && (!s_lineCount || s_line[s_lineCount - 1][0] != (short)wx || s_line[s_lineCount - 1][1] != (short)wy)) {
                s_line[s_lineCount][0] = (short)limit(wx, -2000, 32000);
                s_line[s_lineCount++][1] = (short)limit(wy, -2000, 32000);
            }
            if (!in.left) { drag = NONE; s_drawing = 0; drawn(); }
            break;
        }
        if (way && way->shape >= PATH_LINE && drag == NONE && here && in.click && s_add < 0) {      /* one of its points */
            const StageObject *o = &s_now->objects[s_object];
            int k;
            for (k = 0; k < way->nodes && drag == NONE; k++) if (fabs(in.x - to_x(o->x + way->node[k][0])) <= 3 * U && fabs(in.y - to_y(o->y + way->node[k][1])) <= 3 * U) { drag = NODE; node = k; pushed = 0; }
        }
        if (drag == NODE && way) {
            const StageObject *o = &s_now->objects[s_object];
            if (!pushed && (abs((int)wx - o->x - way->node[node][0]) > 1 || abs((int)wy - o->y - way->node[node][1]) > 1)) { change(); pushed = 1; o = &s_now->objects[s_object]; way = path_of(s_now, o); }
            if (pushed) { way->node[node][0] = (short)(wx - o->x); way->node[node][1] = (short)(wy - o->y); path_limit(way); }
            break;
        }
        if (s_add >= 0) {
            const Picture *p = picture(kind_at(s_add)->sprite);
            int x = in.shift ? (int)wx : ((int)wx & ~7), y = in.shift ? (int)wy : ((int)wy | 15);
            if (!here) break;
            if (!in.shift) y = on_floor(kind_at(s_add), x, y);
            if (p->w) draw_picture(p, to_x(x + p->x), to_y(y + p->y), p->w * s_zoom, p->h * s_zoom, 0xFFFFFFA0);
            if (in.click) { change(); place_new(kind_at(s_add), x, y); }
            break;
        }
        if (here && in.click) {
            s_object = object_at(wx, wy);
            if (s_object >= 0) {
                drag = MOVE;
                pushed = moved = 0;
                dx = s_now->objects[s_object].x - (int)wx;
                dy = s_now->objects[s_object].y - (int)wy;
                panX = in.x;
                panY = in.y;
            }
        }
        if (drag == MOVE && s_object >= 0) {
            int x = (int)wx + dx, y = (int)wy + dy;
            if (abs(in.x - panX) + abs(in.y - panY) > 3) moved = 1;
            if (in.ctrl) { x = x & ~7; y = y | 15; }
            if (moved && (x != s_now->objects[s_object].x || y != s_now->objects[s_object].y)) {
                if (!pushed) { change(); pushed = 1; }
                move_object(&s_now->objects[s_object], x, y);
            }
        }
        break;
    }
    case TOOL_ZONES:
        if (here && in.click) {
            int was = s_zone;
            const StageZone *z = was >= 0 ? &s_now->zones[was] : NULL;
            resize = z && fabs(in.x - to_x(z->r)) <= 6 * U && fabs(in.y - to_y(z->b)) <= 6 * U;
            if (!resize) s_zone = zone_at(wx, wy);
            if (s_zone >= 0) {
                z = &s_now->zones[s_zone];
                drag = MOVE;
                pushed = 0;
                dx = (resize ? z->r : z->l) - (int)wx;
                dy = (resize ? z->b : z->t) - (int)wy;
            }
        }
        if (drag == MOVE && s_zone >= 0) {
            StageZone n = s_now->zones[s_zone], *z = &s_now->zones[s_zone];
            int x = (int)wx + dx, y = (int)wy + dy;
            if (!in.shift) { x = (x + 8) & ~15; y = (y + 8) & ~15; }
            if (resize) {
                n.r = (short)(x > n.l + 8 ? x : n.l + 8);
                n.b = (short)(y > n.t + 8 ? y : n.t + 8);
            } else {
                n.r = (short)(n.r + x - n.l); n.l = (short)x;
                n.b = (short)(n.b + y - n.t); n.t = (short)y;
            }
            if ((abs(x - (resize ? z->r : z->l)) >= 8 || abs(y - (resize ? z->b : z->t)) >= 8 || pushed) && memcmp(&n, z, sizeof(n)) != 0) {
                if (!pushed) { change(); pushed = 1; }
                *z = n;
            }
        }
        break;
    case TOOL_START:
        if (here && in.click && tx >= 0 && ty >= 0 && tx < s_now->header.width && ty < s_now->header.height) {
            change();
            s_now->header.startX = (short)tx;
            s_now->header.startY = (short)ty;
        }
        break;
    }
    if (s_tool == TOOL_PLATFORMS && canal_map(s_now)) canal_use(here, tx, ty);
    else if (s_tool == TOOL_PLATFORMS) platform_use(here, tx, ty);
    if (!in.left && drag != PICK) drag = NONE;
}

static void draw_map(void) {
    int order[STAGE_LAYERS], i, j, done = 0, w = s_now->header.width * TILE, h = s_now->header.height * TILE;
    enum { OBJECTS_Z = 1000 };
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, s_h - s_map_b, s_map_w, s_map_b - s_map_t);
    box(0, s_map_t, s_map_w, s_map_b - s_map_t, 0x0A0A10FF);
    /* A map's far layers are drawn where the game's picture would be. */
    if (s_now->map.on) box(to_x(0), to_y(0), w * s_zoom, h * s_zoom, 0x20222EFF);
    i = s_now->map.on;
    box(to_x(i ? limit(s_x + s_map_w / s_zoom / 2 - SCREEN_W / 2, 0, w - SCREEN_W) : 0), to_y(i ? limit(s_y + (s_map_b - s_map_t) / s_zoom / 2 - SCREEN_H / 2, 0, h - SCREEN_H) : 0),
        (i ? SCREEN_W : w) * s_zoom, (i ? SCREEN_H : h) * s_zoom,
        (U32)s_now->header.back[0] << 24 | (U32)s_now->header.back[1] << 16 | (U32)s_now->header.back[2] << 8 | 255);
    for (i = 0; i < s_now->layerCount; i++) {
        for (j = i; j > 0 && s_now->layers[order[j - 1]].z > s_now->layers[i].z; j--) order[j] = order[j - 1];
        order[j] = i;
    }
    for (i = 0; i < s_now->layerCount; i++) {
        if (!done && s_now->layers[order[i]].z > OBJECTS_Z) { if (s_show_objects) draw_objects(); done = 1; }
        if (layer_shown(order[i])) draw_layer(order[i]);
    }
    if (!done && s_show_objects) draw_objects();
    if (s_tool == TOOL_OBJECTS) draw_ways();
    if (s_tool == TOOL_GROUND) draw_ground(0x90);
    else if (s_show_ground) draw_ground(0x50);
    if (s_tool == TOOL_ZONES) draw_zones();
    if (s_show_grid && s_zoom >= 1) {
        for (i = (int)(s_x / TILE) * TILE; i < s_x + s_map_w / s_zoom; i += TILE) box(to_x(i), s_map_t, 1, s_h, 0xFFFFFF20);
        for (i = (int)(s_y / TILE) * TILE; i < s_y + s_h / s_zoom; i += TILE) box(0, to_y(i), s_map_w, 1, 0xFFFFFF20);
    }
    {
        double x = to_x(s_now->header.startX * TILE), y = to_y(s_now->header.startY * TILE);
        box(x, y, TILE * s_zoom, TILE * s_zoom, 0x30FF6060);
        frame(x, y, TILE * s_zoom, TILE * s_zoom, U, GREEN);
        text((int)x, (int)y - 9 * U, GREEN, "START");
    }
    jumps_draw();
    map_marks();
    frame(to_x(0) - 1, to_y(0) - 1, w * s_zoom + 2, h * s_zoom + 2, 1, GREY);
    use_map();
    glDisable(GL_SCISSOR_TEST);
}

static void draw_foot(void) {
    double wx = s_x + in.x / s_zoom, wy = s_y + (in.y - s_map_t) / s_zoom;
    int here = in.x < s_map_w && in.y >= s_map_t && in.y < s_map_b;
    static const char *const help[TOOLS] = {
        "Left paints, right (drag) picks up. G ground, H things, J jumps, L lines",
        "Left paints, right picks up",
        "Click to choose, drag to move (Ctrl: grid). Shift: not on the floor",
        "Drag to move, the yellow corner for the size (Shift: no grid)",
        "Click where the stage starts",
        "Drag to draw one. Click one: drag it, or its ends; Del, N another look. Right: rubber",
        "The map: its name and size, and what is wrong with it. F shows all of it",
        "Fog, wind, clouds, snow. They are seen in the game: F5 plays from here",
        "Each change makes the whole map anew. Undo brings the last one back",
    };
    const char *tells = s_tool == TOOL_PLATFORMS && canal_map(s_now) ? "Drag to draw, right: land. [ and ]: size of the brush. N: water, land, exit"
        : s_tool == TOOL_TILES && s_show_pieces && s_now->map.on ? "Choose a piece, then click where it goes. Undo takes it away" : help[s_tool];
    box(0, s_map_b, s_map_w, s_h - s_map_b, DARK);
    if ((int)(s_note_until - SDL_GetTicks()) > 0) {
        text(3 * U, s_map_b + 2 * U, YELLOW, "%s", s_note);
    } else if (g_heapSpare && here && s_tool == TOOL_OBJECTS) {
        text(3 * U, s_map_b + 2 * U, YELLOW, "Too many things: the memory was full, and some were left out");
    } else if (here) {
        text(3 * U, s_map_b + 2 * U, WHITE, "%d,%d tile %d,%d  %s", (int)floor(wx), (int)floor(wy), (int)floor(wx / TILE), (int)floor(wy / TILE),
             kind_name(stage_kind_at(s_now, (int)floor(wx / TILE), (int)floor(wy / TILE))));
    }
    text(3 * U, s_map_b + 12 * U, GREY, "%s", tells);
}

/* ---- keys ----------------------------------------------------------------- */

static void key_down(SDL_Keycode key, int mod) {
    int ctrl = (mod & KMOD_CTRL) != 0, shift = (mod & KMOD_SHIFT) != 0;
    if (s_ask) {
        if (key == SDLK_ESCAPE) s_ask = 0;
        return;
    }
    if (map_type_key(key)) return;
    if (editor_maps) {
        if (key == SDLK_ESCAPE) {
            editor_maps = 0;
            if (s_from_menu && !s_now->map.on) s_leave = 1;     /* there was nothing else to do here */
        }
        return;
    }
    if (!ctrl && s_tool == TOOL_PLATFORMS && (canal_map(s_now) ? canal_key(key) : platform_key(key))) return;
    if (ctrl) {
        switch (key) {
        case SDLK_z: step_back(shift); break;
        case SDLK_y: step_back(1); break;
        case SDLK_s: save(); break;
        case SDLK_d:
            if (s_tool == TOOL_OBJECTS && s_object >= 0) {
                StageObject o = s_now->objects[s_object];
                change();
                move_object(&o, o.x + 16, o.y);
                add_object(&o);
            }
            break;
        case SDLK_q:
            if (dirty()) s_ask = 2;
            else s_quit = 1;
            break;
        }
        return;
    }
    switch (key) {
    case SDLK_1: case SDLK_2: case SDLK_3: case SDLK_4: case SDLK_5: case SDLK_6: case SDLK_7: case SDLK_8: case SDLK_9:
        if (key - SDLK_1 < TOOL_MAP || s_now->map.on) editor_tool(key - SDLK_1);
        break;
    case SDLK_f: editor_whole(); break;
    case SDLK_m: maps_show(s_path[0] ? s_path : NULL); break;
    case SDLK_j: jumps_toggle(); break;
    case SDLK_g: s_show_ground = !s_show_ground; break;
    case SDLK_h: s_show_objects = !s_show_objects; break;
    case SDLK_l: s_show_grid = !s_show_grid; break;
    case SDLK_e:
        s_stamp.w = s_stamp.h = 1;
        s_stamp.cell[0] = 0;
        s_stamp.kinds = 0;
        break;
    case SDLK_HOME: look_at(s_now->header.startX * TILE, s_now->header.startY * TILE); break;
    case SDLK_DELETE: case SDLK_BACKSPACE:
        if (s_tool == TOOL_OBJECTS && s_object >= 0) { change(); remove_object(s_object); }
        else if (s_tool == TOOL_ZONES && s_zone >= 0) { change(); remove_zone(s_zone); }
        break;
    case SDLK_ESCAPE:
        if (s_add >= 0) s_add = -1;
        else if (s_from_menu && dirty()) s_ask = 4;
        else s_leave = 1;
        break;
    case SDLK_F8: if (s_from_menu && dirty()) s_ask = 4; else s_leave = 1; break;
    case SDLK_F5: s_leave = 2; break;
    case SDLK_F6: s_leave = 3; break;
    case SDLK_F11: port_window_toggle_fullscreen(); SDL_ShowCursor(SDL_ENABLE); break;
    }
}

/* Test input: a line a picture. "move X Y", "down B", "up B" (1 left, 3 right),
 * "wheel N", "key NAME [ctrl]", "type WORDS", "drop FILE", "shot FILE", "wait". At the end it goes on as
 * with F8; "quit" ends the program. */
static FILE *s_script;
static char s_shot[300];
static int s_script_wheel;
static void read_script(void) {
    char line[400], word[300];
    SDL_Event e;
    int a, b;
    if (!s_script) return;
    if (!fgets(line, sizeof(line), s_script)) {
        fclose(s_script);
        s_script = NULL;
        s_leave = 1;
        return;
    }
    memset(&e, 0, sizeof(e));
    if (sscanf(line, "move %d %d", &a, &b) == 2) {
        in.x = a; in.y = b;
    } else if (sscanf(line, "down %d", &a) == 1 || sscanf(line, "up %d", &b) == 1) {
        e.type = line[0] == 'd' ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = (Uint8)(line[0] == 'd' ? a : b);
        e.button.x = -1;
        SDL_PushEvent(&e);
    } else if (sscanf(line, "wheel %d", &a) == 1) {
        s_script_wheel = a;
    } else if (sscanf(line, "key %299s", word) == 1) {
        key_down(SDL_GetKeyFromName(word), strstr(line, " ctrl") ? KMOD_CTRL : 0);
    } else if (sscanf(line, "type %299[^\n]", word) == 1) {
        map_type(word);
    } else if (sscanf(line, "drop %299s", word) == 1) {
        maps_dropped(word);
    } else if (sscanf(line, "shot %299s", word) == 1) {
        strcpy(s_shot, word);
    } else if (strncmp(line, "quit", 4) == 0) {
        s_quit = 1;
    }
}
static void take_shot(void) {
    U8 *px = malloc((size_t)(s_w * s_h * 3));
    FILE *f = fopen(s_shot, "wb");
    int y;
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, s_w, s_h, GL_RGB, GL_UNSIGNED_BYTE, px);
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", s_w, s_h);
        for (y = s_h - 1; y >= 0; y--) fwrite(px + y * s_w * 3, 3, (size_t)s_w, f);
        fclose(f);
    }
    free(px);
    s_shot[0] = 0;
}

static void read_events(void) {
    SDL_Event e;
    int ww, wh, wait = s_script ? 0 : 15;
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    in.click = in.rclick = in.up = 0;
    in.wheel = s_script_wheel;
    s_script_wheel = 0;
    SDL_GetWindowSize(window, &ww, &wh);
    while (SDL_WaitEventTimeout(&e, wait)) {
        wait = 0;
        switch (e.type) {
        case SDL_QUIT: if (dirty()) s_ask = 2; else s_quit = 1; break;
        case SDL_KEYDOWN: key_down(e.key.keysym.sym, e.key.keysym.mod); break;
        case SDL_TEXTINPUT: map_type(e.text.text); break;
        case SDL_DROPFILE:
            maps_dropped(e.drop.file);
            SDL_free(e.drop.file);
            break;
        case SDL_MOUSEMOTION:
            if (s_script) break;
            in.x = ww ? e.motion.x * s_w / ww : e.motion.x;
            in.y = wh ? e.motion.y * s_h / wh : e.motion.y;
            break;
        case SDL_MOUSEWHEEL: in.wheel += e.wheel.y; break;
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
            int on = e.type == SDL_MOUSEBUTTONDOWN;
            if (e.button.button == SDL_BUTTON_LEFT) { in.left = on; in.click = on; in.up = !on; }
            if (e.button.button == SDL_BUTTON_RIGHT) { in.right = on; in.rclick = on; }
            if (e.button.button == SDL_BUTTON_MIDDLE) in.middle = on;
            goto enough;                        /* one press or release a picture */
        }
        }
    }
enough:
    in.shift = (SDL_GetModState() & KMOD_SHIFT) != 0;
    in.ctrl = (SDL_GetModState() & KMOD_CTRL) != 0;
}

/* The arrow keys and WASD move the map. */
static void scroll_keys(void) {
    const Uint8 *key = SDL_GetKeyboardState(NULL);
    static unsigned last;
    unsigned now = SDL_GetTicks();
    double by = (now - last > 100 ? 16 : now - last) * (key[SDL_SCANCODE_LSHIFT] ? 1.8 : 0.7) / s_zoom;
    last = now;
    if (in.ctrl || editor_window || map_typing()) return;
    if (key[SDL_SCANCODE_LEFT] || key[SDL_SCANCODE_A]) s_x -= by;
    if (key[SDL_SCANCODE_RIGHT] || key[SDL_SCANCODE_D]) s_x += by;
    if (key[SDL_SCANCODE_UP] || key[SDL_SCANCODE_W]) s_y -= by;
    if (key[SDL_SCANCODE_DOWN] || key[SDL_SCANCODE_S]) s_y += by;
}

static void set_sizes(void) {
    U = s_h < 500 || s_w < 640 ? 1 : s_h < 1300 || s_w < 1500 ? 2 : 3;
    s_map_w = s_w - 118 * U;
    s_map_t = 28 * U;
    s_map_b = s_h - 22 * U;
}

/* The game's window can be too small to work in. */
static int s_old_w, s_old_h;
static void grow_window(void) {
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    SDL_Rect room;
    int w, h, x, y;
    s_old_w = 0;
    if (!window || SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) return;
    SDL_GetWindowSize(window, &w, &h);
    if (w >= 1200 && h >= 700) return;
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window), &room) != 0) { room.x = room.y = 0; room.w = 1366; room.h = 768; }
    s_old_w = w;
    s_old_h = h;
    if (w < 1280) w = room.w < 1340 ? room.w - 60 : 1280;
    if (h < 800) h = room.h < 880 ? room.h - 80 : 800;
    SDL_SetWindowSize(window, w, h);
    SDL_GetWindowPosition(window, &x, &y);      /* keep all of it on the desktop */
    if (x + w > room.x + room.w) x = room.x + room.w - w - 10;
    if (y + h > room.y + room.h) y = room.y + room.h - h - 10;
    SDL_SetWindowPosition(window, x, y);
}
static void shrink_window(void) {
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    if (s_old_w && !(SDL_GetWindowFlags(window) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED))) SDL_SetWindowSize(window, s_old_w, s_old_h);
}

/* From the menu: maps only. path: one that was dropped on the window, or 0. */
void port_editor_maps(const char *path) {
    s_from_menu = 1;
    if (path) maps_dropped(path);
    else maps_show(s_path[0] ? s_path : NULL);
    port_editor_run();
    s_from_menu = 0;
}

static int s_startedLevel, s_startedStage;
int port_editor_started(int level, int stage) { return s_startedLevel && level == s_startedLevel && stage == s_startedStage; }
static void say_way_back(void) {
    static int said;
    if (!said++) evil_tell("BACK TO THE MAP MAKER: F8, OR IN THE PAUSE MENU");
}

void port_editor_run(void) {
    char id[8];
    int stage, x, y, i, level = -1, cursor = SDL_ShowCursor(SDL_QUERY);
    const char *script = getenv("PORT_EDIT_SCRIPT");

    if (!port_editor_where(id, &stage, &x, &y)) {
        strcpy(id, "PHRO");
        stage = 1;
        x = y = -1;
    }
    if (!s_level_count) s_level_count = stage_levels(s_levels, 32);
    for (i = 0; i < s_level_count; i++) if (strcmp(s_levels[i].id, id) == 0) level = i;
    if (level < 0) return;
    grow_window();
    if (!port_gpu_direct_begin(&s_w, &s_h)) return;
    set_sizes();
    port_spu_set_paused(1);
    SDL_ShowCursor(SDL_ENABLE);
    if (script) s_script = fopen(script, "r");
    if (!s_now || (!(s_from_menu || s_now->map.on) && (s_disc->level != level || s_disc->stage != stage))) {
        if (dirty()) {                          /* the game went on to another stage */
            port_editor_rescue();
            note("The changes to %s-%d are in its .unsaved.txt", s_now->id, s_now->stage);
        }
        if (!open_stage(level, stage)) {
            port_gpu_direct_end();
            shrink_window();
            port_spu_set_paused(0);
            return;
        }
        s_played = s_rev;
    }
    if (x >= 0 && !s_from_menu && s_disc->level == level) look_at(x, y);
    s_leave = s_quit = s_ask = 0;
    memset(&in, 0, sizeof(in));
    port_gpu_direct_end();

    while (!s_leave && !s_quit) {
        read_script();
        read_events();
        if (s_leave || s_quit || !port_gpu_direct_begin(&s_w, &s_h)) break;
        set_sizes();
        scroll_keys();
        s_used = 0;
        /* The panels take their clicks before the map does. */
        if (in.click && (in.x >= s_map_w || in.y < s_map_t || in.y >= s_map_b)) s_used = 1;
        editor_window = s_ask ? WINDOW_ASK : editor_maps ? WINDOW_MAPS : WINDOW_NONE;
        if (editor_window) s_used = 1;
        editor_drawing = WINDOW_NONE;
        draw_map();
        draw_panel();
        draw_bar();
        draw_foot();
        if (editor_maps) maps_window();
        if (s_ask) draw_ask();
        if (s_shot[0]) take_shot();
        port_gpu_direct_end();
        SDL_GL_SwapWindow(SDL_GL_GetCurrentWindow());
    }

    SDL_ShowCursor(cursor);
    shrink_window();
    if (s_quit) {
        port_pad_request_quit();
        return;
    }
    port_spu_set_paused(port_pad_paused());
    if (s_leave == 1 && (s_from_menu || s_played == s_rev || (s_now->map.on && strcmp(id, "MAPS") != 0))) return;     /* the game goes on */
    x = y = -1;
    if (s_leave == 2) {                         /* at the mouse, or in the middle of the map */
        int here = in.x < s_map_w && in.y >= s_map_t && in.y < s_map_b;
        x = (int)limit((s_x + (here ? in.x : s_map_w / 2) / s_zoom) / TILE, 0, s_now->header.width - 1);
        y = (int)limit((s_y + (here ? in.y - s_map_t : (s_map_b - s_map_t) / 2) / s_zoom) / TILE, 0, s_now->header.height - 1);
    }
    s_played = s_rev;
    say_way_back();
    s_startedLevel = s_now->map.on ? 0 : s_levels[s_disc->level].number;
    s_startedStage = s_disc->stage;
    if (s_now->map.on) {
        map_exits(s_now);                       /* stage_set_live gives the game this one */
        map_use(s_now, s_path);
        if (s_leave == 2) stage_set_live(s_now, x, y);
        else stage_set_live(NULL, -1, 0);
        port_map_start();
        return;
    }
    stage_set_live(s_now, x, y);
    port_editor_start(s_levels[s_disc->level].number, s_disc->stage);
}
