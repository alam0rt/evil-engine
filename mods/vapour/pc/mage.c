/* WIZZ. The red banks of the loading picture turn about the eye of the
 * painted spiral. Draw over the old sky so a missing shader leaves it intact. */
#include "air.h"
#include "budget.h"
extern void AddPrim(void *ot, void *p);

static const char k_storm[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    AIR_NOISE
    "vec2 turn(vec2 p, float angle) {\n"
    "  float c = cos(angle), s = sin(angle);\n"
    "  return mat2(c,s,-s,c)*p;\n"
    "}\n"
    "float bank(vec2 p, float t) {\n"
    "  vec2 warp = vec2(cloud(p+0.13*t), cloud(p+vec2(8.0, -0.11*t))) - 0.5;\n"
    "  p += 0.92*warp;\n"
    "  return 0.54*cloud(p)+0.27*cloud(p*2.13+4.1)+0.13*cloud(p*4.3)+0.06*cloud(p*8.7);\n"
    "}\n"
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  float t = uLight.w, flash = uLight.z;\n"
    "  vec2 p = (at-vec2(160.0,36.0))*vec2(0.010,0.017);\n"
    "  p *= 1.0 + 0.04*flash*(1.0-flash)*4.0;\n"
    "  float r = length(p);\n"
    "  float twist = log(1.0+r*r);\n"
    "  vec2 eddy = vec2(cloud(p*2.1+t*0.08),cloud(p*2.1-7.0-t*0.06))-0.5;\n"
    "  vec2 farBank = turn(p+0.19*eddy, 1.25*twist - 0.105*t);\n"
    "  float farCloud = bank(farBank + 3.7,t);\n"
    "  vec2 nearBank = turn(p+0.13*eddy, 0.72*twist - 0.19*t + 0.23*farCloud);\n"
    "  vec2 curls = turn(p,0.29*twist - 0.14*t)*vec2(3.2,2.1);\n"
    "  float front = bank(nearBank*1.62 + 17.0,t);\n"
    "  float folds = bank(curls+eddy*0.76+vec2(0.04*t,7.0), t);\n"
    "  float billow = smoothstep(0.14,0.81,0.78*farCloud + 0.22*folds + 0.20*(front-0.5));\n"
    "  vec3 sky = mix(vec3(0.045,0.009,0.021),vec3(0.67,0.091,0.035),billow*billow);\n"
    "  sky *= 1.0-0.78*smoothstep(0.39,0.75,0.64*front+0.36*folds);\n"
    "  sky += vec3(0.22,0.026,0.009)*smoothstep(0.38,0.75,folds)*smoothstep(0.26,0.65,farCloud);\n"
    "  sky *= (0.41+0.59*smoothstep(0.08,0.75,r))*(1.0-0.82*smoothstep(56.0,250.0,at.y));\n"
    "  float pulse = max(0.0,1.0-abs(flash-0.64)*6.0);\n"
    "  sky += vec3(0.21,0.11,0.16)*pulse*billow*smoothstep(0.42,0.74,front);\n"
    "  vec2 d = (at-uLight.xy)/74.0;\n"
    "  float glow = flash*exp(-dot(d,d))*(0.15+0.85*folds);\n"
    "  sky += vec3(0.13,0.47,0.19)*glow;\n"
    "  gl_FragColor = vec4(sky,1.0);\n"
    "}\n";

void mage_draw(unsigned time, int spell, int x, int y, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram sky = { .fragment = k_storm, .name = "mage storm" };
    static LightPacket packets[2];
    LightPacket *p = &packets[buffer];
    air_sheet(p, &sky, 0, 0, 0, time);
    p->covers = 1;
    p->pace = air_pace(time, buffer);
    p->r = x;
    p->g = y;
    p->b = spell / 24.0f;
    AddPrim(ot, p);
}
