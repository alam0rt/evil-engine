/* woods.c  --  Ynt Weeds: what lifts Klaymen up there, and its rain. The mist between the trees is in lake.c. */
#include <string.h>

#include "air.h"
#include "surface.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

static void send(LightPacket *p, LightProgram *shader, SurfaceTable *flow, float x, float y, unsigned time, void *ot) {
    SetLightField(p);
    p->soft = 1;
    p->covers = 1;
    p->shader = shader;
    p->flow = flow;
    p->cell = 1024.0f / flow->w;
    p->offX = p->offY = -0.5f;
    p->x = x;
    p->y = y;
    p->time = time * 0.02f;
    AddPrim(ot, p);
}

/* Air that goes up, as high as the level, with mist in it: three strands that wind round each other. They stand where
 * they always stood, as Klaymen has to find them. gl_TexCoord[0].xy is the place in the level; uFlow where each is. */
static const char k_lifts[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    AIR_NOISE
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  float t = uLight.w, light = 0.0, cover = 0.0;\n"
    "  for (int i = 0; i < 8; i++) {\n"
    "    float x = texture2D(uFlow, vec2((float(i) + 0.5) / 8.0, 0.5)).x, dx = at.x - x;\n"
    "    if (x < -9000.0 || abs(dx) > 60.0) continue;\n"
    "    float y = at.y + t * 62.0, own = float(i) * 5.3;\n"                    /* it all goes up */
    "    vec2 p = vec2(dx / 13.0 + own, y / 34.0);\n"
    "    vec2 curl = vec2(cloud(p), cloud(p + vec2(5.2, t * 0.3))) - 0.5;\n"
    "    float d = dx + 9.0 * curl.x + 3.0 * sin(y / 61.0 + own), a = y / 25.0 + own;\n"
    "    float puff = 0.6 * cloud(p * vec2(1.3, 1.1) + 1.5 * curl) + 0.4 * cloud(p * vec2(3.0, 2.3) + 1.5 * curl);\n"
    "    float d1 = (d - 9.0 * sin(a)) / 6.0, d2 = (d - 9.0 * sin(a + 2.1)) / 5.0, d3 = (d - 9.0 * sin(a + 4.2)) / 4.0;\n"
    "    float strands = exp(-d1 * d1) * (0.75 + 0.35 * cos(a)) + 0.8 * exp(-d2 * d2) * (0.75 + 0.35 * cos(a + 2.1)) + 0.7 * exp(-d3 * d3) * (0.75 + 0.35 * cos(a + 4.2));\n"
    "    float body = exp(-d * d / 330.0);\n"
    "    cover = max(cover, clamp(0.40 * body + 0.62 * strands * smoothstep(0.10, 0.60, puff), 0.0, 0.85));\n"
    "    light = max(light, 0.42 * body + 0.62 * strands * (0.35 + 0.9 * puff));\n"
    "  }\n"
    "  gl_FragColor = vec4(uLight.rgb * (0.40 + 0.75 * light), 1.0) * cover;\n"
    "}\n";

void vapour_lifts(const VapourWoods *w, const short *x, int count, int camX, int camY, unsigned time, void *ot, int buffer) {
    static LightProgram shader = { .fragment = k_lifts };
    static LightPacket packets[2];
    static float cells[LIFTS * 4];
    static SurfaceTable table = { .bend = cells, .w = LIFTS, .h = 1 };
    LightPacket *p = &packets[buffer];
    int i, seen = 0;
    for (i = 0; i < LIFTS; i++) {
        float at = i < count ? x[i] : -10000;
        if (cells[i * 4] != at) table.changed = 1;
        cells[i * 4] = at;
        seen |= i < count && x[i] - camX > -700 && x[i] - camX < 1020;
    }
    if (!seen) return;
    send(p, &shader, &table, camX, camY, time, ot);
    p->level = p->down = 1;
    p->r = w->r / 255.0f;
    p->g = w->g / 255.0f;
    p->b = w->b / 255.0f;
}

/* Streaks of rain in depths, the nearer the longer, the faster and the fewer, in sheets that come with the gusts and
 * slant with them. uFlow: how the wind blows across the screen. */
#define RAIN(from, to, much) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, cam = gl_TexCoord[0].x - sx;\n" \
    "  float sum = 0.0, t = uLight.w, y = gl_TexCoord[0].y, gust = texture2D(uFlow, vec2(0.5)).x;\n" \
    "  float slant = 0.30 + 0.22 * gust;\n" \
    "  for (int i = " from "; i < " to "; i++) {\n" \
    "    float s = float(i) / 4.0, wide = 3.5 + 9.0 * s * s, tall = 34.0 + 120.0 * s, fast = 300.0 + 620.0 * s;\n" \
    "    float x = sx + slant * (y - 120.0) + cam * (0.10 + 1.2 * s * s) + 9000.0 + 311.0 * s;\n" \
    "    float sheet = smoothstep(0.25, 0.75, cloud(vec2(x / (120.0 + 260.0 * s) + t * (0.25 + 0.5 * s), y / 420.0 - t * 0.7 + s * 9.0)));\n" \
    "    float lane = floor(x / wide), off = abs(x - (lane + 0.5) * wide), own = hash(vec2(lane, s * 40.0 + 1.0));\n" \
    "    float v = (y - t * fast * (0.85 + 0.3 * own)) / tall + own * 31.0, n = floor(v), f = v - n;\n" \
    "    float drop = step(0.42, hash(vec2(lane + 3.0, n))) * smoothstep(0.0, 0.8, f) * smoothstep(1.0, 0.92, f);\n" \
    "    sum += drop * (1.0 - smoothstep(0.35 + 0.5 * s, 0.95 + 0.8 * s, off)) * (0.35 + 0.65 * sheet) * (0.55 + 0.35 * s) + 0.10 * sheet;\n" \
    "  }\n" \
    "  gl_FragColor = vec4(uLight.rgb, 1.0) * clamp(sum * " much ", 0.0, 0.6);\n" \
    "}\n"

void vapour_rain(int near, int camX, unsigned time, void *ot, int buffer) {
    static LightProgram shaders[2] = { { .fragment = RAIN("0", "3", "0.30") }, { .fragment = RAIN("3", "5", "0.24") } };
    static LightPacket packets[2][2];
    static float cells[2][4 * 4 * 4];
    static SurfaceTable tables[2];
    LightPacket *p = &packets[buffer][near];
    SurfaceTable *table = &tables[buffer];
    float gust = -air_wind(time * 0.02f, 160) - 0.32f;
    int i;
    for (i = 0; i < 4 * 4 * 4; i++) cells[buffer][i] = gust > 0 ? gust / 0.5f : 0;
    *table = (SurfaceTable){ .bend = cells[buffer], .w = 4, .h = 4, .changed = 1 };
    send(p, &shaders[near], table, camX, 0, time, ot);
    p->r = 0.62f;
    p->g = 0.66f;
    p->b = 0.56f;
}
