/* lake.c  --  mist that lies on a lake which goes to the horizon
 *
 * Each strip becomes three sheets that stand on the water one behind the other, seen from the
 * side. The further away, the flatter, the higher up in the picture and the slower. */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "evil.h"
#include "lake.h"
#include "surface.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

/* gl_TexCoord[0].x is the place in the picture and how far the camera has gone; .z only the first. */
/* smog = 1: thicker, higher, slower, and it curls. */
#define SHADER(strip, smog) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float STRIP = " strip ", SMOG = " smog ";\n" \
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

int lake_on = 1, lake_water, lake_also;

/* PORT_LAKE: 1 = mist and steam, 2 = water, 4 = the other levels, for tests; they are off there otherwise. */
static int wanted(int bit, int setting) {
    static int forced = -2;
    if (forced == -2) {
        const char *env = getenv("PORT_LAKE");
        forced = env ? atoi(env) : -1;
    }
    return !evil_classic() && (forced >= 0 ? (forced & bit) != 0 : !evil_test_plain() && setting);
}
int vapour_lake_wanted(void) { return wanted(1, lake_on); }
int vapour_water_wanted(void) { return wanted(2, lake_water); }
int vapour_also_wanted(void) { return wanted(4, lake_also); }
int vapour_gusts_wanted(void) { return wanted(8, 0); }

void vapour_lake(const VapourLake *lake, int strip, int down, int camX, unsigned time, void *ot, int buffer) {
    static LightProgram shaders[2][LAKE_STRIPS] = {
        { { .fragment = SHADER("0.0", "0.0") }, { .fragment = SHADER("1.0", "0.0") },
          { .fragment = SHADER("2.0", "0.0") }, { .fragment = SHADER("3.0", "0.0") } },
        { { .fragment = SHADER("0.0", "1.0") }, { .fragment = SHADER("1.0", "1.0") },
          { .fragment = SHADER("2.0", "1.0") }, { .fragment = SHADER("3.0", "1.0") } } };
    static LightPacket packets[2][LAKE_STRIPS];
    static float still[4 * 4 * 4];
    static SurfaceTable air = { .bend = still, .w = 4, .h = 4 };
    LightPacket *p = &packets[buffer][strip];
    SetLightField(p);
    p->soft = 1;
    p->shader = &shaders[lake->thick][strip];
    p->flow = &air;
    p->cell = 1024.0f / air.w;          /* so that .z goes over 1024 pixels */
    p->offX = p->offY = -0.5f;
    p->x = camX;
    p->y = -lake->down - down;
    p->time = time * 0.02f;
    p->r = lake->r / 100.0f;
    p->g = lake->g / 100.0f;
    p->b = lake->b / 100.0f;
    AddPrim(ot, p);
}

/* A tendril: mist turns in a whirl on the water, is drawn together, and goes up in two strands that wind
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
    "  float blur = texture2D(uFlow, vec2(7.5, 0.5) / 8.0).x;\n"          /* out of focus by so many pixels, as the picture behind */
    "  for (int i = 0; i < 7; i++) {\n"
    "    vec4 c = texture2D(uFlow, vec2((float(i) + 0.5) / 8.0, 0.5 / 8.0));\n"
    "    float w = c.y, dx = sx - c.x, up = c.w - y;\n"
    "    if (w < 1.0 || abs(dx) > w * 5.0 + 1.05 * (110.0 + 5.0 * w) || up < -w) continue;\n"
    "    float high = 110.0 + 5.0 * w, n = max(up, 0.0) / high;\n"
    /* the whirl on the water, seen from the side: flat */
    "    vec2 flat_ = vec2(dx / (w * 2.6), up / (w * 0.60));\n"
    "    float r = length(flat_);\n"
    "    if (r < 1.6) {\n"
    "      float turn = atan(flat_.y, flat_.x) * 2.0 + 6.5 * sqrt(r) + t * 0.55 + c.z;\n"
    "      float arm = 0.5 + 0.5 * sin(turn + 2.2 * cloud(flat_ * 2.3 + c.z));\n"
    "      sum += exp(-2.2 * r * r) * (0.16 + 0.62 * mix(arm * arm, 0.38, min(blur * 0.09, 1.0)));\n"
    "    }\n"
    "    if (n < 1.0) {\n"
    "      float lean = high * pow(n, 1.35) * (0.15 * sin(n * 3.0 - t * 0.17 + c.z) + 0.18 * (cloud(vec2(n * 1.9 - t * 0.10, c.z)) - 0.5));\n"
    "      float at = n * 7.0, one = floor(at), line = (float(i) + 1.5) / 8.0;\n"
    "      float bent = mix(texture2D(uFlow, vec2((one + 0.5) / 8.0, line)).x, texture2D(uFlow, vec2((min(one + 1.0, 7.0) + 0.5) / 8.0, line)).x, at - one);\n"
    "      float blown = clamp(abs(bent) / max(n, 0.15) * 1.3, 0.0, 1.0);\n"
    "      lean = lean * (1.0 - 0.5 * blown) + high * bent;\n"
    "      lean += w * smoothstep(0.0, 0.25, n) * (1.0 - 0.45 * blown) * (1.15 * sin(up / w * 0.62 - t * 0.16 + c.z * 3.0) + 1.3 * (cloud(vec2(up / w * 0.45 - t * 0.10, c.z)) - 0.5));\n"
    "      float x = dx - lean;\n"
    /* as the smoke of Worm Graveyard: one body, and two strands that wind round each other in it */
    "      vec2 p = vec2(x / w * 1.7, (up - t * 5.0) / w * 0.75);\n"                               /* slowly up */
    "      vec2 curl = vec2(cloud(p * 0.8 + c.z), cloud(p * 0.8 + vec2(c.z, 7.7))) - 0.5;\n"
    "      x += w * curl.x * (0.3 + 0.5 * n);\n"
    "      float wide = w * (0.35 * exp(-n * 9.0) + 0.38 + (0.36 + 0.40 * blown) * n);\n"
    "      float puff = 0.6 * cloud(p * 1.1 + 1.6 * curl) + 0.4 * cloud(p * 2.6 + 1.6 * curl);\n"
    "      float a = up / w * 0.50 + c.z * 1.7 - t * 0.35;\n"
    "      vec3 sharp = wide * vec3(0.46, 0.32, 1.26), soft = sqrt(sharp * sharp + blur * blur), faint = sharp / soft;\n"
    "      float d1 = (x - wide * 0.55 * sin(a)) / soft.x, d2 = (x + wide * 0.62 * sin(a)) / soft.y, d3 = x / soft.z;\n"
    "      float body = faint.z * exp(-d3 * d3), even = blur * 0.045;\n"
    "      float fades = smoothstep(1.0, 0.35, n) * smoothstep(-0.01, 0.05, n);\n"
    "      sum += (1.25 + 0.07 * blur) * fades * (0.46 * body + (0.80 * faint.x * exp(-d1 * d1) + 0.60 * faint.y * exp(-d2 * d2)) * smoothstep(0.22 - even, 0.72 + even, puff));\n"
    "    }\n"
    "  }\n"
    "  vec3 colour = vec3(0.50, 0.88, 0.87) * (1.0 - exp(-0.85 * sum));\n"
    "  gl_FragColor = vec4(uLight.rgb * colour, 1.0);\n"
    "}\n";

/* The wind over the lake, x on screen. Every ten seconds another one comes up, from the side it blows from, and takes
 * some seconds to do so. It is never even. -1 to 1, 1 = hard to the right. */
static float strength(int turn) {
    static const float turns[8] = { 0.85f, -0.50f, -1.0f, 0.35f, 0.95f, -0.80f, 0.45f, -0.65f };
    return turns[(turn + 8) & 7];
}
static float lake_wind(float seconds, float x) {
    enum { TURN = 10 };
    int turn;
    float to, in, way;
    if (seconds < 0) seconds = 0;
    turn = (int)(seconds / TURN);
    to = strength(turn);
    way = (to > 0 ? x : 320 - x) / 200.0f;                  /* seconds until it is there */
    way = way < 0 ? 0 : way > 3 ? 3 : way;
    in = (seconds - turn * TURN - way) / 4.5f;
    in = in < 0 ? 0 : in > 1 ? 1 : in * in * (3 - 2 * in);
    to = strength(turn - 1) + (to - strength(turn - 1)) * in;
    x *= 0.006f;
    return to * (0.85f + 0.20f * sinf(seconds * 1.3f - x) + 0.13f * sinf(seconds * 2.9f - 2 * x + 1)) + 0.08f * sinf(seconds * 0.7f + x);
}
/* A tendril is made of what left the water one after another, and each bit has gone with the wind since then. So a
 * change of wind goes up in it as a bend. lean[0] = at the water, lean[count - 1] = at the top, 1 = as far as it is high. */
static void lake_leans(float seconds, float x, float *lean, int stride, int count) {
    enum { STEPS = 60 };
    const float rises = 6.0f, step = rises / STEPS;         /* so many seconds to the top */
    float gone[STEPS + 1];
    int i;
    gone[0] = 0;
    for (i = 0; i < STEPS; i++) gone[i + 1] = gone[i] + lake_wind(seconds - (i + 0.5f) * step, x) * step;
    for (i = 0; i < count; i++) {
        float age = powf(i / (count - 1.0f), 1.25f) * STEPS;            /* it rises slower and slower */
        int at = age >= STEPS ? STEPS - 1 : (int)age;
        lean[i * stride] = 0.15f * (gone[at] + (gone[at + 1] - gone[at]) * (age - at));
    }
}
/* How far it has carried what drifts. */
static float lake_drift(unsigned time) {
    static unsigned last;
    static float gone;
    if (time > last && time - last < 50) gone += lake_wind(time * 0.02f, 160) * (time - last) * 0.02f;
    last = time;
    return gone;
}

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
        if (!y && x == CELLS - 1) c[0] = steam->wide < 24 ? 6 : steam->wide < 34 ? 2.5f : 0;     /* small = far */
        if (y || x >= steam->count) continue;
        c[0] = steam->x[x];
        c[1] = steam->wide;
        c[2] = steam->seed[x] / 10.0f;
        c[3] = steam->foot;
    }
    for (y = 0; y < steam->count && y < CELLS - 1; y++)     /* below them one line for each: how it leans */
        lake_leans(time * 0.02f, steam->x[y], &cells[buffer][which][(y + 1) * CELLS * 4], 4, CELLS);
    table->bend = cells[buffer][which];
    table->w = table->h = CELLS;
    table->changed = 1;
    SetLightField(p);
    p->soft = 1;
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

/* The surface of the lake. The still picture has the mirror image of all that stands in it painted in; here that
 * image is bent by waves. A line on the screen is a distance: `near` is how large things are there, as for the mist.
 * Steep water shows the deep instead of the sky. gl_TexCoord[0].xy is the place in the picture; uFrom the camera, and
 * the time; uFumes one tendril in each cell, then the shore, the first and the last line, then the deep, then the light. */
static const char k_water[] =
    "#version 120\n"
    "uniform sampler2D uScene, uFumes;\n"
    "uniform vec4 uShown, uFrom;\n"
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
    "  for (int i = 0; i < 16; i++) {\n"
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
    enum { CELLS = 32, TENDRILS = 16 };
    static LightProgram shader = { .fragment = k_water };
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
        c[19][0] = lake_wind(time * 0.02f, 160);
        c[19][2] = lake_drift(time);
    }
    for (i = 0; i < 3; i++) c[17][i] = lake->deep[i] / 255.0f;
    table->bend = cells[buffer];
    table->w = CELLS;
    table->h = 1;
    table->changed = 1;
    SetHaze(p);
    p->shader = &shader;
    p->fumes = table;
    p->l = -4096;
    p->r = 4096;
    p->t = lake->line + down;
    if (p->t < -200) p->t = -200;
    p->seen = lake->also == ALSO_WATER ? 1 : lake->line + down - 4;
    p->b = 4096;
    p->cell = 1;
    p->x = camX;
    p->time = time * 0.02f;
    AddPrim(ot, p);
}

/* Ribbons of smoke that drift. They hang in a pattern of cells which never shows: each has its own place, bend and
 * length. gl_TexCoord[0].xy is the place in the smoke, WIDE how thick a ribbon is. */
#define WISPS(wide, across, along) \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    "const float WIDE = " wide ", ACROSS = " across ", ALONG = " along ";\n" \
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
    static LightProgram shaders[3] = {
        { .fragment = WISPS("7.0", "250.0", "210.0") }, { .fragment = WISPS("15.0", "340.0", "330.0") }, { .fragment = WISPS("52.0", "900.0", "760.0") } };
    static LightPacket packets[2][3];
    static float still[4 * 4 * 4];
    static SurfaceTable air = { .bend = still, .w = 4, .h = 4 };
    int i, gusts = vapour_gusts_wanted();
    LightPacket *p = &packets[buffer][w->size];
    if (still[0] != gusts) {
        for (i = 0; i < 4 * 4 * 4; i++) still[i] = gusts;
        air.changed = 1;
    }
    SetLightField(p);
    p->soft = 1;
    p->shader = &shaders[w->size];
    p->flow = &air;
    p->cell = 1024.0f / air.w;
    p->offX = p->offY = -0.5f;
    p->x = x;
    p->y = y;
    p->time = time * 0.02f;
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
    "vec3 scene(vec2 at) { vec2 uv = (at + uShown.xy) / uShown.zw; return texture2D(uScene, vec2(uv.x, 1.0 - uv.y)).rgb; }\n"
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  vec4 light = texture2D(uFumes, vec2(0.5));\n"
    "  vec3 here = scene(at);\n"
    "  float yellow = smoothstep(0.10, 0.26, here.r - here.b), t = uFrom.z;\n"
    "  float x = at.x + uFrom.x + 2000.0, y = at.y + uFrom.y;\n"
    "  float lane = 1.0 + 0.35 * cloud(vec2(x * 0.045, 2.0));\n"           /* not all of it equally fast */
    "  float fine = cloud(vec2(x * 0.30, y * 0.034 - t * 1.0 * lane)), wide = cloud(vec2(x * 0.075 + 7.0, y * 0.018 - t * 0.55 * lane));\n"
    "  vec3 seen = scene(at + vec2(1.2 * (wide - 0.5), 5.0 * (fine - 0.5)) * yellow);\n"
    "  float bright = 0.26 * smoothstep(0.50, 0.95, fine) + 0.75 * smoothstep(0.50, 0.90, wide), dark = 0.42 * smoothstep(0.50, 0.12, wide);\n"
    "  gl_FragColor = vec4(mix(here, seen * (1.0 - dark) + light.rgb * bright * 0.55, yellow), 1.0);\n"
    "}\n";

void vapour_falls(const VapourFalls *f, int x, int down, unsigned time, void *ot, int buffer) {
    static LightProgram shader = { .fragment = k_falls };
    static HazePacket packets[2];
    static float cells[2][4 * 4 * 4];
    static SurfaceTable tables[2];
    HazePacket *p = &packets[buffer];
    SurfaceTable *table = &tables[buffer];
    int i;
    for (i = 0; i < 4 * 4 * 4; i += 4) {
        cells[buffer][i] = f->r / 255.0f;
        cells[buffer][i + 1] = f->g / 255.0f;
        cells[buffer][i + 2] = f->b / 255.0f;
    }
    table->bend = cells[buffer];
    table->w = table->h = 4;
    table->changed = 1;
    SetHaze(p);
    p->shader = &shader;
    p->fumes = table;
    p->l = -4096;
    p->r = 4096;
    p->t = f->top + down;
    p->b = 4096;
    p->seen = p->t - 4;
    p->cell = 256;
    p->x = x;
    p->y = -down;
    p->time = time * 0.02f;
    AddPrim(ot, p);
}

/* What makes the far things large: clouds that hang so low that their tops are in them, and haze where the lake ends.
 * Both hardly move. */
static const char k_sky[] =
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
    "  vec4 lines = texture2D(uFlow, vec2(0.5));\n"
    "  float x = gl_TexCoord[0].x - 160.0, y = gl_TexCoord[0].y, t = uLight.w;\n"
    "  float sum = 0.0, down = y / lines.x;\n"
    "  if (down < 1.35) {\n"
    "    float far = 1.0 / (1.25 - 0.62 * clamp(down, -0.6, 1.35));\n"          /* the lower, the further: smaller and flatter */
    "    vec2 p = vec2(x * 0.0100, y * 0.034) * far + vec2(4000.0 - lines.z * 0.10, 9.0);\n"
    "    vec2 q = p + 0.7 * vec2(cloud(p * 1.7 + t * 0.010), cloud(p * 1.7 + vec2(7.7, -t * 0.013)));\n"
    "    float puff = 0.55 * cloud(q * 1.3) + 0.29 * cloud(q * 3.1 + 3.1) + 0.13 * cloud(q * 7.0) + 0.03 * cloud(q * 15.0);\n"
    "    sum = 0.62 * smoothstep(0.34 + 0.22 * max(down, 0.0), 0.88, puff) * smoothstep(1.35, 0.60, down);\n"
    "  }\n"
    "  float off = (y - lines.y) / (y < lines.y ? 26.0 : 8.0);\n"
    "  if (abs(off) < 2.5) sum += exp(-off * off) * (0.16 + 0.42 * cloud(vec2(x * 0.011 - t * 0.015, 3.0 + y * 0.03)));\n"
    "  gl_FragColor = vec4(uLight.rgb * (1.0 - exp(-1.3 * sum)), 1.0);\n"
    "}\n";

void vapour_sky(const VapourLake *lake, int camX, unsigned time, void *ot, int buffer) {
    static LightProgram shader = { .fragment = k_sky };
    static LightPacket packets[2];
    static float lines[2][4 * 4 * 4];
    static SurfaceTable tables[2];
    LightPacket *p = &packets[buffer];
    SurfaceTable *table = &tables[buffer];
    int i;
    for (i = 0; i < 4 * 4 * 4; i += 4) {
        lines[buffer][i] = lake->sky;
        lines[buffer][i + 1] = lake->shore - 9;
        lines[buffer][i + 2] = time * 0.02f * 0.5f + 0.4f * lake_drift(time);     /* high up it blows on */
    }
    table->bend = lines[buffer];
    table->w = table->h = 4;
    table->changed = 1;
    SetLightField(p);
    p->soft = 1;
    p->shader = &shader;
    p->flow = table;
    p->cell = 256;
    p->offX = p->offY = -0.5f;
    p->x = camX * 0.02f;                /* the picture behind stands still; these all but */
    p->y = 0;
    p->time = time * 0.02f;
    p->r = lake->r * 0.0095f;
    p->g = lake->g * 0.0095f;
    p->b = lake->b * 0.0095f;
    AddPrim(ot, p);
}
