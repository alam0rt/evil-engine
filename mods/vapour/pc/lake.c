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
