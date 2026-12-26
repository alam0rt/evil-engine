#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <SDL2/SDL.h>
#include "port_runtime.h"
#include "evil.h"
#include "mist.h"

extern void AddPrim(void *ot, void *p);
static int s_on = 1, s_psx, s_forced = -2;
static int s_light = 100, s_wake = 100, s_flap = 100;

int vapour_wanted(void) {
    if (s_forced == -2) {
        const char *test = getenv("PORT_VAPOUR");
        s_forced = test ? atoi(test) : -1;
    }
    return !evil_classic() && (s_forced >= 0 ? s_forced : !evil_test_plain() && s_on);
}

/* To try it anywhere: PORT_VAPOUR_EVERYWHERE=1. It is laid over the stage and hides nothing. */
const VapourPlace *vapour_elsewhere(void) {
    static const VapourPlace row = { .r = 46, .g = 58, .b = 66, .depth = 800 };
    const char *test = getenv("PORT_VAPOUR_EVERYWHERE");
    return test && atoi(test) ? &row : 0;
}

/* A wave focuses light along its direction d. The area of a small patch
 * after refraction is the determinant of the sum of these deformations.
 * Give each fold a soft core rather than letting its brightness diverge. */
static const char mist[] =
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
    "vec3 vapour(vec2 p, float t, vec3 colour, vec4 air) {\n"
    "  p -= 0.35 * air.xy;\n"
    "  p += vec2(-0.12,0.07)*t;\n"
    "  vec2 drift = vec2(cloud(p*0.8+t*0.06),cloud(p*1.2-t*0.1));\n"
    "  p += drift + 0.15*vec2(cloud(p*3.1),cloud(p*3.7+drift));\n"
    "  float density = smoothstep(0.14,0.8,0.50*cloud(p)+0.29*cloud(p*2.3)\n"
    "                      +0.15*cloud(p*5.8)+0.06*cloud(p*13.0));\n"
    "  float light = focus(p*3.8,t) + 0.35*focus(p.yx*7.6,-t*1.23);\n"
    "  vec3 tint = mix(colour, colour*vec3(1.4,1.0,0.86),drift.x);\n"
    "  float wake = air.z + 0.45*abs(air.w);\n"
    "  return tint * (density * (0.76 + 0.16*light) + wake * (0.65 + 0.15*light));\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy * vec2(0.016,0.019);\n"
    "  vec4 air = texture2D(uFlow, gl_TexCoord[0].zw);\n"
    "  gl_FragColor = vec4(vapour(p, uLight.w, uLight.rgb, air), 1.0);\n"
    "}\n";

void vapour_render(const VapourField *source, void *ot, int buffer) {
    VapourField field = *source;
    const VapourField *f = &field;
    int i;
    field.r = source->r * s_light / 100;
    field.g = source->g * s_light / 100;
    field.b = source->b * s_light / 100;
    field.count = 0;
    for (i = 0; i < source->count; i++) {
        Puff p = source->puffs[i];
        p.dx = (short)roundf(p.dx * (s_wake / 100.0f));
        p.dy = (short)roundf(p.dy * (s_wake / 100.0f));
        p.flap = (short)roundf(p.flap * (s_flap / 100.0f));
        if (p.dx || p.dy || p.flap) field.puffs[field.count++] = p;
    }
    if (s_forced >= 0 ? s_forced == 2 : s_psx) {
        vapour_grid(f, ot, buffer);
        return;
    }
    static LightProgram shader = { .fragment = mist };
    static LightPacket packets[2];
    LightPacket *p = &packets[buffer];
    SetLightField(p);
    p->shader = &shader;
    p->flow = mist_flow(f, &p->cell);
    p->x = f->x / 8.0f;
    p->y = f->y / 8.0f;
    p->time = f->time * 0.012f;
    p->r = f->r / 255.0f;
    p->g = f->g / 255.0f;
    p->b = f->b / 255.0f;
    AddPrim(ot, p);
}

static void style_text(char *out, unsigned size) {
    snprintf(out, size, "%s", s_psx ? "PSX" : "PC");
}
static void grid_text(char *out, unsigned size) {
    int w = 64 << mist_settings.resolution;
    snprintf(out, size, "%dX%d", w, w / 2);
}

static const PortSetting k_settings[] = {
    { "vapour", &s_on, 0, 1, "moving light in the mist of Soar Head, part one",
      SETTING_PICTURE, "MIST LIGHT", "MOVING LIGHT IN THE MIST OF SOAR HEAD, PART ONE",
      .looks = 1, .locked = evil_locked, .play = EVIL_PART },
    { "mist_psx", &s_psx, 0, 1, "Soar Head mist (F3): 0 = PC fluid, 1 = PSX grid",
      SETTING_PICTURE, "MIST STYLE", "SOAR HEAD. PC FLUID OR THE PSX LIGHT GRID", "F3",
      .locked = evil_classic, .text = style_text },
    { "mist_light", &s_light, 0, 200, "light strength in percent",
      SETTING_PICTURE, "MIST LIGHT %", "BRIGHTNESS OF THE MIST", .step = 10, .locked = evil_classic },
    { "mist_wake", &s_wake, 0, 200, "movement strength in percent",
      SETTING_PICTURE, "MIST WAKE %", "HOW MUCH MOVING SPRITES STIR THE MIST", .step = 10, .locked = evil_classic },
    { "mist_flap", &s_flap, 0, 200, "wingbeat strength in percent",
      SETTING_PICTURE, "WING PUSH %", "HOW HARD WINGS PUSH THE MIST DOWN", .step = 10, .locked = evil_classic },
    { "mist_grid", &mist_settings.resolution, 0, 2, "PC simulation grid: 0 = 64x32, 1 = 128x64, 2 = 256x128",
      SETTING_PICTURE, "PC MIST GRID", "MORE CELLS KEEP FINER DETAILS AND TAKE MORE TIME", .text = grid_text, .locked = evil_classic },
    { "mist_curl", &mist_settings.curl, 0, 30, "PC curl strength in hundredths",
      SETTING_PICTURE, "PC MIST CURL", "HOW STRONGLY THE WAKE SWIRLS", .step = 2, .locked = evil_classic },
    { "mist_keep", &mist_settings.fade, 80, 99, "PC wake density retained per step, percent",
      SETTING_PICTURE, "PC MIST KEEP", "HIGHER VALUES LEAVE LONGER TRAILS", .locked = evil_classic },
    { "mist_passes", &mist_settings.passes, 2, 24, "PC pressure iterations per step",
      SETTING_PICTURE, "PC PRESSURE", "MORE PASSES SPREAD EACH PUSH FURTHER AND COST MORE TIME", .step = 2, .locked = evil_classic },
};

static int key(int sym) {
    if (sym != SDLK_F3) return 0;
    if (host_setting_move(&k_settings[1], 1)) port_log("mist: %s", s_psx ? "PSX" : "PC");
    return 1;
}
static void event(const EvilEvent *e) { if (e->what == EVIL_STAGE_START) mist_reset(); }
const EvilMod evil_vapour = {
    .name = "vapour", .settings = k_settings, .settingCount = sizeof k_settings / sizeof *k_settings,
    .key = key, .event = event
};
