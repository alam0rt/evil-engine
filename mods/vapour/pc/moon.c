/* moon.c -- the moon of Soar Head, smaller, in the sky of another level.
 * It is read from the player's disc when it is first seen. Each pixel is the mean of those it
 * stands for, and as large as all others of the game. The disc has no lower edge of it, so what is above it is there upside down; it stands behind clouds. */
#include "../../level-editor/include/stage.h"
#include "budget.h"
#include "air.h"
#include <stdlib.h>
#include <string.h>

extern void AddPrim(void *ot, void *p);
enum { LAYER = 2, LARGEST = 128 };
static float cells[LARGEST * LARGEST * 4];
static SurfaceTable table = { .bend = cells };

/* The colour of a tile's pixel, or -1 where there is none. */
static int colour_of(const Stage *s, int n, int x, int y) {
    int big = s->header.bigTiles, i;
    const unsigned char *px = stage_asset(s->tileFile, 300, 0), *which = stage_asset(s->tileFile, 301, 0), *palettes = stage_asset(s->tileFile, 400, 0);
    unsigned at;
    unsigned short c;
    if (n < 1 || n > big + s->header.smallTiles || !px || !which || !palettes) return -1;
    if (n <= big) i = px[(n - 1) * 256 + y * 16 + x];
    else i = px[big * 256 + (n - 1 - big) * 128 + y * 8 + x / 2] >> (x & 1) * 4 & 15;
    memcpy(&at, palettes + 4 + which[n - 1] * 12 + 8, 4);
    memcpy(&c, palettes + at + i * 2, 2);
    return c ? c & 0x7FFF : -1;
}
static Stage *soar(int part) {
    StageLevel levels[32];
    int i, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, "SOAR")) return stage_open(i, part);
    return 0;
}
/* The mean of what is there. */
static void add_colour(float *sum, int c) {
    if (c < 0) return;
    sum[0] += (c & 31) / 31.0f;
    sum[1] += (c >> 5 & 31) / 31.0f;
    sum[2] += (c >> 10 & 31) / 31.0f;
    sum[3] += 1;
}
static int moon_make(int size) {
    Stage *s = soar(1);
    const StageLayer *l;
    int i, x, y, w, h, left = 0, right = 0, top = -1, *all;
    if (!s) return 0;
    if (s->layerCount <= LAYER || !s->cells[LAYER]) { stage_close(s); return 0; }
    l = &s->layers[LAYER];
    w = l->r * 16;
    h = l->b * 16;
    all = malloc((size_t)w * h * sizeof(*all));
    if (!all) { stage_close(s); return 0; }
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) all[y * w + x] = colour_of(s, s->cells[LAYER][(y / 16) * l->r + x / 16] & 0xFFF, x & 15, y & 15);
    for (y = 0; y < h; y++) {
        int a = 0, b = w - 1;
        while (a < w && all[y * w + a] < 0) a++;
        while (b > a && all[y * w + b] < 0) b--;
        if (b - a > right - left) left = a, right = b;
        if (top < 0 && b > a) top = y;
    }
    memset(cells, 0, sizeof(cells));
    for (y = 0; y < size; y++) for (x = 0; x < size; x++) {
        enum { FINE = 6 };
        float sum[4] = { 0 }, wide = (float)(right - left + 1) / size, *to = &cells[(y * size + x) * 4];
        for (i = 0; i < FINE * FINE; i++) {
            int sx = left + (int)((x + (i % FINE + 0.5f) / FINE) * wide), sy = top + (int)((y + (i / FINE + 0.5f) / FINE) * wide);
            if (sy >= h) sy = 2 * h - 1 - sy;
            add_colour(sum, sy >= 0 && sy < h && sx < w ? all[sy * w + sx] : -1);
        }
        for (i = 0; i < 4; i++) to[i] = sum[i] / (FINE * FINE);
    }
    free(all);
    stage_close(s);
    table.w = table.h = size;
    table.changed = 1;
    return right > left;
}

static const char k_moon[] =
    "#version 120\n"
    "uniform vec4 uSize;\n"
    "uniform sampler2D uFlow;\n"
    "void main() {\n"
    "  vec2 p = floor(gl_TexCoord[0].xy) + 0.5;\n"
    "  if (min(p.x, p.y) < 0.0 || max(p.x, p.y) > uSize.x) { gl_FragColor = vec4(0.0); return; }\n"
    "  vec4 c = texture2D(uFlow, p / uSize.x);\n"
    "  c = c.a < 0.5 ? vec4(0.0) : vec4(c.rgb / c.a, 1.0);\n"      /* an edge as sharp as those of the game */
    "  c.rgb = mix(c.rgb, vec3(dot(c.rgb, vec3(0.35, 0.50, 0.15))) * vec3(1.12, 1.04, 0.84), 0.85);\n"      /* pale, as there */
    "  c.rgb = 1.9 * c.rgb / (0.75 + 1.15 * c.rgb);\n"       /* bright, but its bright side is not all of one white */
    "  gl_FragColor = c;\n"
    "}\n";
/* x, y: its middle, in the picture that `sky` belongs to. */
void vapour_moon(void *sky, int x, int y, int size, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shader = { .fragment = k_moon, .name = "moon" };
    static LightPacket packets[2];
    static int made, good;
    LightPacket *p = &packets[buffer];
    if (size > LARGEST) size = LARGEST;
    if (made != size) made = size, good = moon_make(size);
    if (!good) return;
    x -= size / 2;
    y -= size / 2;
    FollowLayer(sky);
    air_sheet(p, &shader, &table, -x, -y, 0);
    FollowLayer(0);
    p->soft = 0;
    p->covers = 1;
    p->grow = size;
    p->only = (SheetBox){ x, y, x + size, y + size };
    AddPrim(ot, p);
}
