/* filters_pc.c  --  another look for the finished picture: which one, and how it gets there. See looks.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disc_assets.h"
#include "evil.h"
#include "port_gl.h"
#include "port_runtime.h"
#include "looks.h"

enum { LETTERS_COLOUR = 1, LETTERS_GREEN };
static const struct { const char *name, *hint, *look; int letters; } k_filters[] = {
    { "OFF",         "THE PICTURE AS IT IS", 0, 0 },
    { "TRUE COLOUR", "AS A TELEVISION OF 1998 SHOWED IT, WORKED OUT FOR TODAY'S MONITORS", k_true, 0 },
    { "VIVID",       "RICHER COLOURS AND A LITTLE MORE CONTRAST", k_vivid, 0 },
    { "OLD TV",      "LINES, GLOW AND BENT GLASS", k_tv, 0 },
    { "SILENT FILM", "GRAIN, SCRATCHES AND AN UNSTEADY LAMP", k_silent, 0 },
    { "ASCII",       "THE WHOLE GAME IN LETTERS", 0, LETTERS_COLOUR },
    { "TERMINAL",    "THE WHOLE GAME IN GREEN LETTERS", 0, LETTERS_GREEN },
    { "POCKET",      "FOUR GREENS AND LARGE PIXELS", k_pocket, 0 },
    { "COMIC",       "DOTS OF FOUR INKS ON PAPER", k_comic, 0 },
    { "PENCIL",      "OUTLINES AND HATCHING", k_pencil, 0 },
};
enum { FILTERS = sizeof(k_filters) / sizeof(k_filters[0]) };
static int s_filter;
static unsigned s_steps;

/* ---- letters ------------------------------------------------------------------ */
/* Seven rows of five dots; 16 = the left one. */
static const unsigned char k_letters[][7] = {
    { 0, 0, 0, 0, 0, 0, 0 },            { 0, 0, 0, 0, 0, 12, 12 },          /*   . */
    { 4, 4, 8, 0, 0, 0, 0 },            { 8, 4, 2, 0, 0, 0, 0 },            /* ' ` */
    { 10, 10, 10, 0, 0, 0, 0 },         { 4, 10, 17, 0, 0, 0, 0 },          /* " ^ */
    { 0, 0, 0, 0, 0, 0, 31 },           { 0, 0, 0, 31, 0, 0, 0 },           /* _ - */
    { 0, 12, 12, 0, 12, 12, 0 },        { 0, 0, 31, 0, 31, 0, 0 },          /* : = */
    { 1, 2, 2, 4, 8, 8, 16 },           { 16, 8, 8, 4, 2, 2, 1 },           /* / \ */
    { 4, 4, 4, 4, 4, 4, 4 },            { 0, 4, 4, 31, 4, 4, 0 },           /* | + */
    { 2, 4, 8, 8, 8, 4, 2 },            { 8, 4, 2, 2, 2, 4, 8 },            /* ( ) */
    { 31, 4, 4, 4, 4, 4, 4 },           { 31, 1, 2, 4, 8, 8, 8 },           /* T 7 */
    { 16, 16, 16, 16, 16, 16, 31 },     { 1, 1, 1, 1, 17, 17, 14 },         /* L J */
    { 31, 16, 16, 30, 16, 16, 16 },     { 30, 17, 17, 30, 16, 16, 16 },     /* F P */
    { 17, 17, 10, 4, 4, 4, 4 },         { 0, 0, 0, 14, 1, 15, 15 },         /* Y a */
    { 16, 16, 22, 25, 17, 17, 30 },     { 1, 1, 13, 19, 17, 17, 15 },       /* b d */
    { 0, 0, 14, 17, 17, 17, 14 },       { 0, 0, 17, 10, 4, 10, 17 },        /* o x */
    { 14, 17, 17, 17, 17, 17, 14 },     { 14, 17, 17, 14, 17, 17, 14 },     /* O 8 */
    { 17, 27, 21, 21, 17, 17, 17 },     { 17, 17, 17, 21, 21, 27, 17 },     /* M W */
    { 10, 10, 31, 10, 31, 10, 10 },     { 12, 18, 20, 8, 21, 18, 13 },      /* # & */
    { 0, 0, 14, 16, 16, 17, 14 },       { 0, 0, 15, 16, 14, 1, 30 },        /* c s */
    { 0, 0, 14, 17, 31, 16, 14 },       { 0, 0, 22, 25, 17, 17, 17 },       /* e n */
    { 0, 0, 17, 17, 17, 19, 13 },       { 0, 0, 17, 17, 17, 10, 4 },        /* u v */
    { 0, 0, 22, 25, 16, 16, 16 },       { 0, 0, 31, 2, 4, 8, 31 },          /* r z */
    { 8, 8, 28, 8, 8, 9, 6 },           { 0, 21, 14, 31, 14, 21, 0 },       /* t * */
    { 0, 0, 17, 17, 21, 21, 10 },       { 0, 0, 26, 21, 21, 21, 21 },       /* w m */
    { 24, 25, 2, 4, 8, 19, 3 },         { 0, 0, 0, 8, 21, 2, 0 },           /* % ~ */
    { 0, 0, 0, 0, 12, 4, 8 },           { 4, 0, 12, 4, 4, 4, 14 },          /* , i */
    { 14, 17, 23, 21, 23, 16, 15 },     { 30, 17, 17, 30, 17, 17, 30 },     /* @ B */
};
enum { LETTERS = sizeof(k_letters) / sizeof(k_letters[0]) };

/* How much of each sixth of its place a letter fills. The fullest counts as white, or the picture would only use half of them. */
static void letters_text(char *out, size_t size) {
    float part[LETTERS][2][3] = { { { 0 } } }, most = 0;
    size_t n = 0;
    int i, x, y, side, k;
    for (i = 0; i < LETTERS; i++) {
        float sum = 0;
        for (y = 0; y < 7; y++) for (x = 0; x < 5; x++) if (k_letters[i][y] >> (4 - x) & 1) {
            for (k = 0; k < 3; k++) {       /* 8 rows on 3 parts, 6 columns on 2 */
                float a = (float)k * 8 / 3, b = a + 8.0f / 3, low = a > y ? a : y, high = b < y + 1 ? b : y + 1;
                if (high > low) part[i][x / 3][k] += (high - low) / 8;
            }
            sum += 1;
        }
        if (sum / 48 > most) most = sum / 48;
    }
#define ADD(...) (n += n < size ? (size_t)snprintf(out + n, size - n, __VA_ARGS__) : 0)
    ADD("const int GLYPHS = %d;\nconst uvec2 kBits[GLYPHS] = uvec2[GLYPHS](", LETTERS);
    for (i = 0; i < LETTERS; i++) {
        unsigned bits[2] = { 0, 0 };
        for (y = 0; y < 7; y++) for (x = 0; x < 5; x++) if (k_letters[i][y] >> (4 - x) & 1) bits[y / 4] |= 1u << (y % 4 * 5 + x);
        ADD("%suvec2(%uu, %uu)", i ? ", " : "", bits[0], bits[1]);
    }
    for (side = 0; side < 2; side++) {
        ADD(");\nconst vec3 %s[GLYPHS] = vec3[GLYPHS](", side ? "kRight" : "kLeft");
        for (i = 0; i < LETTERS; i++) {
            ADD("%svec3(", i ? ", " : "");
            for (k = 0; k < 3; k++) {       /* thousandths: "%f" writes a comma in some languages */
                int much = (int)(part[i][side][k] / most * 1000 + 0.5f);
                ADD("%s%d.0 / 1000.0", k ? ", " : "", much);
            }
            ADD(")");
        }
    }
    ADD(");\n");
#undef ADD
    if (n >= size) port_log("filters: the letters do not fit");
}

/* ---- the picture --------------------------------------------------------------- */
static struct { GLuint program; int tried, game; } s_made[FILTERS];

static int wanted(void) {
    static int asked, forced = -1;
    if (port_psx_effects()) return 0;
    if (!asked) {
        const char *e = getenv("PORT_FILTER");
        asked = 1;
        if (e) forced = atoi(e);
        if (forced >= FILTERS) forced = 0;
    }
    return forced >= 0 ? forced : evil_test_plain() ? 0 : s_filter;
}

static GLuint program(int f) {
    if (!s_made[f].tried) {
        static char text[24000];
        size_t n = (size_t)snprintf(text, sizeof(text), "%s%s", k_common, k_filters[f].letters == LETTERS_GREEN ? "#define GREEN\n" : "");
        s_made[f].tried = 1;
        if (k_filters[f].letters) {
            static char pixel[2000];
            letters_text(text + n, sizeof(text) - n);
            n = strlen(text);
            n += (size_t)snprintf(text + n, sizeof(text) - n, "%s", k_letters_vertex);
            snprintf(pixel, sizeof(pixel), "#version 130\n%s", k_letters_pixel);
            if (n < sizeof(text) && pglUniform4f) s_made[f].program = gpu_program(text, pixel);
        } else {
            n += (size_t)snprintf(text + n, sizeof(text) - n, "%s%s", k_pixel, k_filters[f].look);
            if (n < sizeof(text) && pglUniform4f) s_made[f].program = gpu_program(k_vertex, text);
        }
        if (s_made[f].program) {
            glUseProgram(s_made[f].program);
            glUniform1i(glGetUniformLocation(s_made[f].program, "uPicture"), 0);
            s_made[f].game = glGetUniformLocation(s_made[f].program, "uGame");
        } else {
            evil_tell("THIS COMPUTER CANNOT SHOW THE FILTER %s", k_filters[f].name);
        }
    }
    return s_made[f].program;
}

/* One square for each letter: which one it is, and which corner. */
static void letters_draw(int gameW, int gameH) {
    static short *points;
    static int across, down;
    int w = (gameW + LETTER_W - 1) / LETTER_W, h = (gameH + LETTER_H - 1) / LETTER_H, x, y, i;
    if (w != across || h != down) {
        short *p = (short *)realloc(points, (size_t)w * h * 16 * sizeof(short));
        if (!p) return;
        points = p;
        across = w;
        down = h;
        for (y = 0; y < h; y++) for (x = 0; x < w; x++) for (i = 0; i < 4; i++) {
            *p++ = (short)x;
            *p++ = (short)y;
            *p++ = i == 1 || i == 2;
            *p++ = i >= 2;
        }
    }
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(4, GL_SHORT, 0, points);
    glDrawArrays(GL_QUADS, 0, w * h * 4);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static int finish(const PortPicture *p) {
    int f = wanted();
    if (!f || !program(f)) return 0;
    glUseProgram(s_made[f].program);
    glUniform4f(s_made[f].game, (float)p->gameW, (float)p->gameH, (float)p->shownH / (float)p->gameH, (float)(s_steps % 7200));
    glBindTexture(GL_TEXTURE_2D, p->texture);
    glDisable(GL_BLEND);
    if (k_filters[f].letters) {
        letters_draw(p->gameW, p->gameH);
    } else {
        glBegin(GL_TRIANGLE_STRIP);
        glVertex2f(-1, -1);
        glVertex2f(1, -1);
        glVertex2f(-1, 1);
        glVertex2f(1, 1);
        glEnd();
    }
    glEnable(GL_BLEND);
    glUseProgram(0);
    return 1;
}

/* ---- the setting ---------------------------------------------------------------- */
static void frame(void) { s_steps++; }
static void init(void) { g_portHooks.finish = finish; }
static int key(int sym) {
    if (sym != SDLK_F2) return 0;
    if (port_psx_effects()) { evil_tell("PSX EFFECTS IS ON"); return 1; }
    s_filter = (s_filter + 1) % FILTERS;
    evil_tell("FILTER: %s", k_filters[s_filter].name);
    host_options_changed();
    return 1;
}
static void name_text(char *out, unsigned size) { snprintf(out, size, "%s", k_filters[s_filter].name); }
static void hint_text(char *out, unsigned size) { snprintf(out, size, "%s", k_filters[s_filter].hint); }

static const PortSetting k_settings[] = {
    { "filter", &s_filter, 0, FILTERS - 1, "another look for the whole picture (F2 while playing): 1 = true colour, 2 = vivid, 3 = old TV, "
      "4 = silent film, 5 = ASCII, 6 = terminal, 7 = pocket, 8 = comic, 9 = pencil",
      SETTING_PICTURE, "FILTER", "ANOTHER LOOK FOR THE WHOLE PICTURE", "F2", .text = name_text, .describe = hint_text, .psxText = "OFF", .looks = 1 },
};
const EvilMod evil_filters = { .name = "filters", .settings = k_settings, .settingCount = 1, .init = init, .key = key, .frame = frame };
