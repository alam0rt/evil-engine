#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port_gl.h"
#include "port_runtime.h"
#include "port_hal.h"
#include "game_files.h"
#include "view.h"
#include "title.h"
#include "flow.h"
#include "grains.h"
#include "ground.h"
#include "mist.h"
#include "panel.h"

/* What is set here ends up in `row`, which the game reads as any other of the table. */
static int angle, strength = 28, light = 1, shown = 1, view;
static VapourPlace row = { .r = 46, .g = 58, .b = 66, .depth = 800, .among = 1, .grains = VAPOUR_SNOW, .grainCount = 3000,
                           .wind = { 0, 0, 200, 90, 30, 30 }, .fires = 1 };
static float timeAir, timeGrains;
enum { NO_VIEW, ARROWS, COLOURS, HEAT, VIEWS };

static int limit(int v, int least, int most) { return v < least ? least : v > most ? most : v; }

static void apply(void) {
    row.wind.x = (short)lroundf(cosf(angle * 0.0174533f) * strength);
    row.wind.y = (short)lroundf(-sinf(angle * 0.0174533f) * strength);
    row.r = light ? 46 : 0;
    row.g = light ? 58 : 0;
    row.b = light ? 66 : 0;
}

/* PORT_VAPOUR_TRY="angle=0,wind=24,gust=200,every=90,sway=30,swirl=20,kind=1,grains=2000,light=1,fires=1,view=0,panel=1" */
static void from_text(const char *text) {
    static const struct { const char *name; int *at; } k_plain[] = {
        { "angle", &angle }, { "wind", &strength }, { "light", &light }, { "view", &view }, { "panel", &shown } };
    static const struct { const char *name; short *at; } k_row[] = {
        { "gust", &row.wind.gust }, { "every", &row.wind.every }, { "sway", &row.wind.sway }, { "swirl", &row.wind.swirl },
        { "grains", &row.grainCount } };
    char name[16];
    int value, used, i;
    while (text && sscanf(text, "%15[a-z]=%d%n", name, &value, &used) == 2) {
        for (i = 0; i < (int)(sizeof k_plain / sizeof *k_plain); i++) if (!strcmp(name, k_plain[i].name)) *k_plain[i].at = value;
        for (i = 0; i < (int)(sizeof k_row / sizeof *k_row); i++) if (!strcmp(name, k_row[i].name)) *k_row[i].at = (short)value;
        if (!strcmp(name, "fires")) row.fires = value != 0;
        if (!strcmp(name, "kind")) row.grains = (unsigned char)limit(value, 0, GRAIN_KINDS - 1);
        text += used;
        if (*text == ',') text++;
    }
}

int panel_asked(void) {
    static int asked = -1;
    if (asked < 0) {
        const char *test = getenv("PORT_VAPOUR_EVERYWHERE");
        asked = test && atoi(test);
    }
    return asked;
}

const VapourPlace *panel_place(int level, int stage) {
    static int begun;
    if (!panel_asked()) return NULL;
    if (!begun) {
        int i;
        begun = 1;
        /* Where there is a fire: as its row has it, until other keys are pressed. */
        for (i = 0; i < vapour_placeCount; i++) if (vapour_places[i].fires && vapour_places[i].level == level) strength = light = row.grains = 0;
        from_text(getenv("PORT_VAPOUR_TRY"));
        apply();
    }
    row.level = (unsigned char)level;
    row.stage = (unsigned char)stage;
    return &row;
}

void panel_time(float air, float grains) {
    timeAir += (air - timeAir) * 0.05f;
    timeGrains += (grains - timeGrains) * 0.05f;
}

int panel_key(int sym) {
    VapourWind *w = &row.wind;
    if (!row.level) return 0;
    if (sym == SDLK_F4) {
        shown = !shown;
        return 1;
    }
    if (!shown) return 0;
    switch (sym) {
    case SDLK_LEFTBRACKET:  angle = (angle + 15) % 360; break;
    case SDLK_RIGHTBRACKET: angle = (angle + 345) % 360; break;
    case SDLK_COMMA:  strength = limit(strength - 4, 0, 160); break;
    case SDLK_PERIOD: strength = limit(strength + 4, 0, 160); break;
    case SDLK_n: w->gust = (short)limit(w->gust - 50, 0, 600); break;
    case SDLK_m: w->gust = (short)limit(w->gust + 50, 0, 600); break;
    case SDLK_v: w->swirl = (short)limit(w->swirl - 5, 0, 60); break;
    case SDLK_b: w->swirl = (short)limit(w->swirl + 5, 0, 60); break;
    case SDLK_c: row.grains = (unsigned char)((row.grains + 1) % GRAIN_KINDS); break;
    case SDLK_6: row.grainCount = (short)limit(row.grainCount - 500, 0, GRAINS_MOST - 192); break;
    case SDLK_7: row.grainCount = (short)limit(row.grainCount + 500, 0, GRAINS_MOST - 192); break;
    case SDLK_t: view = (view + 1) % VIEWS; break;
    case SDLK_r: light = !light; break;
    case SDLK_f:
        port_log("vapour: { %d, %d, %d, %d, %d, %d, 0, 0, 0, 1, %d /* %s */, %d, { %d, %d, %d, %d, %d, %d }, 1 },", row.level, row.stage,
                 row.r, row.g, row.b, row.depth, row.grains, grain_kinds[row.grains].name, row.grainCount,
                 w->x, w->y, w->gust, w->every, w->sway, w->swirl);
        return 1;
    default: return 0;
    }
    apply();
    return 1;
}

static void box(float x, float y, float w, float h) {
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
}

static void say(float x, float y, float dot, const char *text) {
    int i, j;
    glBegin(GL_QUADS);
    for (; *text; text++, x += 6 * dot) {
        const unsigned char *letter = port_plain_letter(*text);
        for (j = 0; j < 8; j++) for (i = 0; i < 8; i++) if (letter[j] & 0x80 >> i) box(x + i * dot, y + j * dot, dot, dot);
    }
    glEnd();
}

static void arrow(float x, float y, float dx, float dy, float thick) {
    float n = hypotf(dx, dy), a = dx / n * thick, b = dy / n * thick, ex = x + dx, ey = y + dy;
    glVertex2f(x - b, y + a);
    glVertex2f(x + b, y - a);
    glVertex2f(ex + b, ey - a);
    glVertex2f(ex - b, ey + a);
    glVertex2f(ex + 3 * a, ey + 3 * b);
    glVertex2f(ex - 3 * b, ey + 3 * a);
    glVertex2f(ex, ey);
    glVertex2f(ex + 3 * b, ey - 3 * a);
}

/* Over the game: x and y of the window for a place in the level is (place - camera) * size + corner. */
static void show_air(void) {
    int l, t, r, b, x, y, vx, vy, vw, vh, cx, cy, every = view == ARROWS ? 12 : 4;
    float size;
    if (!port_gpu_view(&vx, &vy, &vw, &vh) || !mist_camera(&cx, &cy)) return;
    size = (float)vw / (VIEW_W + 2 * g_viewMargin);
    mist_area(&l, &t, &r, &b);
    if (l < cx - g_viewMargin) l = cx - g_viewMargin;
    if (t < cy - g_viewMarginY) t = cy - g_viewMarginY;
    if (r > cx + VIEW_W + g_viewMargin) r = cx + VIEW_W + g_viewMargin;
    if (b > cy + VIEW_H + g_viewMarginY) b = cy + VIEW_H + g_viewMarginY;
    while ((r - l) / every > 200) every *= 2;
    glBegin(GL_QUADS);
    for (y = t - (t % every + every) % every; y < b; y += every) for (x = l - (l % every + every) % every; x < r; x += every) {
        float px = vx + (x - cx + g_viewMargin) * size, py = vy + (y - cy + g_viewMarginY) * size, dx, dy, v;
        if (ground_blocked(x + every / 2, y + every / 2)) {
            glColor4f(0.8f, 0.3f, 0.3f, 0.25f);
            box(px, py, every * size, every * size);
            continue;
        }
        if (view == HEAT && (v = mist_heat(x + every / 2, y + every / 2)) > 0.01f) {
            glColor4f(1, fminf(v * 1.2f, 1), v * v, fminf(0.25f + v, 0.9f));
            box(px, py, every * size, every * size);
        }
        if (!mist_speed(x + every / 2, y + every / 2, &dx, &dy) || (v = hypotf(dx, dy)) < 0.05f) continue;
        if (view == HEAT) continue;
        if (view == COLOURS) {          /* the direction as red and blue, the speed as light */
            float f = fminf(v / 6, 1);
            glColor4f(0.5f + 0.5f * dx / v, 0.5f + 0.5f * dy / v, 0.5f - 0.5f * dx / v, f * 0.8f);
            box(px, py, every * size, every * size);
        } else {
            float f = fminf(v / 5, 1), scale = every * 0.9f * size * fminf(v / 3, 1.2f) / v;
            glColor4f(0.4f + 0.6f * f, 0.9f, 1 - 0.7f * f, 0.9f);
            arrow(px + every * size / 2 - dx * scale / 2, py + every * size / 2 - dy * scale / 2, dx * scale, dy * scale, fmaxf(0.35f * size, 0.6f));
        }
    }
    glEnd();
}

void panel_draw(void) {
    char lines[11][48];
    const VapourWind *w = &row.wind;
    int i, n = 0, width, height;
    float dot;
    if (!row.level || !mist_camera(&i, &i) || g_titlePaused || (!shown && view == NO_VIEW)) return;
    if (!port_gpu_direct_begin(&width, &height)) return;
    glDisable(GL_TEXTURE_2D);
    if (view != NO_VIEW) show_air();
    if (shown) {
        dot = fmaxf(1, floorf(height / 400.0f));
#define LINE(...) snprintf(lines[n++], sizeof *lines, __VA_ARGS__)
        LINE("[ ]  WIND FROM %s  %d", w->x < 0 ? "RIGHT" : "LEFT", angle);
        LINE(", .  STRENGTH %.2f PIXELS/STEP", strength / 16.0f);
        LINE("N M  GUSTS +%d%%", w->gust);
        LINE("V B  SWIRL %d", w->swirl);
        LINE("C    GRAINS: %s", grain_kinds[row.grains].name);
        LINE("6 7  HOW MANY %d, %d LIE", row.grainCount, grains_lying());
        LINE("T    SHOW THE AIR: %s", view == ARROWS ? "ARROWS" : view == COLOURS ? "COLOURS" : view == HEAT ? "HEAT" : "NO");
        LINE("R    MIST %s", light ? "ON" : "OFF");
        LINE("F    WRITE THE ROW TO THE LOG");
        LINE("F4   PANEL");
        LINE("AIR %.2f MS, GRAINS %.2f MS", timeAir, timeGrains);
#undef LINE
        glColor4f(0, 0, 0, 0.6f);
        glBegin(GL_QUADS);
        box(4 * dot, height - (n * 9 + 8) * dot, 184 * dot, (n * 9 + 4) * dot);
        glEnd();
        glColor4f(0.8f, 0.85f, 0.75f, 1);
        for (i = 0; i < n; i++) say(8 * dot, height - ((n - i) * 9 + 5) * dot, dot, lines[i]);
    }
    port_gpu_direct_end();
}
