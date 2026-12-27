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
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, y = gl_TexCoord[0].y, cam = gl_TexCoord[0].x - sx, t = uLight.w * 0.5;\n" \
    "  float sum = 0.0;\n" \
    "  for (int i = 0; i < 3; i++) {\n" \
    "    float s = (STRIP + (float(i) + 0.5) / 3.0) / 4.0;\n"                /* 0 = far, 1 = near */ \
    "    float base = 162.0 + 66.0 * s, high = 12.0 + 40.0 * s;\n" \
    "    float up = (base - y) / high;\n"                                    /* 0 = on the water */ \
    "    if (up > 1.0 || up < -0.4) continue;\n" \
    "    float near = pow((base - 148.0) / 68.0, 1.25) * 0.5;\n"             /* as fast as the strips were */ \
    "    vec2 p = vec2((sx + cam * near) / (55.0 + 300.0 * near) + 17.3 * s, up * 1.1 + 40.0 * s);\n" \
    "    p.x += t * 0.03;\n" \
    "    vec2 q = p + 0.55 * vec2(cloud(p * 1.6 + vec2(t * 0.09, -t * 0.16)), cloud(p * 1.6 + vec2(7.7, -t * 0.13)));\n" \
    "    float puff = 0.55 * cloud(q * vec2(1.0, 1.5)) + 0.30 * cloud(q * vec2(2.4, 3.2) + 3.1) + 0.15 * cloud(q * vec2(5.5, 6.0));\n" \
    "    float bank = cloud(vec2(p.x * 0.31 + 9.0 * s, t * 0.05));\n"        /* here more of it, there less */ \
    "    float lies = smoothstep(-0.4, 0.12, up) * pow(max(1.0 - up, 0.0), 1.8);\n" \
    "    sum += lies * smoothstep(0.47 + 0.16 * up, 0.98, puff + 0.42 * (bank - 0.42)) * (0.6 + 0.4 * s);\n" \
    "  }\n" \
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-0.75 * sum)), 1.0);\n" \
    "}\n"

int lake_on = 1;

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

/* A tendril: mist turns in a whirl on the water, is drawn together, and goes up in three strands that wind
 * round each other. The higher, the wider, the slower to be seen, and the further it leans.
 * gl_TexCoord[0].zw is the place in the picture; uFlow has one in each cell: x, how wide, a number of its own, its foot. */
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
    "  float t = uLight.w, sum = 0.0;\n"
    "  for (int i = 0; i < 6; i++) {\n"
    "    vec4 c = texture2D(uFlow, vec2((float(i) + 0.5) / 8.0, 0.5));\n"
    "    float w = c.y, dx = sx - c.x, up = c.w - y;\n"
    "    if (w < 1.0 || abs(dx) > w * 7.0 || up < -w) continue;\n"
    "    float high = 110.0 + 5.0 * w, n = max(up, 0.0) / high;\n"
    /* the whirl on the water, seen from the side: flat */
    "    vec2 flat_ = vec2(dx / (w * 2.6), up / (w * 0.60));\n"
    "    float r = length(flat_);\n"
    "    if (r < 1.6) {\n"
    "      float turn = atan(flat_.y, flat_.x) * 2.0 + 6.5 * sqrt(r) + t * 0.55 + c.z;\n"
    "      float arm = 0.5 + 0.5 * sin(turn + 2.2 * cloud(flat_ * 2.3 + c.z));\n"
    "      sum += exp(-2.2 * r * r) * (0.16 + 0.62 * arm * arm);\n"
    "    }\n"
    "    if (n < 1.0) {\n"
    "      float lean = high * pow(n, 1.35) * (0.17 * sin(n * 3.6 - t * 0.21 + c.z) + 0.34 * (cloud(vec2(n * 1.9 - t * 0.10, c.z)) - 0.5));\n"
    "      float x = dx - lean;\n"
    "      vec2 p = vec2(x / w, (up - t * 5.0) / w);\n"                                       /* slowly up */
    "      vec2 curl = vec2(cloud(p * 0.9 + c.z), cloud(p * 0.9 + vec2(c.z, 7.7))) - 0.5;\n"
    "      curl += 0.45 * (vec2(cloud(p * 2.1 + curl), cloud(p * 2.1 + vec2(3.3, 1.2) + curl)) - 0.5);\n"
    "      x += w * curl.x * (0.25 + 1.2 * n);\n"
    "      float round_ = w * (0.95 * exp(-n * 11.0) + 0.24 + 0.95 * n);\n"
    "      float puff = 0.6 * cloud(p * 0.8 + 1.3 * curl) + 0.4 * cloud(p * 1.9 + 1.3 * curl);\n"
    "      float strands = 0.0;\n"
    "      for (int j = 0; j < 3; j++) {\n"
    "        float a = float(j) * 2.094 + n * (8.0 + 1.5 * sin(c.z)) - t * 0.42 + c.z * 1.7;\n"
    "        float thin = w * (0.15 + 0.36 * n) * (0.8 + 0.5 * cloud(vec2(n * 5.0 - t * 0.12, c.z + float(j) * 3.0)));\n"
    "        float d = (x - round_ * sin(a)) / thin;\n"
    "        strands += exp(-d * d) * (0.62 + 0.38 * cos(a));\n"                               /* in front brighter than behind */
    "      }\n"
    "      float inside = x / (round_ * 1.25);\n"
    "      float veil = exp(-inside * inside * 1.4) * 0.30;\n"
    "      float fades = pow(1.0 - n, 0.9) * smoothstep(-0.01, 0.05, n);\n"
    "      sum += fades * (strands * (0.25 + 0.75 * smoothstep(0.22, 0.72, puff)) * 0.90 + veil * (0.4 + puff));\n"
    "    }\n"
    "  }\n"
    "  vec3 colour = vec3(0.50, 0.88, 0.87) * (1.0 - exp(-0.85 * sum));\n"
    "  gl_FragColor = vec4(uLight.rgb * colour, 1.0);\n"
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
        c[2] = steam->seed[x] / 10.0f;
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
    p->y = 0;
    p->time = time * 0.02f;
    p->r = steam->r / 256.0f;
    p->g = steam->g / 256.0f;
    p->b = steam->b / 256.0f;
    AddPrim(ot, p);
}
