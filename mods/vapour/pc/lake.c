/* lake.c  --  mist that lies on a lake which goes to the horizon
 *
 * Each strip becomes three sheets that stand on the water one behind the other, seen from the
 * side. The further away, the flatter, the higher up in the picture and the slower. */
#include <stdlib.h>

#include "evil.h"
#include "lake.h"
#include "surface.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

/* gl_TexCoord[0].x is the place in the picture and how far the camera has gone; .z only the first. */
#define SHADER(strip) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ";\n" \
    "float hash(vec2 p) {\n" \
    "  vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));\n" \
    "  q += dot(q, q.yzx + 33.33);\n" \
    "  return fract((q.x+q.y)*q.z);\n" \
    "}\n" \
    "float cloud(vec2 p) {\n" \
    "  vec2 a = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n" \
    "  return mix(mix(hash(a),hash(a+vec2(1,0)),f.x),\n" \
    "             mix(hash(a+vec2(0,1)),hash(a+vec2(1)),f.x),f.y);\n" \
    "}\n" \
    "void main() {\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, y = gl_TexCoord[0].y, cam = gl_TexCoord[0].x - sx, t = uLight.w;\n" \
    "  float sum = 0.0;\n" \
    "  for (int i = 0; i < 3; i++) {\n" \
    "    float s = (STRIP + (float(i) + 0.5) / 3.0) / 4.0;\n"                /* 0 = far, 1 = near */ \
    "    float base = 162.0 + 66.0 * s, high = 12.0 + 40.0 * s;\n" \
    "    float up = (base - y) / high;\n"                                    /* 0 = on the water */ \
    "    if (up > 1.0 || up < -0.4) continue;\n" \
    "    float near = pow((base - 148.0) / 68.0, 1.25) * 0.5;\n"             /* as fast as the strips were */ \
    "    vec2 p = vec2((sx + cam * near) / (34.0 + 190.0 * near) + 17.3 * s, up * 1.1 + 40.0 * s);\n" \
    "    p.x += t * 0.10;\n" \
    "    vec2 q = p + 0.55 * vec2(cloud(p * 1.6 + vec2(t * 0.09, -t * 0.16)), cloud(p * 1.6 + vec2(7.7, -t * 0.13)));\n" \
    "    float puff = 0.55 * cloud(q * vec2(1.0, 1.5)) + 0.30 * cloud(q * vec2(2.4, 3.2) + 3.1) + 0.15 * cloud(q * vec2(5.5, 6.0));\n" \
    "    float bank = cloud(vec2(p.x * 0.31 + 9.0 * s, t * 0.05));\n"        /* here more of it, there less */ \
    "    float lies = smoothstep(-0.4, 0.12, up) * pow(max(1.0 - up, 0.0), 1.8);\n" \
    "    sum += lies * smoothstep(0.47 + 0.16 * up, 0.98, puff + 0.42 * (bank - 0.42)) * (0.6 + 0.4 * s);\n" \
    "  }\n" \
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-1.3 * sum)), 1.0);\n" \
    "}\n"

int lake_on;

int vapour_lake_wanted(void) {
    static int forced = -2;
    if (forced == -2) {
        const char *env = getenv("PORT_LAKE");
        forced = env ? atoi(env) : -1;
    }
    return !evil_classic() && (forced >= 0 ? forced : !evil_test_plain() && lake_on);
}

void vapour_lake(const VapourLake *lake, int strip, int camX, unsigned time, void *ot, int buffer) {
    static LightProgram shaders[LAKE_STRIPS] = {
        { .fragment = SHADER("0.0") }, { .fragment = SHADER("1.0") }, { .fragment = SHADER("2.0") }, { .fragment = SHADER("3.0") } };
    static LightPacket packets[2][LAKE_STRIPS];
    static float still[4 * 4 * 4];
    static SurfaceTable air = { .bend = still, .w = 4, .h = 4 };
    LightPacket *p = &packets[buffer][strip];
    SetLightField(p);
    p->shader = &shaders[strip];
    p->flow = &air;
    p->cell = 1024.0f / air.w;          /* so that .z goes over 1024 pixels */
    p->offX = p->offY = -0.5f;
    p->x = camX;
    p->y = -lake->down;
    p->time = time * 0.02f;
    p->r = lake->r / 100.0f;
    p->g = lake->g / 100.0f;
    p->b = lake->b / 100.0f;
    AddPrim(ot, p);
}

/* A column that rises, wanders and frays. gl_TexCoord[0].y is how high in the steam, .z the
 * place in the picture; uFlow has one column in each cell: x, half its width, a number of its own, its foot. */
static const char k_steam[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    "float hash(vec2 p) {\n"
    "  vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));\n"
    "  q += dot(q, q.yzx + 33.33);\n"
    "  return fract((q.x+q.y)*q.z);\n"
    "}\n"
    "float cloud(vec2 p) {\n"
    "  vec2 a = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n"
    "  return mix(mix(hash(a),hash(a+vec2(1,0)),f.x),\n"
    "             mix(hash(a+vec2(0,1)),hash(a+vec2(1)),f.x),f.y);\n"
    "}\n"
    "void main() {\n"
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0 + 160.0, y = (gl_TexCoord[0].w - 0.5) * 1024.0 + 120.0;\n"
    "  float t = uLight.w, up = gl_TexCoord[0].y;\n"
    "  float sum = 0.0, core = 0.0;\n"
    "  for (int i = 0; i < 6; i++) {\n"
    "    vec4 c = texture2D(uFlow, vec2((float(i) + 0.5) / 8.0, 0.5));\n"
    "    if (c.y < 1.0 || abs(sx - c.x) > c.y * 2.6) continue;\n"
    "    float v = up / c.y, above = (c.w - y) / c.y;\n"                       /* in halves of its width */
    "    float sway = (cloud(vec2(v * 0.22 + c.z, t * 0.35)) - 0.5) * 1.1 + (cloud(vec2(v * 0.8 + c.z, 3.0 + t * 0.6)) - 0.5) * 0.45;\n"
    "    float d = (sx - c.x) / c.y - sway;\n"
    "    float thick = 0.80 + 0.45 * cloud(vec2(v * 0.30 + c.z, 9.0 + t * 0.2));\n"   /* here wider, there narrower */
    "    thick *= 1.0 + 0.9 * exp(-max(above, 0.0) * 1.6);\n"                  /* it spreads on the water */
    "    float body = exp(-d * d * 2.6 / (thick * thick));\n"
    "    vec2 p = vec2(d * 1.15 + c.z, v * 0.55);\n"
    "    vec2 q = p + 0.60 * (vec2(cloud(p * 1.5 + vec2(0, t * 0.5)), cloud(p * 1.5 + vec2(5.2, t * 0.4))) - 0.5);\n"
    "    q += 0.16 * (vec2(cloud(q * 3.4 + 1.7), cloud(q * 3.4 + 8.1)) - 0.5);\n"
    "    float puff = 0.55 * cloud(q * 1.6) + 0.30 * cloud(q * 3.5 + 3.1) + 0.15 * cloud(q * 7.5);\n"
    "    float thread = 1.0 - abs(2.0 * cloud(vec2(q.x * 1.5 + 4.0, q.y * 0.75)) - 1.0);\n"       /* bright strands, as in the original */
    "    float foot = smoothstep(-0.45, 0.35, above);\n"
    "    sum += foot * body * (0.22 + 0.85 * smoothstep(0.15, 0.80, puff));\n"
    "    core += foot * body * body * pow(thread, 3.5) * (0.30 + 0.70 * puff);\n"
    "  }\n"
    "  vec3 colour = vec3(0.42, 0.80, 0.78) * sum + vec3(0.40, 0.62, 0.64) * core;\n"
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-1.25 * colour)), 1.0);\n"
    "}\n";

void vapour_steam(const VapourSteam *steam, int which, unsigned time, void *ot, int buffer) {
    enum { CELLS = 8 };
    static LightProgram shader = { .fragment = k_steam };
    static LightPacket packets[2][PLUME_LAYERS];
    static float cells[2][PLUME_LAYERS][CELLS * CELLS * 4];
    static SurfaceTable tables[2][PLUME_LAYERS];
    SurfaceTable *table = &tables[buffer][which];
    LightPacket *p = &packets[buffer][which];
    float *c = cells[buffer][which];
    int x, y;
    for (y = 0; y < CELLS; y++) for (x = 0; x < CELLS; x++, c += 4) {
        c[0] = c[1] = c[2] = c[3] = 0;
        if (x >= steam->count) continue;
        c[0] = steam->x[x];
        c[1] = steam->wide;
        c[2] = steam->seed[x];
        c[3] = steam->foot;
    }
    table->bend = cells[buffer][which];
    table->w = table->h = CELLS;
    table->changed = 1;
    SetLightField(p);
    p->shader = &shader;
    p->flow = table;
    p->cell = 1024.0f / CELLS;
    p->offX = p->offY = -0.5f;
    p->x = 0;
    p->y = steam->up;
    p->time = time * 0.02f;
    p->r = steam->r;
    p->g = steam->g;
    p->b = steam->b;
    AddPrim(ot, p);
}
