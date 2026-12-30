/* shroud.c -- Monk Rushmore: large clouds that drift past the mountain of skulls, and a lid of them over the sky.
 * The wind that carries the sea of clouds (lake.c) also carries these: a gust hurries them along, and makes them lean. They go by at several
 * depths, some behind the mountain and some before it, which is a layer of its own. Where it pushes the wind up they swell. */
#include "budget.h"
#include "air.h"
#include "clouds.h"

extern void AddPrim(void *ot, void *p);
#define WIND \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    AIR_NOISE \
    "vec2 wind() { return texture2D(uFlow, vec2(gl_TexCoord[0].z, 0.125)).xy; }\n" \
    "vec3 shade() { return texture2D(uFlow, vec2(0.5 / 32.0, 0.875)).rgb; }\n"
/* The place is counted from the left and the top of the mountain, which is 224 wide and 80 high; its skulls are at 60, 20.
 * uSize.x: how far the camera has gone, and 1; uSize.y: 2 = there is a mountain. */
#define SHROUD(way) \
    WIND SWIRL \
    "uniform vec4 uSize;\n" \
    "const float WAY = " way ";\n"                                        /* 1 = before it, -1 = behind it */ \
    "vec4 all = vec4(0.0);\n" \
    "vec2 air;\n" \
    /* One cloud to each `wide` pixels: seven balls under a dome, `high` at most, on a flat base. haze: so much air is before it. */ \
    "void heap(vec2 p, float base, float high, float wide, float fast, float along, float seed, float haze) {\n" \
    "  float up = base - p.y;\n" \
    "  if (up > high * 2.0 || up < -high * 0.30) return;\n" \
    "  float x = p.x + (uSize.x - 1.0) * along + air.x * fast + seed * 77.0, id = floor(x / wide), t = uLight.w;\n" \
    "  float a = hash(vec2(id, seed)), b = hash(vec2(id + 40.0, seed + 3.0));\n" \
    "  if (a < 0.14) return;\n" \
    "  float off = x - (id + 0.5) * wide, from = (p.x - off - 90.0) / 170.0;\n"              /* where its middle is, from that of the mountain */ \
    "  float swell = exp(-from * from) * (uSize.y - 1.0);\n" \
    "  high *= (0.62 + 0.42 * b) * (1.0 + (0.18 - 0.12 * WAY) * swell);\n" \
    "  up -= high * 0.12 * swell;\n" \
    "  if (up > high * 1.35) return;\n" \
    "  vec2 q = vec2(off, up) / high * 2.6 + vec2(a, b) * 40.0;\n" \
    "  vec2 slow = vec2(cloud(q * 0.55 + vec2(0.0, t * 0.05)), cloud(q * 0.55 + vec2(5.2, -t * 0.045))) - 0.5;\n" \
    "  vec3 fold = swirl(q * 0.85, t);\n" \
    "  vec2 curl = fold.yz;\n" \
    "  vec2 at = vec2(off + 0.22 * air.y * max(up, 0.0), up) + high * (0.22 * slow + 0.14 * curl);\n" \
    "  float half_ = min(wide * 0.5 - high * 0.62, high * 1.15), sum = 0.0;\n" \
    "  vec3 n = vec3(0.0);\n" \
    "  for (int k = 0; k < 7; k++) {\n" \
    "    float u = float(k) / 3.0 - 1.0, h = hash(vec2(id * 7.0 + float(k), seed + 9.0));\n" \
    "    float r = high * (0.25 + 0.15 * h) * (1.0 - 0.35 * u * u), top = high * (1.0 - 0.80 * u * u) * (0.62 + 0.38 * h);\n" \
    "    vec2 d = (at - vec2(u * half_ + high * 0.16 * (h - 0.5), max(top - r, r * 0.5) + high * 0.02 * sin(t * 0.8 + h * 6.3))) / r;\n" \
    "    if (d.y < 0.0) d.y *= 0.34;\n" \
    "    float z = max(1.5 - dot(d, d), 0.0) / 1.5, w = z * z * z;\n" \
    "    sum += w;\n" \
    "    n += w * vec3(d, sqrt(z));\n" \
    "  }\n" \
    "  float body = sum + 0.22 * (fold.x - 0.5) * smoothstep(0.0, 0.10, sum), flat_ = smoothstep(-0.14, 0.14, at.y / high + 0.25 * curl.y);\n" \
    "  float cover = smoothstep(0.02, 0.24, body) * flat_;\n" \
    "  cover *= smoothstep(0.5, 0.47, abs(off) / wide);\n"                    /* it has to end before the next one begins */ \
    "  if (cover <= 0.0) return;\n" \
    "  n = normalize(n / max(sum, 0.001) + vec3(0.75 * curl, 0.22));\n" \
    "  float light = smoothstep(-0.30, 1.0, dot(n, vec3(-0.40, 0.82, 0.40))) * (0.52 + 0.95 * fold.x);\n" \
    "  light *= 0.28 + 0.72 * smoothstep(0.0, 0.72, at.y / high);\n"         /* its belly is in its own shadow */ \
    "  all = mix(all, vec4(shade() + uLight.rgb * mix(light, 0.20, haze), 1.0), cover * (0.97 - 0.25 * haze));\n" \
    "}\n" \
    "void main() {\n" \
    "  vec2 p = gl_TexCoord[0].xy;\n" \
    "  air = wind();\n" \
    "  if (WAY < 0.0) {\n" \
    "    heap(p, 44.0, 76.0, 420.0, 5.0, -0.012, 21.0, 0.58);\n" \
    "    heap(p, 48.0, 58.0, 310.0, 9.0, -0.005, 4.0, 0.34);\n" \
    "  } else {\n" \
    "    if (uSize.y > 1.5) {\n"                                             /* rows of them up to the mountain, the smaller the further away */ \
    "      heap(p, 48.0, 23.0, 104.0, 6.0, 0.004, 51.0, 0.50);\n" \
    "      heap(p, 54.0, 29.0, 132.0, 10.0, 0.012, 13.0, 0.37);\n" \
    "      heap(p, 61.0, 35.0, 166.0, 15.0, 0.024, 91.0, 0.25);\n" \
    "    }\n" \
    "    heap(p, 69.0, 42.0, 215.0, 21.0, 0.040, 71.0, 0.13);\n" \
    "    heap(p, 79.0, 50.0, 290.0, 28.0, 0.060, 33.0, 0.03);\n" \
    "  }\n" \
    "  gl_FragColor = all;\n" \
    "}\n"

/* Dark clouds, whose lower edges catch the light. The painted sky ends at 0, and above that there was one flat colour. */
static const char k_lid[] =
    WIND
    "void main() {\n"
    "  vec2 air = wind();\n"
    "  float x = gl_TexCoord[0].x, y = gl_TexCoord[0].y, t = uLight.w;\n"
    "  vec4 all = vec4(0.0);\n"
    "  for (int i = 0; i < 3; i++) {\n"                                    /* the lowest hangs furthest away */
    "    float n = float(i), size = 34.0 + 16.0 * n, a = x + air.x * (5.0 + 8.0 * n) + 170.0 * n;\n"
    "    vec2 q = vec2(a, y * 1.7) / size + n * 9.0;\n"
    "    vec2 curl = vec2(cloud(q * 1.1 + vec2(0.0, t * 0.05)), cloud(q * 1.1 + vec2(5.2, -t * 0.05))) - 0.5;\n"
    "    float puff = 0.6 * cloud(q * 1.3 + 1.3 * curl) + 0.4 * cloud(q * 3.1 + 1.6 * curl);\n"
    "    float edge = 20.0 - 17.0 * n + 26.0 * (cloud(vec2(a / (size * 2.6), n * 4.0 + 1.0)) - 0.5) + (15.0 + 7.0 * air.y) * (puff - 0.5);\n"
    "    float up = edge - y, cover = smoothstep(0.0, 3.5 + 1.5 * n, up);\n"
    "    if (cover <= 0.0) continue;\n"
    "    float rim = exp(-up / 3.2) * (0.35 + 0.9 * puff), body = 0.24 * puff * exp(-up / 20.0);\n"
    "    all = mix(all, vec4(shade() * (0.42 + 0.35 * puff) * (1.0 - 0.18 * n) + uLight.rgb * (rim * (0.70 - 0.16 * n) + body), 1.0), cover * (0.90 + 0.05 * n));\n"
    "  }\n"
    "  gl_FragColor = all;\n"
    "}\n";

static void sheet(LightPacket *p, LightProgram *shader, const VapourLake *sea, int x, int y, int camX, unsigned time, int buffer) {
    const SurfaceTable *before;
    SurfaceTable *wind = lake_breeze(sea, time, camX, &before);
    air_sheet(p, shader, wind, -x, -y, time);
    p->covers = 1;
    p->r = sea->r / 100.0f;
    p->g = sea->g / 100.0f;
    p->b = sea->b / 100.0f;
    p->pace = air_pace(time, buffer);
    p->before = p->pace > 0 ? before : 0;
}
void vapour_lid(const VapourLake *sea, int y, int camX, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shader = { .fragment = k_lid, .name = "lid" };
    static LightPacket packets[2];
    LightPacket *p = &packets[buffer];
    sheet(p, &shader, sea, 0, y, camX, time, buffer);
    p->only = (SheetBox){ -4096, -4096, 4096, y + 48 };
    AddPrim(ot, p);
}
void vapour_shroud(const VapourLake *sea, int front, int alone, int x, int y, int camX, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[2] = { { .fragment = SHROUD("-1.0"), .name = "shroud" }, { .fragment = SHROUD("1.0"), .name = "shroud" } };
    static LightPacket packets[2][2];
    LightPacket *p = &packets[buffer][front];
    sheet(p, &shaders[front], sea, x, y, camX, time, buffer);
    p->grow = camX + 1;
    p->much = alone ? 1 : 2;
    p->only = (SheetBox){ -4096, y - (front ? alone ? 20 : 36 : 112), 4096, y + (front ? 86 : 72) };
    AddPrim(ot, p);
}
