#include "budget.h"
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <SDL2/SDL.h>
#include "port_runtime.h"
#include "air.h"
#include "evil.h"
#include "flakes.h"
#include "grains.h"
#include "ground.h"
#include "lake.h"
#include "mist.h"
#include "beams.h"
#include "clouds.h"
#include "panel.h"

extern void AddPrim(void *ot, void *p);
static int s_on = 1, s_fire, s_psx, s_forced = -2;
static int s_light = 100, s_wake = 100, s_flap = 100;

/* What a test asks for with PORT_VAPOUR: -1 = nothing. */
static int forced(void) {
    if (s_forced == -2) {
        const char *test = getenv("PORT_VAPOUR");
        s_forced = test ? atoi(test) : -1;
    }
    return s_forced;
}

int vapour_wanted(int among) {
    if (among && port_psx_effects()) return 0;
    return !evil_classic() && (forced() >= 0 ? s_forced : !evil_test_plain() && s_on);
}

int vapour_fire_wanted(void) {
    return !port_psx_effects() && !evil_classic() && forced() && (panel_asked() || (s_fire && (s_forced > 0 || !evil_test_plain())));
}


const VapourPlace *vapour_elsewhere(int level, int stage) { return panel_place(level, stage); }

/* A wave focuses light along its direction d. The area of a small patch
 * after refraction is the determinant of the sum of these deformations.
 * Give each fold a soft core rather than letting its brightness diverge. */
static const char k_mist[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    "vec3 wave(vec2 p, vec2 d, float phase) {\n"
    "  d = normalize(d);\n"
    "  return sin(dot(p,d) + phase) * vec3(d.x*d.x, d.y*d.y, d.x*d.y);\n"
    "}\n"
    "float focus(vec2 p, float t) {\n"
    "  vec3 h = wave(p, vec2(5,2), t) * 0.86\n"
    "         + wave(p*1.18, vec2(2,-6), -1.5*t) * 0.75\n"
    "         + wave(p*0.73, vec2(2,-3), 0.5*t) * 0.58\n"
    "         + wave(p*1.64, vec2(4,5), -0.7*t) * 0.32;\n"
    "  float area = abs((1.0-h.x)*(1.0-h.y)-h.z*h.z);\n"
    "  return 1.0/(1.0+5.0*area*area);\n"
    "}\n"
    AIR_NOISE
    "vec3 vapour(vec2 p, float t, vec3 colour, vec4 air) {\n"
    "  p -= 0.35 * air.xy;\n"
    "  p += vec2(-0.12,0.07)*t;\n"
    "  vec2 drift = vec2(cloud(p*0.8+t*0.06),cloud(p*1.2-t*0.1));\n"
    "  p += drift + 0.15*vec2(cloud(p*3.1),cloud(p*3.7+drift));\n"
    "  float density = smoothstep(0.14,0.8,0.50*cloud(p)+0.29*cloud(p*2.3)\n"
    "                      +0.15*cloud(p*5.8)+0.06*cloud(p*13.0));\n"
    "  float light = focus(p*3.8,t) + 0.35*focus(p.yx*7.6,-t*1.23);\n"
    "  vec3 tint = mix(colour, colour*vec3(1.4,1.0,0.86),drift.x);\n"
    "  float wake = max(air.z, 0.0) + 0.45*abs(air.w);\n"
    "  return tint * (density * (0.76 + 0.16*light) + wake * (0.65 + 0.15*light));\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy * vec2(0.016,0.019);\n"
    "  vec4 air = texture2D(uFlow, gl_TexCoord[0].zw);\n"
    "  gl_FragColor = vec4(vapour(p, uLight.w, uLight.rgb, air) * min(1.0 + air.z, 1.0), 1.0);\n"
    "}\n";

/* Fog that lies on the floors: only where the air has it, with puffs that belong to the level and hardly move. */
static const char k_fog[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    "uniform vec4 uSize;\n"
    AIR_NOISE
    "void main() {\n"
    "  vec4 air = texture2D(uFlow, gl_TexCoord[0].zw);\n"
    "  if (air.z < 0.02) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"    /* `thick` would be 0 */
    "  float t = uLight.w * 0.25;\n"
    "  vec2 p = gl_TexCoord[0].xy * vec2(0.030,0.052) / uSize.x - clamp(air.xy*0.15, -0.08, 0.08);\n"
    "  p += 0.9 * vec2(cloud(p*0.7+vec2(t*0.5,0)), cloud(p*0.9+vec2(7,-t*0.4)));\n"
    "  float puffs = 0.52*cloud(p-vec2(t*0.6,0)) + 0.30*cloud(p*2.2+t*vec2(0.3,0.4)) + 0.18*cloud(p*4.9-vec2(t,0));\n"
    "  float thick = smoothstep(0.05, 0.95, max(air.z, 0.0) * (0.35 + 1.5*puffs));\n"
    "  gl_FragColor = vec4(uLight.rgb * thick * (0.72 + 0.55*puffs + 0.25*abs(air.w)), 1.0);\n"
    "}\n";

/* That of the Castle: thicker, in folds that curl into each other and slowly turn. */
static const char k_swirling[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    "uniform vec4 uSize;\n"
    AIR_NOISE SWIRL
    "void main() {\n"
    "  vec4 air = texture2D(uFlow, gl_TexCoord[0].zw);\n"
    "  if (air.z < 0.02) { gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0); return; }\n"
    "  float t = uLight.w;\n"
    "  vec2 p = gl_TexCoord[0].xy * vec2(0.022,0.044) / uSize.x - clamp(air.xy*0.20, -0.12, 0.12);\n"
    "  vec3 fold = swirl(p + vec2(t*0.10, 0.0), t*1.8);\n"
    "  vec2 fine = p * 3.1 + 1.5 * fold.yz + vec2(t*0.12, 0.0);\n"
    "  float puff = smoothstep(0.20, 0.78, 0.64*fold.x + 0.24*cloud(fine) + 0.12*cloud(fine*2.3)), thick = smoothstep(0.04, 0.80, max(air.z, 0.0) * (0.45 + 1.5*puff));\n"
    "  gl_FragColor = vec4(uLight.rgb * thick * (0.55 + 1.05*puff + 0.5*max(-fold.y, 0.0) + 0.25*abs(air.w)), 1.0);\n"
    "}\n";

/* Hot air bends the light that goes through it, by how much its heat changes from here to there. Smoke covers
 * what is behind it, in whole pixels of the game, and stays with the level; fire below it lights it. */
static const char k_haze[] =
    "#version 120\n"
    "uniform sampler2D uScene, uFumes;\n"
    "uniform vec4 uShown, uFrom, uTint;\n"
    AIR_NOISE
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy, uv = gl_TexCoord[0].zw, one = 1.0/uTint.xy;\n"
    "  vec2 level = at + uFrom.xy;\n"
    "  vec2 dot = floor(level) + 0.5;\n"
    "  vec2 low = uv + (dot-level)/uTint.z*one;\n"
    "  vec2 there = texture2D(uFumes, low).xy;\n"
    "  float heat = texture2D(uFumes, uv).x;\n"
    "  if (heat < 0.01 && there.y < 0.02) discard;\n"
    "  vec2 slope = vec2(texture2D(uFumes, uv+vec2(one.x,0)).x - texture2D(uFumes, uv-vec2(one.x,0)).x,\n"
    "                    texture2D(uFumes, uv+vec2(0,one.y)).x - texture2D(uFumes, uv-vec2(0,one.y)).x);\n"
    "  float t = uFrom.z;\n"
    "  vec2 rise = vec2(cloud(vec2(level.x*0.16, level.y*0.10+t*0.22)), cloud(vec2(level.x*0.16+7.0, level.y*0.10+t*0.26))) - 0.5;\n"
    "  vec2 bend = (slope*3.0 + rise*3.2*min(heat*1.6,1.0)) * smoothstep(0.02,0.35,heat);\n"
    "  bend = clamp(bend, -4.0, 4.0);\n"
    "  vec2 from = (at + uShown.xy + bend) / uShown.zw;\n"
    "  vec3 seen = texture2D(uScene, vec2(from.x, 1.0-from.y)).rgb;\n"
    "  if (there.y == 0.0) { gl_FragColor = vec4(seen, 1.0); return; }\n"
    "  vec2 q = dot*0.060 + vec2(0, t*0.05);\n"
    "  q += 0.55*vec2(cloud(q*1.7+vec2(t*0.012,0)), cloud(q*1.7+vec2(5.2,t*0.015)));\n"        /* curls in curls */
    "  float puff = 0.55*cloud(q) + 0.30*cloud(q*2.3+3.1) + 0.15*cloud(q*4.9);\n"
    "  float above = 0.55*cloud(q-vec2(0,0.35)) + 0.30*cloud((q-vec2(0,0.35))*2.3+3.1) + 0.15*cloud(q*4.9);\n"
    "  float cover = 1.0 - exp(-3.2*there.y*(0.12 + 1.9*smoothstep(0.30, 0.72, puff)));\n"
    "  float glow = 0.0, shape = clamp(0.5 + 2.2*(puff - above), 0.0, 1.0);\n"                                /* the flame is below it */
    "  glow += 0.30*texture2D(uFumes, low + vec2(0,6)/uTint.z*one).x;\n"
    "  glow += 0.28*texture2D(uFumes, low + vec2(0,16)/uTint.z*one).x;\n"
    "  glow += 0.24*texture2D(uFumes, low + vec2(0,30)/uTint.z*one).x;\n"
    "  glow += 0.18*texture2D(uFumes, low + vec2(0,48)/uTint.z*one).x;\n"
    "  vec3 colour = mix(vec3(0.19,0.20,0.23), vec3(0.31,0.265,0.235), smoothstep(0.0,0.12,glow)) * (0.6 + 0.8*shape);\n"
    "  colour += vec3(0.50,0.17,0.03) * smoothstep(0.12,0.85,glow) * (1.25 - 0.8*shape);\n"
    "  gl_FragColor = vec4(mix(seen, colour, cover*0.80), 1.0);\n"
    "}\n";

static void haze(const VapourField *f, const Mist *mist, void *ot, int buffer) {
    static LightProgram shader = { .fragment = k_haze, .name = "shimmer" };
    static HazePacket packets[2];
    HazePacket *p = &packets[buffer];
    p->fumes = mist_fumes(&p->l, &p->t, &p->r, &p->b);
    if (!p->fumes) return;
    SetHaze(p);
    p->air = 1;
    p->shader = &shader;
    p->cell = mist->cell;
    p->offX = mist->offX;
    p->offY = mist->offY;
    p->x = f->x;
    p->y = f->y;
    p->time = f->time;
    AddPrim(ot, p);
}

/* With what the player set. */
static VapourField as_set(const VapourField *source) {
    VapourField field = *source;
    int i;
    /* That was set for Soar Head. A place among the walls has its own strength. */
    int light = source->place->among ? 100 : s_light;
    field.r = source->r * light / 100;
    field.g = source->g * light / 100;
    field.b = source->b * light / 100;
    if (source->place->wind.every == VAPOUR_WEATHER) field.windX = (int)(source->windX * air_wind(source->time * 0.02f, 160));
    int stir = source->place->stir < 0 ? 0 : source->place->stir ? source->place->stir : 100;
    field.count = 0;
    for (i = 0; i < source->count; i++) {
        Puff p = source->puffs[i];
        p.dx = (short)roundf(p.dx * (s_wake * stir / 10000.0f));
        p.dy = (short)roundf(p.dy * (s_wake * stir / 10000.0f));
        p.flap = (short)roundf(p.flap * (s_flap * stir / 10000.0f));
        p.burst = (short)(p.burst * stir / 100);
        if (p.dx || p.dy || p.flap || p.burst) field.puffs[field.count++] = p;
    }
    return field;
}
/* The console's light is for Soar Head only, or where a test wants it. */
static int psx_style(const VapourField *f) {
    if (port_psx_effects()) return !f->place->among;
    return s_forced >= 0 ? s_forced == 2 : s_psx && !f->place->among;
}

static void grain_air(float x, float y, float *dx, float *dy) { mist_speed(x, y, dx, dy); }
/* Snow goes through small whirls besides, less where the air stands still. */
static void snow_air(float x, float y, float *dx, float *dy) {
    float ax, ay, much;
    mist_speed(x, y, dx, dy);
    much = fabsf(*dx) + fabsf(*dy);
    much = much > 0.6f ? 1 : much / 0.6f;
    flakes_whirl(x, y, &ax, &ay);
    *dx += ax * much;
    *dy += ay * much;
}
/* It bounces off whoever stands there, a little. They are as in the rain (woods.c). */
static VapourBody standing[BODIES];
static int standingCount, standingX, standingY;
static int off_bodies(float *x, float *y, float *dx, float *dy) {
    int i;
    for (i = 0; i < standingCount; i++) {
        const VapourBody *b = &standing[i];
        float wide, high, u, v, far, size;
        air_body(b, &wide, &high);
        u = (*x - standingX - b->x - b->w * 0.5f) / wide;
        v = (*y - standingY - b->y - b->h * 0.5f) / high;
        far = u * u + v * v;
        if (far >= 1) continue;
        if (far < 0.01f) v = -0.1f, far = 0.01f + u * u;
        far = sqrtf(far);
        *x += u / far * wide * (1 - far);
        *y += v / far * high * (1 - far);
        u /= wide;
        v /= high;
        size = sqrtf(u * u + v * v);
        far = (*dx * u + *dy * v) / size;                   /* so fast into it */
        if (far < 0) {
            *dx -= 1.5f * far * u / size;
            *dy -= 1.5f * far * v / size;
        }
        return 1;
    }
    return 0;
}

int vapour_test_counters(void) {
    static int asked = -1;
    if (asked < 0) asked = getenv("PORT_VAPOUR_COUNTERS") != 0;
    return asked;
}

/* For tools/check_vapour.py: one line a step, with sums of the air and of the grains. */
static void write_sums(const VapourField *f, const Mist *mist) {
    static FILE *to;
    static int tried;
    static unsigned step;
    const unsigned char *b = (const unsigned char *)mist->table.bend;
    unsigned air = 2166136261u, loose = air;
    int i, x, y, size = mist->table.w * mist->table.h * 4 * (int)sizeof(float);
    if (!tried) {
        const char *name = getenv("PORT_VAPOUR_SUMS");
        tried = 1;
        if (name) to = fopen(name, "w");
    }
    if (!to || step == f->time) return;
    step = f->time;
    for (i = 0; i < size; i++) air = (air ^ b[i]) * 16777619u;
    for (i = 0; grains_at(i, &x, &y); i++) loose = ((loose ^ (unsigned)x) * 16777619u ^ (unsigned)y) * 16777619u;
    fprintf(to, "%u %08x %08x %d %d\n", step, air, loose, f->count, f->fireCount);
    fflush(to);
}

/* Who asks first in a step has the air computed. */
static float air_took;
static Mist *air_now(const VapourField *f) {
    BUDGET(BUDGET_FLUID);
    static unsigned step;
    Uint64 from = SDL_GetPerformanceCounter();
    Mist *mist = mist_flow(f);
    if (step != f->time) air_took = (SDL_GetPerformanceCounter() - from) * 1000.0f / SDL_GetPerformanceFrequency();
    step = f->time;
    return mist;
}

Mist *mist_now(const VapourField *source) {
    VapourField field = as_set(source);
    return air_now(&field);
}

/* Grains, in front of the ground. They go on by one step with the air. */
void vapour_front(const VapourField *source, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static DotPacket packets[2];
    static Dot dots[2][GRAINS_MOST * 2];
    static unsigned step;
    const VapourPlace *place = source->place;
    VapourField field = as_set(source);
    DotPacket *p = &packets[buffer];
    Mist *mist;
    Uint64 from;
    if (psx_style(source)) return;
    mist = air_now(&field);
    if (!mist) return;
    from = SDL_GetPerformanceCounter();
    if (step != field.time || !grains_at(0, &(int){ 0 }, &(int){ 0 })) {
        BUDGET(BUDGET_FLUID);
        GrainAir air = { place->flakes ? snow_air : grain_air, ground_blocked, place->flakes ? off_bodies : 0, 0, 0, 0, 0,
                         field.windX / 256.0f, field.windY / 256.0f, place->large };
        standingCount = place->flakes ? lake_bodies(standing) : 0;
        standingX = field.x;
        standingY = field.y;
        if (place->flakes) flakes_step(field.time);
        mist_area(&air.l, &air.t, &air.r, &air.b);
        if (step + 1 != field.time) grains_reset();
        grains_step(&air, place->grains, ((place->grains != VAPOUR_MOTES && place->grains != VAPOUR_FINE) || vapour_beams_wanted()) && (place->grains != VAPOUR_POLLEN || vapour_also_wanted()) ? place->grainCount : 0);
        panel_time(air_took, (SDL_GetPerformanceCounter() - from) * 1000.0f / SDL_GetPerformanceFrequency());
        step = field.time;
    }
    write_sums(&field, mist);
    SetDots(p);
    p->count = 0;
    p->dots = dots[buffer];
    if (place->grains == VAPOUR_MOTES || place->grains == VAPOUR_FINE) beams_motes(dots[buffer], grains_motes(dots[buffer], GRAINS_MOST, field.x, field.y), buffer);
    else p->count = grains_dots(dots[buffer], GRAINS_MOST * 2, field.x, field.y, field.lit, place->flakes);
    p->level = 1;
    if (p->count) AddPrim(ot, p);
    haze(&field, mist, ot, buffer);             /* behind the grains, in front of the ground */
}

void vapour_render(const VapourField *source, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    VapourField field = as_set(source);
    const VapourField *f = &field;
    static float travelX, travelY;
    static unsigned step;
    Mist *mist;
    if (psx_style(source)) {
        vapour_grid(f, ot, buffer);
        return;
    }
    if (!(f->r | f->g | f->b)) return;
    static LightProgram shader = { .fragment = k_mist, .name = "mist" }, on_floors = { .fragment = k_fog, .name = "fog" }, swirling = { .fragment = k_swirling, .name = "swirling fog" };
    static LightPacket packets[2];
    LightPacket *p = &packets[buffer];
    SetLightField(p);
    p->shader = f->foggy ? f->place->level == 20 ? &swirling : &on_floors : &shader;
    p->level = p->down = f->place->among;
    mist = air_now(f);
    if (!mist) return;
    write_sums(f, mist);
    p->flow = &mist->table;
    p->cell = mist->cell;
    p->offX = mist->offX;
    p->offY = mist->offY;
    p->x = f->x / 8.0f;
    p->y = f->y / 8.0f;
    if (f->place->among) {              /* it goes with the level, and with the wind */
        if (step != f->time) {
            travelX += f->windX / 256.0f;
            travelY += f->windY / 256.0f;
        }
        step = f->time;
        p->x = f->x - travelX;
        p->y = f->y - travelY;
    }
    p->only = (SheetBox){ 0, 0, 0, 0 };
    if (f->foggy && !mist_foggy(&p->only)) return;
    p->time = f->clock / 256.0f * 0.012f;
    p->grow = f->foggy ? f->place->fogSize / 100.0f : 0;
    if (f->foggy && f->place->fogSpeed) p->time *= f->place->fogSpeed < 0 ? 0 : f->place->fogSpeed / 100.0f;
    p->r = f->r / 255.0f;
    p->g = f->g / 255.0f;
    p->b = f->b / 255.0f;
    AddPrim(ot, p);
}

static void style_text(char *out, unsigned size) {
    snprintf(out, size, "%s", s_psx ? "PSX" : "PC");
}
static void light_text(char *out, unsigned size) {
    static const char *const names[] = { "LOW", "MEDIUM", "HIGH" };
    snprintf(out, size, "%s", names[light_detail]);
}
static void grid_text(char *out, unsigned size) {
    int w = 64 << mist_settings.resolution;
    snprintf(out, size, "%dX%d", w, w / 2);
}

static const PortSetting k_settings[] = {
    { "vapour", &s_on, 0, 1, "moving light in the mist of Soar Head, part one",
      SETTING_PICTURE, "MIST LIGHT", "MOVING LIGHT IN THE MIST OF SOAR HEAD, PART ONE",
      .looks = 1, .locked = evil_locked, .play = EVIL_PART },
    { "fire_smoke", &s_fire, 0, 1, "what burns heats the air: smoke that curls, and shimmering",
      SETTING_PICTURE, "FIRE SMOKE", "WHAT BURNS HEATS THE AIR: SMOKE, AND SHIMMERING ABOVE IT",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "lake_mist", &lake_on, 0, 1, "long clouds that drift over the lake of Ynt Eggs and steam that rises from it, in the place of the level's own",
      SETTING_PICTURE, "LAKE CLOUDS", "YNT EGGS: LONG CLOUDS THAT DANCE IN THE WIND",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "deep_places", &lake_also, 0, 1, "clouds, mist, smoke and water in Monkey Shrines, Sno, the hot dog factory, Ynt Death Garden, Ynt Weeds, Monk Rushmore, Soar Head and Worm Graveyard",
      SETTING_PICTURE, "DEEP PLACES", "CLOUDS, MIST AND WATER IN EIGHT LEVELS. THOSE BEHIND THIS MENU SHOW THEM TOO",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_FIXED },
    { "depth_haze", &depth_haze, 0, 1, "a little haze between the far layers of each level, in the colour of what is furthest",
      SETTING_PICTURE, "DEPTH HAZE", "A LITTLE HAZE BETWEEN WHAT IS NEAR AND WHAT IS FAR",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "lighting", &lighting, 0, 1, "better light: Evil Engine #9 and Shards have light that throws real shadows, and Ynt Death Garden is brighter",
      SETTING_PICTURE, "BETTER LIGHT", "LIGHT WITH REAL SHADOWS, AND A BRIGHTER GARDEN",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "light_detail", &light_detail, 0, 2, "how finely light and shadows are worked out: 0 = low, 1 = medium, 2 = high",
      SETTING_PICTURE, "LIGHT DETAIL", "HOW FINE LIGHT AND SHADOWS ARE. LOW IS QUICKER", .text = light_text, .looks = 1, .psxText = "OFF", .locked = evil_classic },
    { "far_birds", &far_birds, 0, 1, "now and then a flock of birds passes, far away",
      SETTING_PICTURE, "FAR BIRDS", "NOW AND THEN A FLOCK OF BIRDS PASSES, FAR AWAY",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "mage_storm", &mage_storm, 0, 1, "swirling red clouds behind the Monkey Mage",
      SETTING_PICTURE, "MAGE STORM", "THE MONKEY MAGE LIGHTS UP THE STORM AS HE CASTS A SPELL",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "castle_fog", &castle_fog, 0, 1, "fog on the floors of the Castle, behind its ramparts",
      SETTING_PICTURE, "CASTLE FOG", "FOG LIES BEHIND THE RAMPARTS OF THE CASTLE, AND WHO RUNS THROUGH STIRS IT",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "fire_light", &fire_light, 0, 1, "fire, shots and explosions light what is near them",
      SETTING_PICTURE, "FIRE LIGHT", "FIRE, SHOTS AND EXPLOSIONS LIGHT WHAT IS NEAR THEM",
      .looks = 1, .psxText = "OFF", .locked = evil_locked, .play = EVIL_PART },
    { "fire_light_strength", &light_strength, 0, 200, "strength of that light in percent",
      SETTING_PICTURE, "FIRE LIGHT %", "HOW BRIGHT THAT LIGHT IS", .step = 10, .psxText = "OFF", .locked = evil_classic },
    { "mist_psx", &s_psx, 0, 1, "Soar Head mist (F3): 0 = PC fluid, 1 = PSX grid",
      SETTING_PICTURE, "MIST STYLE", "SOAR HEAD. PC FLUID OR THE PSX LIGHT GRID", "F3",
      .psxText = "PSX", .locked = evil_classic, .text = style_text },
    { "mist_light", &s_light, 0, 200, "light strength in percent",
      SETTING_PICTURE, "MIST LIGHT %", "BRIGHTNESS OF THE MIST", .step = 10, .locked = evil_classic },
    { "mist_wake", &s_wake, 0, 200, "movement strength in percent",
      SETTING_PICTURE, "MIST WAKE %", "HOW MUCH MOVING SPRITES STIR THE MIST", .step = 10, .psxText = "OFF", .locked = evil_classic },
    { "mist_flap", &s_flap, 0, 200, "wingbeat strength in percent",
      SETTING_PICTURE, "WING PUSH %", "HOW HARD WINGS PUSH THE MIST DOWN", .step = 10, .psxText = "OFF", .locked = evil_classic },
    { "mist_grid", &mist_settings.resolution, 0, 2, "PC simulation grid: 0 = 64x32, 1 = 128x64, 2 = 256x128",
      SETTING_PICTURE, "PC MIST GRID", "MORE CELLS KEEP FINER DETAILS AND TAKE MORE TIME", .text = grid_text, .psxText = "OFF", .locked = evil_classic },
    { "mist_curl", &mist_settings.curl, 0, 30, "PC curl strength in hundredths",
      SETTING_PICTURE, "PC MIST CURL", "HOW STRONGLY THE WAKE SWIRLS", .step = 2, .psxText = "OFF", .locked = evil_classic },
    { "mist_keep", &mist_settings.fade, 80, 99, "PC wake density retained per step, percent",
      SETTING_PICTURE, "PC MIST KEEP", "HIGHER VALUES LEAVE LONGER TRAILS", .psxText = "OFF", .locked = evil_classic },
    { "mist_passes", &mist_settings.passes, 2, 24, "PC pressure iterations per step",
      SETTING_PICTURE, "PC PRESSURE", "MORE PASSES SPREAD EACH PUSH FURTHER AND COST MORE TIME", .step = 2, .psxText = "OFF", .locked = evil_classic },
};

static const PortSetting *mist_style(void) {
    const PortSetting *p = k_settings;
    while (p->value != &s_psx) p++;
    return p;
}
static int key(int sym) {
    if (sym != SDLK_F3) return panel_key(sym);
    if (port_psx_effects()) { port_log("mist: PSX EFFECTS is on"); return 1; }
    if (host_setting_move(mist_style(), 1)) port_log("mist: %s", s_psx ? "PSX" : "PC");
    return 1;
}
static void frame(void) {
    static int forced = -2;                 /* PORT_LIGHT, for tests */
    if (forced == -2) forced = getenv("PORT_LIGHT") ? atoi(getenv("PORT_LIGHT")) : -1;
    g_lightPixels = 1 + (forced >= 0 && forced <= 2 ? forced : light_detail);
}
static void event(const EvilEvent *e) {
    if (e->what == EVIL_STAGE_START) {
        mist_reset();
        ground_reset();
        grains_reset();
    }
    evil_vapour_event(e);
}
const EvilMod evil_vapour = {
    .name = "vapour", .settings = k_settings, .settingCount = sizeof k_settings / sizeof *k_settings,
    .key = key, .frame = frame, .event = event, .draw_over = panel_draw,
};
