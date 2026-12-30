/* loading.c -- while something is built before a level begins: the game's own loading picture of that level, and in the pen of its
 * pages what is being done. See port_loading in title.h. */
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "host_options.h"
#include "native_art.h"
#include "port_runtime.h"
#include "title.h"
#include "view.h"

extern void port_gpu_show_picture(const unsigned char *rgba, int w, int h);

static int width_of(const char *t) {
    int w, all = 0;
    for (; *t; t++) all += port_art_letter(toupper((unsigned char)*t), &w) ? w + 1 : 6;
    return all;
}
static void write_line(Image *to, const char *t, int x, int y) {
    for (; *t; t++) {
        int w = 0, dx, dy, pass, k;
        const unsigned char *dots = port_art_letter(toupper((unsigned char)*t), &w);
        if (!dots) { x += 6; continue; }
        for (pass = 0; pass < 2; pass++) for (dy = 0; dy < TITLE_LETTER_H; dy++) for (dx = 0; dx < w; dx++) {    /* its shadow first */
            int px = x + dx + !pass, py = y + dy + !pass, ink = dots[dy * w + dx];
            unsigned char *c;
            if (!inside(to, px, py)) continue;
            c = at(to, px, py);
            for (k = 0; k < 3; k++) c[k] = (unsigned char)(c[k] + ((pass ? 235 - k * 25 : 0) - c[k]) * ink / 255);
        }
        x += w + 1;
    }
}
void port_loading(int level, const char *what, int done, int all) {
    static Image picture;
    static int of = -1;
    Image now;
    int x, y, k;
    if (host_options_scripted() && !getenv("PORT_TEST_LOADING")) return;       /* a test counts its pictures */
    if (of != level) {
        art_drop_image(&picture);
        picture = art_loading_picture(level);
        of = level;
    }
    now = art_new_image(320, 256);
    if (!now.px) return;
    if (picture.px && picture.w == now.w && picture.h == now.h) memcpy(now.px, picture.px, (size_t)(now.w * now.h * 4));
    for (y = 214; y < now.h; y++) for (x = 0; x < now.w; x++) for (k = 0; k < 3; k++) at(&now, x, y)[k] = (unsigned char)(at(&now, x, y)[k] * (y < 222 ? 222 - y + 3 : 3) / 11);
    write_line(&now, what, (now.w - width_of(what)) / 2, 220);
    for (y = 246; y < 248; y++) for (x = 60; x < 260; x++) for (k = 0; k < 3; k++) at(&now, x, y)[k] = (unsigned char)((x - 60) * all < done * 200 ? 235 - k * 45 : 50);
    k = g_viewMargin;
    y = g_viewMarginY;
    port_gpu_show_picture(now.px, now.w, now.h);
    g_viewMargin = k;                       /* what comes next has them again */
    g_viewMarginY = y;
    art_drop_image(&now);
}
