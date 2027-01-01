/* lake.c  --  mist that lies on a lake which goes to the horizon
 *
 * Each strip becomes three sheets that stand on the water one behind the other, seen from the
 * side. The further away, the flatter, the higher up in the picture and the slower. */
#include "budget.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "air.h"
#include "clouds.h"
#include "evil.h"
#include "lake.h"
#include "surface.h"
#include "view.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

/* gl_TexCoord[0].x is the place in the picture and how far the camera has gone; .z only the first. */
/* smog = 1: thicker, higher, slower, and it curls. */
#define SHADER(strip, smog) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", SMOG = " smog ";\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, y = gl_TexCoord[0].y, cam = gl_TexCoord[0].x - sx, t = uLight.w * (0.5 - 0.15 * SMOG);\n" \
    "  float sum = 0.0;\n" \
    "  for (int i = 0; i < 3; i++) {\n" \
    "    float s = (STRIP + (float(i) + 0.5) / 3.0) / 4.0;\n"                /* 0 = far, 1 = near */ \
    "    float base = 162.0 + 66.0 * s, high = 12.0 + 40.0 * s + SMOG * (22.0 + 26.0 * s);\n" \
    "    float up = (base - y) / high;\n"                                    /* 0 = on the water */ \
    "    if (up > 1.0 || up < -0.4) continue;\n" \
    "    float near = pow((base - 148.0) / 68.0, 1.25) * 0.5;\n"             /* as fast as the strips were */ \
    "    vec2 p = vec2((sx + cam * near) / (55.0 + 300.0 * near) + 17.3 * s, up * 1.1 + 40.0 * s);\n" \
    "    p.x += t * 0.03;\n" \
    "    vec2 q = p + (0.55 + 0.45 * SMOG) * vec2(cloud(p * 1.6 + vec2(t * 0.09, -t * 0.16)), cloud(p * 1.6 + vec2(7.7, -t * 0.13)));\n" \
    "    float puff = 0.55 * cloud(q * vec2(1.0, 1.5)) + 0.30 * cloud(q * vec2(2.4, 3.2) + 3.1) + 0.15 * cloud(q * vec2(5.5, 6.0));\n" \
    "    float bank = cloud(vec2(p.x * 0.31 + 9.0 * s, t * 0.05));\n"        /* here more of it, there less */ \
    "    float lies = smoothstep(-0.4, 0.12, up) * pow(max(1.0 - up, 0.0), 1.8 - 0.5 * SMOG);\n" \
    "    sum += lies * smoothstep(0.47 + 0.16 * up - 0.03 * SMOG, 0.98 - 0.10 * SMOG, puff + 0.42 * (bank - 0.42)) * (0.6 + 0.4 * s);\n" \
    "  }\n" \
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-0.75 * sum)), 1.0);\n" \
    "}\n"

/* A long roll of cloud: at x, so many pixels above its middle, `high` from there to its edge. Rounded, so light above
 * and darker below, with thicker and thinner places and round ends. It has drifted so far to the left. A gust lets it swing,
 * where the gust is now, but never as far as the next one. */
#define ROLL \
    "vec2 roll(float x, float up, float high, float wide, float seed, float t, float gone, float gust, vec2 caught) {\n" \
    "  float u = (x + gone) / wide + seed * 7.31;\n" \
    "  if (abs(up) > high * 3.2) return vec2(0.0);\n" \
    "  float there = smoothstep(0.40, 0.72, cloud(vec2(u * 0.95, seed * 9.0)) + 0.40 * caught.x) * (1.0 - caught.y);\n" \
    "  if (there <= 0.0) return vec2(0.0);\n"                              /* each of these saves what comes after it */ \
    "  up -= high * ((0.16 + 0.75 * gust) * sin(x / wide * 5.0 + t * 1.0 + seed) + 0.35 * gust * sin(x / wide * 11.0 + t * 1.8 + seed * 3.0));\n" \
    "  up -= high * 0.7 * (cloud(vec2(u * 1.7, seed)) - 0.5);\n" \
    "  if (abs(up) > high * 2.0 + 0.1) return vec2(0.0);\n" \
    "  float a = (x + gone) / high, side = up > 0.0 ? 0.0 : 5.0;\n" \
    "  float puffs = 0.60 * cloud(vec2(a * 0.22, seed * 3.0 + side + t * 0.05)) + 0.40 * cloud(vec2(a * 0.62, seed * 5.0 + side - t * 0.07));\n" \
    "  float v = up / (high * sqrt(there) * (0.62 + 0.95 * puffs) + 0.01), edge = 1.0 - smoothstep(0.50, 1.25, abs(v));\n" \
    "  if (edge <= 0.0) return vec2(0.0);\n" \
    "  float inside = 0.72 + 0.38 * cloud(vec2(a * 0.30 + v * 0.4, up / high * 1.3 + seed)) + 0.22 * cloud(vec2(a * 0.9, up / high * 2.6 + seed));\n" \
    "  return vec2(inside * (0.10 + 1.15 * smoothstep(-0.75, 0.85, v)), edge * smoothstep(0.0, 0.45, there) * (0.55 + 0.45 * smoothstep(0.62, 1.05, inside)));\n" \
    "}\n"
/* woods = 1: a wood at night. Each strip is the mist between two rows of trees: a bank on the ground, and three rolls above it. */
#define STRIPS(strip, woods) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", WOODS = " woods ", CLEAR = 1.0 - 0.62 * WOODS;\n" \
    AIR_NOISE ROLL WHIRL \
    "void main() {\n" \
    "  vec2 air = texture2D(uFlow, vec2(gl_TexCoord[0].z, 0.125)).xy;\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, y = gl_TexCoord[0].y, cam = gl_TexCoord[0].x - sx, t = uLight.w;\n" \
    "  vec4 shade4 = texture2D(uFlow, vec2(0.5 / 32.0, 0.875));\n" \
    "  vec3 shade = shade4.rgb;\n" \
    "  int squalls = shade4.a > 1.01 ? 4 : 0;\n"                            /* mostly there are none: nothing to look up */ \
    "  vec4 all = vec4(0.0);\n" \
    "  if (WOODS > 0.5) {\n" \
    "    float s = (STRIP + 0.5) / 4.0, size = 60.0 + 70.0 * s, x = sx + cam + air.x * (5.0 + 30.0 * s);\n" \
    "    float top = 0.20 + 1.25 * cloud(vec2(x / size * 0.60, STRIP * 7.0 + t * 0.05)) + 0.60 * cloud(vec2(x / size * 1.9, STRIP * 3.0 - t * 0.08));\n" \
    "    vec2 q = vec2(x, y * 1.5) / size, curl = vec2(cloud(q * 1.4 + vec2(0.0, t * 0.08)), cloud(q * 1.4 + vec2(5.2, -t * 0.06))) - 0.5;\n" \
    "    float up = -y / (size * top) + 0.35 * curl.y, puff = 0.6 * cloud(q * 1.6 + 1.2 * curl) + 0.4 * cloud(q * 3.9 + 1.2 * curl);\n" \
    "    float lies = 1.0 - smoothstep(-0.2, 1.0, up);\n" \
    "    all = vec4(shade + uLight.rgb * (0.15 + 0.85 * puff) * smoothstep(-0.8, 0.8, up), 1.0) * lies * (0.55 + 0.45 * puff) * 0.62;\n" \
    "  }\n" \
    "  for (int i = 0; i < 3; i++) {\n" \
    "    float s = (STRIP + (float(i) + 0.5) / 3.0) / 4.0;\n"               /* 0 = far, 1 = near */ \
    "    float base = 94.0 + 138.0 * pow(s, 1.32), near = 0.02 + 0.48 * pow(s, 1.5);\n" \
    "    if (WOODS > 0.5) { base = -(72.0 - 24.0 * float(i)) * (0.7 + 0.6 * s); near = 1.0; }\n" \
    "    float high = mix(base * 1.12, 235.0, WOODS);\n" \
    "    vec2 caught = vec2(0.0), up_ = vec2(0.0);\n" \
    "    for (int j = 0; j < squalls; j++) {\n" \
    "      vec4 c = texture2D(uFlow, vec2((float(j) + 0.5) / 32.0, 0.375));\n" \
    "      if (abs(c.x - STRIP * 3.0 - float(i)) > 0.4) continue;\n" \
    "      vec4 d = texture2D(uFlow, vec2((float(j) + 4.5) / 32.0, 0.375));\n" \
    "      float dx = sx - c.y, w = 12.0 + 19.0 * s, from = (dx - w * 5.0) / (w * 4.0), gap = (dx + w * 1.5) / (w * 3.2);\n" \
    "      caught = d.y * vec2(exp(-from * from), 0.95 * exp(-gap * gap));\n"     /* it feeds on the right side, and leaves a gap on the left */ \
    "      up_ = whirl(dx, base - y, high, w, (4.3 + 6.2 * s), float(j), c.w, t, c.z, d.x);\n" \
    "    }\n" \
    "    vec2 one = roll(sx + cam * near, base - y, 4.3 + 6.2 * s, 150.0 + 260.0 * s, s * 12.0 + 1.0, t, air.x * (5.0 + 30.0 * s), air.y, caught);\n" \
    "    all = mix(all, vec4(shade + uLight.rgb * (1.0 - exp(-1.5 * (0.60 + 0.70 * s) * one.x)), 1.0), one.y * (0.62 + 0.30 * s) * CLEAR);\n" \
    "    all = mix(all, vec4(shade + uLight.rgb * (1.0 - exp(-1.5 * (0.95 + 0.55 * s) * up_.x)), 1.0), up_.y * (0.66 + 0.24 * s) * (1.0 - 0.25 * WOODS));\n" \
    "  }\n" \
    "  gl_FragColor = all;\n" \
    "}\n"

/* Clouds in a sky that is many screens high: the same rolls, one in each APART pixels from the top of the strip's layer to
 * its bottom. Each strip lies before its own layer, so what stands there is between two of them. */
#define APART "124.0"
#define SKY(strip, clear) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", APART = " APART ", CLEAR = " clear ";\n" \
    "uniform vec4 uSize;\n" \
    AIR_NOISE ROLL WHIRL \
    "float bed(float n) { return (n + 0.5 + 0.34 * sin(n * 2.4 + STRIP * 1.7)) * APART * uSize.x; }\n"      /* as bed() below */ \
    "void main() {\n" \
    "  vec2 air = texture2D(uFlow, vec2(gl_TexCoord[0].z, 0.125)).xy;\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, x = gl_TexCoord[0].x, y = gl_TexCoord[0].y, t = uLight.w, s = (STRIP + 0.5) / 4.0;\n" \
    "  vec4 shade4 = texture2D(uFlow, vec2(0.5 / 32.0, 0.875));\n" \
    "  vec3 shade = shade4.rgb;\n" \
    "  int squalls = shade4.a > 1.01 ? 4 : 0;\n"                            /* mostly there are none: nothing to look up */ \
    "  float n = floor(y / (APART * uSize.x)), other = y / (APART * uSize.x) - n < 0.5 ? -1.0 : 1.0;\n" \
    "  vec4 all = vec4(0.0);\n" \
    "  for (int i = 0; i < 2; i++) {\n" \
    "    float one = n + (i == 0 ? other : 0.0), base = bed(one), own = hash(vec2(one, STRIP * 5.0 + 2.0)), high = uSize.x * (6.5 + 13.0 * s) * (0.45 + 1.25 * own * own + 0.3 * own);\n" \
    "    if (abs(base - y) > high * 3.2) continue;\n"                       /* most of the sky: roll() would say the same */ \
    "    vec2 caught = vec2(0.0);\n" \
    "    for (int j = 0; j < squalls; j++) {\n" \
    "      vec4 c = texture2D(uFlow, vec2((float(j) + 0.5) / 32.0, 0.375));\n" \
    "      if (abs(c.x - STRIP * 3.0) > 0.4) continue;\n" \
    "      vec4 d = texture2D(uFlow, vec2((float(j) + 4.5) / 32.0, 0.375));\n" \
    "      if (abs(d.z - base) > 1.0) continue;\n" \
    "      float dx = sx - c.y, w = 12.0 + 19.0 * s, from = (dx - w * 5.0) / (w * 4.0), gap = (dx + w * 1.5) / (w * 3.2);\n" \
    "      caught = d.y * vec2(exp(-from * from), 0.95 * exp(-gap * gap));\n" \
    "    }\n" \
    "    vec2 r = roll(x, base - y, high, (170.0 + 260.0 * s) * uSize.x, own * 40.0 + STRIP * 3.0, t, air.x * (5.0 + 30.0 * s), air.y, caught);\n" \
    "    all = mix(all, vec4(shade + uLight.rgb * (1.0 - exp(-1.5 * (0.75 + 0.55 * s) * r.x)), 1.0), r.y * CLEAR);\n" \
    "  }\n" \
    "  for (int j = 0; j < squalls; j++) {\n" \
    "    vec4 c = texture2D(uFlow, vec2((float(j) + 0.5) / 32.0, 0.375));\n" \
    "    if (abs(c.x - STRIP * 3.0) > 0.4) continue;\n" \
    "    vec4 d = texture2D(uFlow, vec2((float(j) + 4.5) / 32.0, 0.375));\n" \
    "    vec2 r = whirl(sx - c.y, d.z - y, 215.0, 12.0 + 19.0 * s, 6.0 + 11.0 * s, float(j), c.w, t, c.z, d.x);\n" \
    "    all = mix(all, vec4(shade + uLight.rgb * (1.0 - exp(-1.5 * (0.95 + 0.55 * s) * r.x)), 1.0), r.y * CLEAR);\n" \
    "  }\n" \
    "  gl_FragColor = all * uSize.y;\n" \
    "}\n"
/* Monk Rushmore's sea of clouds: two banks of heaps to a strip. The wind goes over all of them, and a squall draws one up. */
static const float heapLine[LAKE_STRIPS] = { 172, 186, 208, 246 }, heapSize[LAKE_STRIPS] = { 7, 12, 18, 29 };
#define HEAPS(strip, line, size) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", LINE = " line ", SIZE = " size ";\n" \
    AIR_NOISE WHIRL PUFFS \
    "void main() {\n" \
    "  vec4 air = texture2D(uFlow, vec2(gl_TexCoord[0].z, 0.125));\n" \
    "  float sx = (gl_TexCoord[0].z - 0.5) * 1024.0, x = gl_TexCoord[0].x, y = gl_TexCoord[0].y, t = uLight.w;\n" \
    "  vec4 shade = texture2D(uFlow, vec2(0.5 / 32.0, 0.875));\n" \
    "  int squalls = shade.a > 1.01 ? 4 : 0;\n" \
    "  vec4 all = vec4(0.0);\n" \
    "  for (int i = 1; i >= 0; i--) {\n"          /* the near bank first: behind it there is mostly nothing to do */ \
    "    if (all.a > 0.999) break;\n" \
    "    float roll = STRIP * 3.0 + 2.0 * float(i), s = (roll + 0.5) / 12.0, line = LINE + float(i) * SIZE * 1.15;\n" \
    "    vec2 up_ = vec2(0.0);\n" \
    "    for (int j = 0; j < squalls; j++) {\n" \
    "      vec4 c = texture2D(uFlow, vec2((float(j) + 0.5) / 32.0, 0.375));\n" \
    "      if (abs(c.x - roll) > 0.4) continue;\n" \
    "      vec4 d = texture2D(uFlow, vec2((float(j) + 4.5) / 32.0, 0.375));\n" \
    "      float dx = sx - c.y, w = 10.0 + 17.0 * s, from = (dx - w * 5.0) / (w * 4.0), gap = (dx + w * 1.5) / (w * 3.2);\n" \
    "      up_ = whirl(dx, line - y, line * 0.86, w, SIZE * 0.6, float(j), c.w, t, c.z, d.x);\n" \
    "      line += d.y * SIZE * (0.9 * exp(-gap * gap) - 0.8 * exp(-from * from));\n"          /* it feeds on the right side, and leaves a gap on the left */ \
    "    }\n" \
    "    vec2 one = puffs(x + air.x * (5.0 + 30.0 * s), line - y, SIZE * (1.0 + 0.15 * float(i)), roll * 7.0 + 2.0, t, air.y, 1.0);\n" \
    "    float far = 0.62 * (1.0 - s) * (1.0 - s);\n"                                   /* through more air, all is of one colour */ \
    "    all += (1.0 - all.a) * up_.y * 0.90 * vec4(shade.rgb + uLight.rgb * mix(min(up_.x, 1.1), 0.36, far), 1.0);\n" \
    "    all += (1.0 - all.a) * one.y * vec4(shade.rgb + uLight.rgb * mix(one.x, 0.26, far), 1.0);\n" \
    "  }\n" \
    "  gl_FragColor = all;\n" \
    "}\n"
/* A lake of clouds whose banks are the level's own painted ones, pixel for pixel: whatever moves them moves whole pixels of the picture by whole
 * pixels, so that all are as large as those of the level. The wind carries a bank along, a gust makes its curls lean over, they heave a little, and the
 * near banks sink where something stands in them. Below, they sink into mist, which is not painted.
 * uSize: the picture's width and height; how pale the light makes them. uLight: what is left of their colours. TOP = the line of its first row. */
static const float bankTop[LAKE_STRIPS] = { 124, 138, 162, 198 };
#define PAINTED(strip, top, from) \
    "#version 120\n" \
    "uniform vec4 uLight, uSize;\n" \
    "uniform sampler2D uFlow, uFumes;\n" \
    "const float STRIP = " strip ", TOP = " top ", FROM = " from ";\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  float t = uLight.w, s = (STRIP + 0.5) / 4.0, round_ = max(STRIP - 1.0, 0.0) * 0.5;\n" \
    "  vec2 at = gl_TexCoord[0].xy + vec2(FROM + texture2D(uFlow, vec2(0.5, 0.125)).x * (5.0 + 30.0 * s), -TOP), dot_ = floor(at);\n" \
    "  vec4 air = texture2D(uFlow, vec2(gl_TexCoord[0].z + (dot_.x + 0.5 - at.x) / 1024.0, 0.125));\n"      /* the same for all of this pixel */ \
    "  vec3 shade = texture2D(uFlow, vec2(0.5 / 32.0, 0.875)).rgb;\n" \
    "  vec2 heave = vec2(cloud(dot_ / vec2(110.0, 80.0) + vec2(t * 0.10, 3.0)), cloud(dot_ / vec2(120.0, 90.0) + vec2(7.0, t * 0.12))) - 0.5;\n" \
    "  float high = clamp(1.0 - dot_.y / 130.0, 0.0, 1.0);\n" \
    "  vec2 by = heave * (3.0 + 7.0 * s) + vec2(air.y * (4.0 + 14.0 * s) * high * high, 0.0) - round_ * vec2(air.w, 44.0 * air.z);\n" \
    "  vec2 p = dot_ + floor(by + 0.5);\n" \
    "  if (p.y < 0.0) { gl_FragColor = vec4(0.0); return; }\n" \
    "  vec4 c = texture2D(uFumes, vec2(fract((p.x + 0.5) / uSize.x), min((p.y + 0.5) / uSize.y, 1.0)));\n" \
    "  float mist = smoothstep(0.45, 0.86, p.y / uSize.y + 0.34 * (cloud(vec2(at.x / 70.0 + t * 0.05, at.y / 34.0 + STRIP * 5.0)) - 0.5) + 0.16 * (cloud(vec2(at.x / 27.0 - t * 0.04, at.y / 15.0)) - 0.5));\n" \
    "  float there = max(step(0.5, c.a), step(0.9, mist));\n" \
    "  vec3 pale = vec3(dot(c.rgb, vec3(0.35, 0.50, 0.15)));\n" \
    "  gl_FragColor = vec4(mix(mix(c.rgb, pale, uSize.z) * uLight.rgb, shade, mist), 1.0) * there;\n" \
    "}\n"
static struct { unsigned *dots; SurfaceTable table; } paintings[PAINTINGS];
unsigned *vapour_painting(int which, int w, int h) {
    SurfaceTable *t = &paintings[which].table;
    unsigned *dots = w > 0 && h > 0 ? realloc(paintings[which].dots, (size_t)w * h * sizeof *dots) : 0;
    if (!dots) return 0;
    paintings[which].dots = dots;
    *t = (SurfaceTable){ .picture = (const unsigned char *)dots, .w = w, .h = h, .changed = 1, .texture = t->texture };
    return dots;
}
int vapour_has_paintings(void) { return paintings[PAINTINGS - 1].table.w > 0; }
void vapour_no_paintings(void) { for (int i = 0; i < PAINTINGS; i++) paintings[i].table.w = 0; }

static float bed(int n, int strip, float size) { return size * (n + 0.5f + 0.34f * sinf(n * 2.4f + strip * 1.7f)) * 124; }

/* Damp air in a jungle: it covers what stands behind it, all of it a little and more here than there, and rises very slowly.
 * Light comes in from above, aslant. */
#define HAZE(strip, dense) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", DENSE = " dense ";\n" \
    "uniform vec4 uSize;\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  vec2 air = texture2D(uFlow, vec2(gl_TexCoord[0].z, 0.125)).xy;\n" \
    "  vec4 shade = texture2D(uFlow, vec2(0.5 / 32.0, 0.875));\n"               /* and how much of it */ \
    "  float t = uLight.w, y = gl_TexCoord[0].y, lit = 1.0 - smoothstep(-30.0, 260.0, y);\n" \
    "  float x = gl_TexCoord[0].x + air.x * (7.0 + 4.0 * STRIP), size = (130.0 + 45.0 * STRIP) * uSize.x;\n" \
    "  vec2 p = vec2(x / size, (y + t * (3.0 + 2.0 * STRIP)) / (size * 0.55)) + STRIP * 7.3;\n" \
    "  vec2 curl = vec2(cloud(p * 1.4 + vec2(0.0, t * 0.05)), cloud(p * 1.4 + vec2(5.2, -t * 0.04))) - 0.5;\n" \
    "  float puff = 0.62 * cloud(p + 1.1 * curl) + 0.38 * cloud(p * 2.4 + 1.6 * curl + 3.1);\n" \
    "  float across = gl_TexCoord[0].x + y * 0.62;\n" \
    "  float rays = smoothstep(0.42, 0.85, 0.65 * cloud(vec2(across / 58.0, t * 0.05 + STRIP * 9.0)) + 0.35 * cloud(vec2(across / 19.0, t * 0.08))) * lit * step(0.99, shade.a);\n" \
    "  float thick = DENSE * shade.a * (0.42 + 0.95 * smoothstep(0.22, 0.78, puff) + 0.35 * rays);\n" \
    "  vec3 colour = shade.rgb + uLight.rgb * ((0.10 + 0.55 * puff) * (0.35 + 0.65 * lit) + 0.75 * rays * (0.5 + puff));\n" \
    "  gl_FragColor = vec4(colour, 1.0) * thick;\n" \
    "}\n"

int lake_on = 1, lake_also, castle_fog = 1, mage_storm = 1, fire_light, light_strength = 100, depth_haze = 1, far_birds, lighting = 1, light_detail = 1;

/* The numbers are those of PORT_LAKE, for tests. */
static int wanted(int bit, int setting) {
    static EvilForced lake = { "PORT_LAKE" };
    return !port_psx_effects() && evil_wanted(&lake, bit, setting);
}

int mage_storm_wanted(void) { return wanted(512, mage_storm); }
int vapour_lake_wanted(void) { return wanted(1, lake_on); }

/* A squall comes with a gust and catches some of the twelve rolls, each for some seconds, wherever they are then. */
enum { ACROSS = 32, ROLLS = 12, SQUALLS = 4, LEANS = ACROSS / SQUALLS };
static struct Squall { int roll, camX; float from, x, gone, seed, base; } squalls[SQUALLS];
static const float LASTS = 12.5f;

static float part(float x) { return x < 0 ? 0 : x > 1 ? 1 : x * x * (3 - 2 * x); }
static float how_near(int roll) { return (roll + 0.5f) / ROLLS; }

static float nears[LAKE_STRIPS], tops[LAKE_STRIPS];     /* how fast each strip goes with the camera, and what of its layer is at the top of the screen */
static float size_of(const VapourLake *lake) { return lake->size ? lake->size / 100.0f : 1; }
static void catch_some(float before, float t, float gone, int camX, const VapourLake *lake) {
    int most = lake->also == ALSO_WOODS ? 1 : lake->also ? 2 : 3;
    static const unsigned char many[8] = { 0, 2, 0, 1, 2, 0, 3, 1 };       /* as strong as the gusts in air.c */
    int turn = (int)(t / 10), i, j, k;
    if (lake->also == ALSO_HEAPS && lake->sky) return;       /* a lake lies still */
    for (i = 0; i < many[turn & 7] && i < most; i++) {
        float at = turn * 10 + 1.2f + 1.7f * i;
        static const float place[3] = { 30, 160, -120 };                /* so that they do not cross */
        unsigned any = (turn * 7 + i + 1) * 2654435761u;
        struct Squall *s = 0;
        if (at <= before || at > t) continue;
        for (j = 0; j < SQUALLS; j++) if (t - squalls[j].from > LASTS) s = &squalls[j];
        if (!s) return;
        k = i & 1 ? 2 + (any >> 24) % 5 : 6 + (any >> 24) % 6;       /* first a large one that is near */
        for (j = 0; j < SQUALLS; j++) if (t - squalls[j].from <= LASTS && abs(squalls[j].roll - k) < 2) k = (k + 3) % ROLLS, j = -1;
        if (lake->also == ALSO_HEAPS) k = k % 9 / 3 * 3 + (k % 3 ? 2 : 0);       /* none from the nearest: that is before the level */
        if (lake->also == ALSO_SKY) {           /* the lowest that is well in the picture */
            k = lake->strips[k / 3] == NO_STRIP ? 0 : k / 3;
            j = (int)floorf((tops[k] + 235) / (124 * size_of(lake))) - 1;
            *s = (struct Squall){ k * 3, camX, t, place[i] + (any >> 8 & 63), gone, (any & 0xFF) / 20.0f, bed(j, k, size_of(lake)) };
            continue;
        }
        *s = (struct Squall){ k, camX, t, place[i] + (any >> 8 & 63), gone, (any & 0xFF) / 20.0f, 0 };
    }
}

/* The wind over the lake, four rows. 0: for each 32 pixels how far it has carried what drifts to the left, and how
 * hard a gust is there. 1: the squalls: which roll (-1 = none), where on screen, how far up, a number of its own; then how far
 * up it has let go, and how much of the roll it has. 2: how each leans, from its foot to its top. 3: the colour of a cloud where no light falls on it, and 2 = there is a squall. */
static struct { SurfaceTable *before; int camX, went; } was;    /* the same one step ago */
/* A bank goes round what stands in it: a hollow there, which goes on for a while behind it, and more before it, where the wind
 * comes from, the right. cell[2]: so far down, in its size; cell[3]: so many pixels to the side. */
static const unsigned char *stands;
static int standCount;
void vapour_stands(const unsigned char *much, int count) { stands = much; standCount = count; }
static void round_them(float x, float *cell) {
    float hole = 0, behind = 0, before = 0, side = 0;
    int i, from = (int)floorf((x - 200) / 16), to = (int)ceilf((x + 240) / 16);
    if (from < 0) from = 0;
    if (to > standCount) to = standCount;
    for (i = from; i < to; i++) {
        float d = x - (i * 16 + 8), much = stands[i] / 100.0f;
        if (much <= 0) continue;
        hole += much * expf(-d * d / 1100) * 0.40f;
        if (d < 0) behind += much * expf(d / 60) * 0.20f;
        before += much * expf(-(d - 62) * (d - 62) / 1300) * 0.35f;
        side += much * d / 60 * expf(-d * d / 3600) * 0.5f;
    }
    hole = 1 - expf(-1.6f * hole);
    behind = 1 - expf(-behind);
    before = 1 - expf(-before);
    cell[2] = hole + (1 - hole) * (0.45f * behind - 0.55f * before);
    cell[3] = 26 * side / (1 + fabsf(side));
}
static SurfaceTable *breeze(const VapourLake *lake, unsigned time, int camX) {
    static float cells[2][ACROSS * 4 * 4], went[ACROSS * 4 * 4], allBefore;
    static SurfaceTable tables[2], before = { .bend = went, .w = ACROSS, .h = 4 };
    static unsigned last = ~0u;
    static int now;
    int i, n, on = time == last + 1;
    enum { LATE = 16 };                 /* a gust goes over the picture from the right */
    float t = time * 0.02f, speed, all, *row, middle[LATE];
    if (time == last) return &tables[now];
    memcpy(went, cells[now], sizeof went);
    was.before = on ? &before : 0;
    was.went = on && abs(camX - was.camX) < 64 ? camX - was.camX : 0;
    was.camX = camX;
    now ^= 1;
    row = cells[now];
    memset(row, 0, sizeof cells[now]);
    for (i = 0; i < 3; i++) row[3 * ACROSS * 4 + i] = lake->deep[i] / 255.0f;
    row[3 * ACROSS * 4 + 3] = lake->also == ALSO_HAZE && lake->thick ? lake->thick / 100.0f : 1;
    speed = 1 + lake->speed / 100.0f;
    all = (0.45f * t - air_drift(time)) * speed;
    if (time < last || time - last > 50) for (i = 0; i < SQUALLS; i++) squalls[i].from = -1000;
    else if (speed > 0) catch_some(last * 0.02f, t, all, camX, lake);
    last = time;
    for (n = 0; n < LATE; n++) middle[n] = air_wind(t - n * 0.4f, 160);
    for (i = 0; i < ACROSS; i++) {
        float x = (i + 0.5f) * 32 - 512 + 160, gone = all, gust = (-air_wind(t, x) - 0.32f) / 0.5f;
        for (n = 0; n < LATE; n++) gone += (middle[n] - air_wind(t - n * 0.4f, x)) * 0.4f * (1 - n / (float)LATE) * speed;
        row[i * 4] = gone;
        row[i * 4 + 1] = part(gust);
        if (standCount) round_them(x + camX, &row[i * 4]);
    }
    for (i = 0; i < SQUALLS; i++) {
        const struct Squall *s = &squalls[i];
        float age = t - s->from, near = how_near(s->roll), *c = row + (ACROSS + i) * 4;
        c[0] = -1;
        if (age > LASTS) continue;
        c[0] = s->roll;
        if (lake->also != ALSO_HAZE) row[3 * ACROSS * 4 + 3] = 2;       /* the shaders look for it only then */
        c[1] = s->x + (s->camX - camX) * (lake->also ? nears[s->roll / 3] : 0.02f + 0.48f * powf(near, 1.5f)) - (all - s->gone) * (5 + 30 * near);
        c[2] = 1.25f * part(age / 5.0f);
        c[3] = s->seed;
        c[SQUALLS * 4] = age < 7 ? -0.3f : -0.3f + 1.6f * part((age - 7) / 5.5f);
        c[SQUALLS * 4 + 1] = part(age / 2.0f) * (1 - part((age - 7) / 4.0f));
        c[SQUALLS * 4 + 2] = s->base;
        air_leans(t, c[1] + 160, row + (2 * ACROSS + i * LEANS) * 4, 4, LEANS);
        if (on) {                       /* where it was, seen from here; what has just begun was nowhere */
            float *b = went + (ACROSS + i) * 4;
            if (b[0] != c[0] || b[3] != c[3]) {
                memcpy(b, c, 4 * sizeof *b);
                memcpy(b + SQUALLS * 4, c + SQUALLS * 4, 4 * sizeof *b);
                memcpy(went + (2 * ACROSS + i * LEANS) * 4, row + (2 * ACROSS + i * LEANS) * 4, LEANS * 4 * sizeof *b);
            }
            b[1] = c[1] + (all - allBefore) * (5 + 30 * near) + (lake->also ? 0 : was.went * (0.02f + 0.48f * powf(near, 1.5f)));
        }
    }
    allBefore = all;
    tables[now] = (SurfaceTable){ .bend = row, .w = ACROSS, .h = 4, .changed = 1, .exact = 1, .texture = tables[now].texture };
    return &tables[now];
}
SurfaceTable *lake_breeze(const VapourLake *lake, unsigned time, int camX, const SurfaceTable **before) {
    SurfaceTable *now = breeze(lake, time, camX);
    *before = was.before;
    return now;
}
int vapour_also_wanted(void) { return (vapour_own && !port_psx_effects() && !evil_classic()) || wanted(4, lake_also); }
int vapour_fog_wanted(int level) { return level == 20 ? wanted(16, castle_fog) : vapour_also_wanted(); }
int vapour_birds_wanted(void) { return (vapour_own && !port_psx_effects() && !evil_classic()) || wanted(128, far_birds); }
int vapour_haze_wanted(void) { return wanted(64, depth_haze); }
int vapour_lamps_wanted(void) { return wanted(32, fire_light); }
int vapour_beams_wanted(void) { return wanted(256, lighting); }
int vapour_garden_light(void) { return wanted(256, lighting) ? 102 : 64; }    /* as the ground of part 1, the only one that is brighter in the original */
void vapour_tone(int half, const unsigned char *sprites, int back, int r, int g, int b, void *ot, int buffer) {
    static TonePacket packets[2][2];
    TonePacket *p = &packets[buffer][back];
    int i;
    SetTone(p);
    p->half = half;
    for (i = 0; i < 3; i++) p->sprites[i] = sprites ? sprites[i] : 0;
    p->clear = back;
    p->r = r;
    p->g = g;
    p->b = b;
    AddPrim(ot, p);
}
void vapour_follow(void *grid) { FollowLayer(grid); }
void vapour_whole(int whole) { g_viewWhole = whole; }
int vapour_gusts_wanted(void) { return wanted(8, 0); }

/* A roll, a bank of mist lies in a few lines of the picture, and with a large window it takes long to go over all the others.
 * From the numbers at the top of main() in SHADER and STRIPS. */
static void rows(LightPacket *p, const VapourLake *lake, int strip) {
    float first = 9999, last = -9999;
    int i, woods = lake->also == ALSO_WOODS;
    p->only = (SheetBox){ 0, 0, 0, 0 };
    if (lake->also == ALSO_SKY || lake->also == ALSO_HAZE) return;
    for (i = 0; i < SQUALLS && p->covers; i++) {            /* one is on its way into the sky, or was a step ago */
        int at = (ACROSS + i) * 4;
        if (p->flow->bend[at] >= 0 && (int)p->flow->bend[at] / 3 == strip) return;
        if (p->before && p->before->bend[at] >= 0 && (int)p->before->bend[at] / 3 == strip) return;
    }
    if (lake->also == ALSO_HEAPS && lake->sky) {            /* they heave, and are higher before what stands in them */
        p->only = (SheetBox){ -9999, (int)floorf(bankTop[strip] - p->y) - 40, 9999, 9999 };
        return;
    }
    if (lake->also == ALSO_HEAPS) {
        p->only = (SheetBox){ -9999, (int)floorf(heapLine[strip] - heapSize[strip] * 5.0f - p->y) - 1, 9999, 9999 };
        return;
    }
    for (i = 0; i < 3; i++) {
        float s = (strip + (i + 0.5f) / 3) / 4, base, up, below;
        if (p->covers) {
            base = woods ? -(72.0f - 24 * i) * (0.7f + 0.6f * s) : 94 + 138 * powf(s, 1.32f);
            up = below = (4.3f + 6.2f * s) * 3.2f;
        } else {
            base = 162 + 66 * s;
            up = 12 + 40 * s + lake->thick * (22 + 26 * s);
            below = up * 0.4f;
        }
        first = fminf(first, base - up);
        last = fmaxf(last, base + below);
    }
    if (woods) {                                            /* and what lies on the ground */
        first = fminf(first, -(60 + 70 * (strip + 0.5f) / 4) * 2.05f * 1.18f);
        last = 9999;
    }
    p->only = (SheetBox){ -9999, (int)floorf(first - p->y) - 1, 9999, (int)ceilf(last - p->y) + 1 };
}

void vapour_lake(const VapourLake *lake, int strip, int down, int sinks, int side, int camX, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[2][LAKE_STRIPS] = {
        { { .fragment = SHADER("0.0", "0.0"), .name = "lake mist" }, { .fragment = SHADER("1.0", "0.0"), .name = "lake mist" },
          { .fragment = SHADER("2.0", "0.0"), .name = "lake mist" }, { .fragment = SHADER("3.0", "0.0"), .name = "lake mist" } },
        { { .fragment = SHADER("0.0", "1.0"), .name = "lake mist" }, { .fragment = SHADER("1.0", "1.0"), .name = "lake mist" },
          { .fragment = SHADER("2.0", "1.0"), .name = "lake mist" }, { .fragment = SHADER("3.0", "1.0"), .name = "lake mist" } } };
    static LightProgram clouds[2][LAKE_STRIPS] = {
        { { .fragment = STRIPS("0.0", "0.0"), .name = "clouds" }, { .fragment = STRIPS("1.0", "0.0"), .name = "clouds" },
          { .fragment = STRIPS("2.0", "0.0"), .name = "clouds" }, { .fragment = STRIPS("3.0", "0.0"), .name = "clouds" } },
        { { .fragment = STRIPS("0.0", "1.0"), .name = "clouds" }, { .fragment = STRIPS("1.0", "1.0"), .name = "clouds" },
          { .fragment = STRIPS("2.0", "1.0"), .name = "clouds" }, { .fragment = STRIPS("3.0", "1.0"), .name = "clouds" } } };
    static LightProgram sky[LAKE_STRIPS] = {
        { .fragment = SKY("0.0", "0.80"), .name = "sky" },
        { .fragment = SKY("1.0", "0.88"), .name = "sky" },
        { .fragment = SKY("2.0", "0.92"), .name = "sky" },
        { .fragment = SKY("3.0", "0.55"), .name = "sky" } };
    static LightProgram thin = { .fragment = SKY("3.0", "0.26"), .name = "near sky" };         /* before Klaymen, who has to be seen */
    static LightProgram haze[LAKE_STRIPS] = {
        { .fragment = HAZE("0.0", "0.50"), .name = "depth haze" },
        { .fragment = HAZE("1.0", "0.34"), .name = "depth haze" },
        { .fragment = HAZE("2.0", "0.20"), .name = "depth haze" },
        { .fragment = HAZE("3.0", "0.10"), .name = "depth haze" } };
    static LightProgram heaps[LAKE_STRIPS] = {
        { .fragment = HEAPS("0.0", "172.0", "7.0"), .name = "heaps" }, { .fragment = HEAPS("1.0", "186.0", "12.0"), .name = "heaps" },
        { .fragment = HEAPS("2.0", "208.0", "18.0"), .name = "heaps" }, { .fragment = HEAPS("3.0", "246.0", "29.0"), .name = "heaps" } };
    static LightProgram banks[LAKE_STRIPS] = {
        { .fragment = PAINTED("0.0", "124.0", "0.0"), .name = "painted clouds" }, { .fragment = PAINTED("1.0", "138.0", "190.0"), .name = "painted clouds" },
        { .fragment = PAINTED("2.0", "162.0", "470.0"), .name = "painted clouds" }, { .fragment = PAINTED("3.0", "198.0", "40.0"), .name = "painted clouds" } };
    int painted = lake->also == ALSO_HEAPS && lake->sky;
    int woods = lake->also >= ALSO_WOODS, covers = woods || !lake->also;
    static LightPacket packets[2][LAKE_STRIPS];
    LightPacket *p = &packets[buffer][strip];
    LightProgram *shader = painted ? &banks[strip] : lake->also == ALSO_HEAPS ? &heaps[strip] : lake->also == ALSO_HAZE ? &haze[strip] : lake->also == ALSO_SKY ? lake->sky && strip == 3 ? &thin : &sky[strip] : covers ? &clouds[woods][strip] : &shaders[lake->thick][strip];
    nears[strip] = side / 65536.0f;
    tops[strip] = -down;
    air_sheet(p, shader, covers ? breeze(lake, time, camX) : 0, woods ? camX * nears[strip] : camX, -lake->down - down, time);
    p->covers = covers;
    p->air = lake->also == ALSO_HEAPS && lake->sky;
    p->level = woods ? nears[strip] : 0;
    p->down = sinks / 65536.0f;
    p->grow = size_of(lake);
    p->much = lake->much / 100.0f;
    p->pace = air_pace(time, buffer);
    p->before = covers && p->pace > 0 ? was.before : 0;
    p->paceX = p->before && !woods ? was.went : 0;
    p->r = lake->r / 100.0f;
    p->g = lake->g / 100.0f;
    p->b = lake->b / 100.0f;
    rows(p, lake, strip);
    if (painted) {
        SurfaceTable *picture = &paintings[strip > 0].table;
        if (!picture->w) return;
        p->painted = picture;
        p->sharp = 1;
        p->grow = picture->w;
        p->much = picture->h;
        p->more[0] = lake->thick / 100.0f;
    }
    AddPrim(ot, p);
}

/* The surface of the lake. The still picture has the mirror image of all that stands in it painted in; here that
 * image is bent by waves. A line on the screen is a distance: `near` is how large things are there, as for the mist.
 * Steep water shows the deep instead of the sky. gl_TexCoord[0].xy is the place in the picture; uFrom the camera, and
 * the time; uFumes one tendril in each cell, then the shore, the first and the last line, then the deep, then the light. */
static const char k_water[] =
    "#version 120\n"
    "uniform sampler2D uScene, uFumes;\n"
    "uniform vec4 uShown, uFrom;\n"
    AIR_NOISE
    "vec4 cell(int i) { return texture2D(uFumes, vec2((float(i) + 0.5) / 32.0, 0.5)); }\n"
    "float shore, fine;\n"
    "float nearness(float y) { return 0.5 * pow(max(y - shore, 1.0) / 78.0, 1.4); }\n"
    "vec2 place(float x, float y, float near) { return vec2((x - 160.0) / near + uFrom.x, 60.0 / near); }\n"
    /* the slope of one wave; those too small to be seen that far away are left out */
    "vec2 wave(vec2 p, vec2 to, float length_, float speed) {\n"
    "  float k = 6.2832 / length_;\n"
    "  return to * cos(dot(p, to) * k - speed * uFrom.z) * smoothstep(1.5, 5.0, length_ / fine);\n"
    "}\n"
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  vec4 lines = cell(16), deep = cell(17), light = cell(18), wind = cell(19);\n"
    "  shore = lines.x;\n"
    "  float t = uFrom.z, near = nearness(at.y);\n"
    "  vec2 p = place(at.x, at.y, near);\n"
    "  fine = abs(60.0 / near - 60.0 / nearness(at.y + 1.0));\n"                 /* so much of the lake in one line */
    "  float patches = cloud(p * vec2(0.0032, 0.0050) + vec2(-wind.z * 0.10, t * 0.018)) * 0.65 + cloud(p * vec2(0.0085, 0.0130) - vec2(t * 0.02, 0.0)) * 0.35;\n"
    "  float rough = clamp(smoothstep(0.36, 0.68, patches) + 0.60 * abs(wind.x) - 0.12, 0.0, 1.3);\n"                        /* where a breath of wind is on it */
    "  vec2 swirl = 26.0 * vec2(cloud(p * 0.014), cloud(p * 0.014 + 5.2));\n"  /* so that they are not straight */
    "  vec2 slope = 0.20 * wave(p + swirl * 2.0, vec2(0.05, 1.00), 96.0, 0.30) + 0.18 * wave(p - swirl, vec2(-0.07, 1.00), 57.0, 0.40);\n"
    "  slope += (0.04 + 0.13 * rough) * (wave(p + swirl, vec2(0.06, 1.00), 25.0, 0.60) + wave(p - swirl, vec2(-0.08, 1.00), 16.0, 0.75)\n"
    "         + 0.8 * wave(p + swirl, vec2(0.04, 1.00), 10.0, 0.9));\n"
    "  vec2 chop = p * vec2(0.045, 0.21) + vec2(t * 0.05, -t * 0.22);\n"      /* short crests, none like another */
    "  slope.y += (0.35 + 0.65 * rough) * (cloud(chop) + 0.6 * cloud(chop * vec2(2.1, 1.9) + 5.0) - 0.8) * smoothstep(1.0, 4.0, 11.0 / fine);\n"
    "  float shine = 0.0;\n"
    "  for (int i = 0; i < 16 && float(i) + 0.5 < deep.a; i++) {\n"
    "    vec4 c = cell(i);\n"
    "    if (c.y < 1.0) continue;\n"
    "    vec2 from = p - place(c.x, c.w, nearness(c.w));\n"                     /* rings from its whirl */
    "    float r = length(from);\n"
    "    if (r < 160.0) slope += from / max(r, 1.0) * 0.26 * cos(r * 0.300 - t * 0.8 + c.z) * exp(-r / 40.0) * smoothstep(1.5, 5.0, 21.0 / fine);\n"
    "    float down = at.y - c.w, dx = (at.x - c.x + slope.x * 9.0) / (c.y * 0.8 + 0.12 * max(down, 0.0));\n"   /* and its light below it */
    "    if (down > -4.0) shine += exp(-dx * dx) * exp(-max(down, 0.0) / 45.0) * smoothstep(-4.0, 3.0, down) * (0.45 + 0.9 * slope.y);\n"
    "  }\n"
    "  float depth = smoothstep(lines.y, 240.0, at.y), in_ = smoothstep(lines.y, lines.y + 9.0, at.y);\n"
    "  float bend = (1.5 + 13.0 * near) * in_;\n"
    "  vec2 from = at + vec2(slope.x * 0.6, slope.y) * bend;\n"
    "  if (lines.w > 0.5) from.y = clamp(2.0 * lines.y - from.y, 0.0, lines.y);\n"
    "  else from.y = clamp(from.y, lines.y - 1.0, lines.z);\n"
    "  vec2 uv = (from + uShown.xy) / uShown.zw;\n"
    "  vec3 seen = texture2D(uScene, vec2(uv.x, 1.0 - uv.y)).rgb;\n"
    "  if (lines.w > 0.5) seen *= 1.7; else if (lines.w < -0.5) seen *= 1.45;\n"        /* sludge is oily, and what it mirrors is dark */
    "  vec3 sky = seen;\n"
    "  float into = 0.10 + 0.42 * depth + 0.42 * slope.y * (0.35 + 0.65 * depth) + 0.20 * (rough - 0.4) * depth;\n"
    "  vec3 colour = mix(sky, deep.rgb, clamp(into, 0.0, 0.88) * in_);\n"
    "  colour += seen * 0.55 * pow(max(-slope.y - 0.16, 0.0), 1.4) * in_;\n"    /* backs of waves catch the sky */
    "  colour += light.rgb * max(shine, 0.0) * 0.38;\n"
    "  gl_FragColor = vec4(colour, 1.0);\n"
    "}\n";

void vapour_water(const VapourLake *lake, const VapourWater *with, int down, int camX, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    enum { CELLS = 32, TENDRILS = 16 };
    static LightProgram shader = { .fragment = k_water, .name = "lake water" };
    static HazePacket packets[2];
    static float cells[2][CELLS * 4];
    static SurfaceTable tables[2];
    SurfaceTable *table = &tables[buffer];
    HazePacket *p = &packets[buffer];
    float (*c)[4] = (float (*)[4])cells[buffer];
    int i, j, n = 0;
    memset(cells[buffer], 0, sizeof(cells[buffer]));
    for (i = 0; i < with->count; i++) for (j = 0; j < with->from[i].count && n < TENDRILS; j++, n++) {
        const VapourSteam *s = &with->from[i];
        if (s->x[j] < -160 - 8 * s->wide) {     /* too far left to be in the water */
            n--;
            continue;
        }
        c[n][0] = s->x[j];
        c[n][1] = s->wide;
        c[n][2] = s->seed[j] / 10.0f;
        c[n][3] = s->foot;
        c[18][0] = s->r / 256.0f * 0.50f;
        c[18][1] = s->g / 256.0f * 0.88f;
        c[18][2] = s->b / 256.0f * 0.87f;
    }
    c[16][0] = lake->shore + down;
    c[16][1] = lake->line + down;
    c[16][2] = lake->last + down;
    c[16][3] = lake->also == ALSO_WATER ? 1 : lake->also == ALSO_POOL ? -1 : 0;      /* 1 = nothing is painted there: mirror what is above */
    if (!lake->also) {
        c[19][0] = air_wind(time * 0.02f, 160);
        c[19][2] = air_drift(time);
    }
    for (i = 0; i < 3; i++) c[17][i] = lake->deep[i] / 255.0f;
    c[17][3] = n;
    table->bend = cells[buffer];
    table->w = CELLS;
    table->h = 1;
    table->changed = 1;
    air_glass(p, &shader, table, lake->line + down, lake->also == ALSO_WATER ? 1 : lake->line + down - 4, camX, 0, time);
    AddPrim(ot, p);
}

/* Ribbons of smoke that drift. They hang in a pattern of cells which never shows: each has its own place, bend and
 * length. gl_TexCoord[0].xy is the place in the smoke, WIDE how thick a ribbon is. */
#define WISPS(wide, across, along) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float WIDE = " wide ", ACROSS = " across ", ALONG = " along ";\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  vec2 at = gl_TexCoord[0].xy + 40000.0;\n" \
    "  float t = uLight.w, sum = 0.0, wind = texture2D(uFlow, vec2(0.5)).x;\n" \
    "  float lane = (at.x + 0.62 * at.y) / ACROSS;\n"                         /* they rise to the right */ \
    "  for (int i = -1; i < 2; i++) {\n" \
    "    float id = floor(lane) + float(i), own = hash(vec2(id, 3.0));\n" \
    "    float s = at.y / ALONG + own * 7.0, part = floor(s), f = fract(s);\n" \
    "    float seed = hash(vec2(id, part));\n" \
    "    if (seed < 0.25) continue;\n" \
    "    float bow = WIDE * (3.4 * sin(s * 6.2832 * 0.8 + own * 9.0 + t * 0.10) + 2.6 * (cloud(vec2(s * 4.0 - t * 0.05, id)) - 0.5));\n" \
    "    float x = (lane - id - 0.3 - 0.4 * own) * ACROSS - bow;\n" \
    "    float ends = smoothstep(0.0, 0.35, f) * smoothstep(1.0, 0.45, f);\n" \
    "    float wide = WIDE * (0.45 + 0.9 * ends * (0.5 + seed));\n" \
    "    if (x < -wide * 4.0 || x > wide * 4.0 + wind * WIDE * 4.0) continue;\n" \
    "    vec2 p = vec2(x / WIDE, at.y / WIDE * 0.42) + own * 31.0;\n" \
    "    vec2 curl = vec2(cloud(p * 0.8 + vec2(0, t * 0.10)), cloud(p * 0.8 + vec2(5.2, t * 0.08))) - 0.5;\n" \
    "    if (wind > 0.0) x -= WIDE * 4.0 * (1.0 - f) * smoothstep(0.30, 0.85, cloud(vec2((at.x - 40000.0) * 0.0030 - t * 0.24 + 500.0, 0.5)));\n" \
    "    x += WIDE * 1.5 * curl.x;\n" \
    "    float puff = 0.6 * cloud(p * 1.1 + 1.6 * curl) + 0.4 * cloud(p * 2.6 + 1.6 * curl);\n" \
    "    float a = at.y / WIDE * 0.55 + own * 6.0 + t * 0.15;\n"                 /* two strands round each other */ \
    "    float d1 = (x - wide * 0.55 * sin(a)) / (wide * 0.55), d2 = (x + wide * 0.55 * sin(a)) / (wide * 0.45);\n" \
    "    float body = exp(-x * x / (wide * wide * 1.6));\n" \
    "    sum += ends * (0.45 * body + (0.55 * exp(-d1 * d1) + 0.40 * exp(-d2 * d2)) * smoothstep(0.2, 0.75, puff)) * (0.6 + 0.5 * seed);\n" \
    "  }\n" \
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-1.1 * sum)), 1.0);\n" \
    "}\n"

void vapour_wisps(const VapourWisps *w, int x, int y, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[3] = {
        { .fragment = WISPS("7.0", "250.0", "210.0"), .name = "wisps" },
        { .fragment = WISPS("15.0", "340.0", "330.0"), .name = "wisps" },
        { .fragment = WISPS("52.0", "900.0", "760.0"), .name = "wisps" } };
    static LightPacket packets[2][3];
    static AirEven air;
    LightPacket *p = &packets[buffer][w->size];
    air_sheet(p, &shaders[w->size], air_even(&air, vapour_gusts_wanted(), 0, 0), x, y, time);
    p->r = w->r / 255.0f;
    p->g = w->g / 255.0f;
    p->b = w->b / 255.0f;
    AddPrim(ot, p);
}

/* Water that falls: what is painted is drawn from a little higher up, in streaks that run down, and light runs in them.
 * Only what is yellow is water there; the sky beside it is grey. Larger = slower, and these are very large. */
static const char k_falls[] =
    "#version 120\n"
    "uniform sampler2D uScene, uFumes;\n"
    "uniform vec4 uShown, uFrom;\n"
    AIR_NOISE
    "vec3 scene(vec2 at) { vec2 uv = (at + uShown.xy) / uShown.zw; return texture2D(uScene, vec2(uv.x, 1.0 - uv.y)).rgb; }\n"
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  vec4 light = texture2D(uFumes, vec2(0.5));\n"
    "  vec3 here = scene(at);\n"
    "  float yellow = smoothstep(0.10, 0.26, here.r - here.b), t = uFrom.z;\n"
    "  float x = at.x + uFrom.x + 2000.0, y = at.y + uFrom.y;\n"
    /* Some of it is ahead, by so much and no more: lanes of different speeds would soon be too far apart for streaks. */
    "  float ahead = 3.0 * cloud(vec2(x * 0.045, 2.0 + t * 0.05));\n"
    "  float fine = cloud(vec2(x * 0.30, y * 0.034 - t * 1.18 - ahead)), wide = cloud(vec2(x * 0.075 + 7.0, y * 0.018 - t * 0.65 - 0.5 * ahead));\n"
    "  vec3 seen = scene(at + vec2(1.2 * (wide - 0.5), 5.0 * (fine - 0.5)) * yellow);\n"
    "  float bright = 0.26 * smoothstep(0.50, 0.95, fine) + 0.75 * smoothstep(0.50, 0.90, wide), dark = 0.42 * smoothstep(0.50, 0.12, wide);\n"
    "  gl_FragColor = vec4(mix(here, seen * (1.0 - dark) + light.rgb * bright * 0.55, yellow), 1.0);\n"
    "}\n";

void vapour_falls(const VapourFalls *f, int camX, int camY, int goX, int goY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    float x = camX * (goX / 65536.0f);
    int down = -((camY * goY) >> 16);
    static LightProgram shader = { .fragment = k_falls, .name = "falls" };
    static HazePacket packets[2];
    static AirEven light;
    HazePacket *p = &packets[buffer];
    air_glass(p, &shader, air_even(&light, f->r / 255.0f, f->g / 255.0f, f->b / 255.0f), f->top + down, f->top + down - 4, x, -down, time);
    p->slowX = 1 - goX / 65536.0f;
    p->slowY = 1 - goY / 65536.0f;
    p->pace = air_pace(time, buffer);
    AddPrim(ot, p);
}

/* What makes the far things large: clouds that hang so low that their tops are in them, and haze where the lake ends.
 * Both hardly move. */
