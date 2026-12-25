/* tell.c  --  a line of text over the picture, see include/disc_assets.h. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "disc_assets.h"
#include "evil.h"
#include "game_files.h"
#include "port_hal.h"
#include "port_runtime.h"

#if defined(PORT_HAVE_SDL2)
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>

enum { TIME = 8000, WIDE = 6, HIGH = 10 };
static char s_text[240];
static Uint32 s_until;

/* How many letters the first line has: up to a blank, if there is one. */
static int line_of(const char *text, int across) {
    int n = (int)strlen(text), i;
    if (n <= across) return n;
    for (i = across; i > 0; i--) if (text[i] == ' ') return i;
    return across;
}

void evil_tell_draw(void) {
    int w, h, unit, across, x, y, i, j, n, lines = 0;
    const char *p;
    if (!s_until || SDL_TICKS_PASSED(SDL_GetTicks(), s_until) || !port_gpu_direct_begin(&w, &h)) return;
    unit = h / 240 > 0 ? h / 240 : 1;
    across = w / unit / WIDE - 4;
    if (across < 10) across = 10;
    for (p = s_text; *p; p += n, p += *p == ' ', lines++) n = line_of(p, across);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0, 0, 0, 0.7f);
    glRecti(0, h - (lines + 1) * HIGH * unit, w, h);
    glColor4f(1, 0.94f, 0.82f, 1);
    for (p = s_text, y = 0; *p; p += n, p += *p == ' ', y++) for (n = line_of(p, across), x = 0; x < n; x++) {
        const unsigned char *rows = port_plain_letter((unsigned char)(p[x] >= 'a' && p[x] <= 'z' ? p[x] - 32 : p[x]));
        int left = (2 + x) * WIDE * unit, top = h - (lines * HIGH + HIGH / 2 - y * HIGH) * unit;
        for (j = 0; j < 8; j++) for (i = 0; i < WIDE; i++) {
            if (rows[j] >> (6 - i) & 1) glRecti(left + i * unit, top + j * unit, left + (i + 1) * unit, top + (j + 1) * unit);
        }
    }
    port_gpu_direct_end();
}
#else
void evil_tell_draw(void) { }
#endif

void evil_tell(const char *format, ...) {
    char text[240];
    va_list list;
    va_start(list, format);
    vsnprintf(text, sizeof(text), format, list);
    va_end(list);
    port_log("%s", text);
#if defined(PORT_HAVE_SDL2)
    if (host_options_scripted() && !getenv("PORT_TELL")) return;       /* tests compare pictures */
    memcpy(s_text, text, sizeof(s_text));
    s_until = SDL_GetTicks() + TIME;
    if (!s_until) s_until = 1;
#endif
}
