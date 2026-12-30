/* murk.c -- thick fog that swirls between what is far behind a level and the level itself: the Castle's, as on its loading picture.
 * It lies low and dense and reaches up in wisps, so what is far has no foot, and the furthest is hardly there. Two sheets of
 * folds (SWIRL in clouds.h) go by at two speeds, and the nearer one hides more. */
#include "budget.h"
#include "air.h"
#include "clouds.h"

extern void AddPrim(void *ot, void *p);

/* y is counted from the horizon, down. uSize.x: how thick it is, 1 = all, and 1. */
static const char k_murk[] =
    "#version 120\n"
    "uniform vec4 uLight, uSize;\n"
    AIR_NOISE SWIRL
    "vec4 all = vec4(0.0);\n"
    "void sheet(vec2 p, vec2 size, float fast, float high, float much, float light, float t) {\n"
    "  vec3 fold = swirl(vec2(p.x + t * fast, p.y) / size, t * 1.6);\n"
    "  vec2 fine = p / size.y * vec2(1.3, 2.1) + 1.6 * fold.yz + vec2(t * 0.10, 0.0);\n"
    "  fold.x = 0.62 * fold.x + 0.25 * cloud(fine) + 0.13 * cloud(fine * 2.3 + 4.0);\n"
    "  float y = p.y + 46.0 * fold.z, deep = smoothstep(-high, high * 0.9, y);\n"
    "  float puff = smoothstep(0.22, 0.80, fold.x), cover = much * deep * mix(smoothstep(0.30, 0.72, fold.x), 1.0, 0.55 * deep);\n"
    /* Its folds are lit from above, and it is darker the further down one looks into it. */
    "  vec3 colour = uLight.rgb * light * (0.34 + 1.15 * puff + 0.6 * max(-fold.y, 0.0)) * (1.0 - 0.45 * smoothstep(0.0, 150.0, p.y));\n"
    "  all = mix(all, vec4(colour, 1.0), cover);\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy;\n"
    "  float t = uLight.w, much = uSize.x - 1.0;\n"
    "  if (p.y < -120.0) { gl_FragColor = vec4(0.0); return; }\n"
    "  sheet(p + vec2(300.0, 0.0), vec2(120.0, 52.0), 3.0, 74.0, 0.62 * much, 0.80, t);\n"
    "  sheet(vec2(p.x * 1.35, p.y - 34.0), vec2(74.0, 34.0), 7.0, 58.0, 0.72 * much, 1.0, t);\n"
    "  gl_FragColor = all;\n"
    "}\n";

void vapour_murk(const VapourHalls *v, void *layer, int camX, int camY, int middle, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shader = { .fragment = k_murk, .name = "murk" };
    static LightPacket packets[2];
    enum { HORIZON = 132 };
    const float along = 0.22f, down = 0.06f;
    LightPacket *p = &packets[buffer];
    float y = (camY - middle) * down - HORIZON;
    if (!vapour_fog_wanted(v->level)) return;
    FollowLayer(layer);
    air_sheet(p, &shader, 0, camX * along, y, time);
    FollowLayer(0);
    p->covers = 1;
    p->level = along;
    p->down = down;
    p->pace = air_pace(time, buffer);
    p->grow = 1 + v->murk / 100.0f;
    p->r = v->murkR / 100.0f;
    p->g = v->murkG / 100.0f;
    p->b = v->murkB / 100.0f;
    p->only = (SheetBox){ -9999, (int)(-120 - y) - 1, 9999, 9999 };
    AddPrim(ot, p);
}
