/* =============================================================================
 * air.h  --  what everything that is seen in the air has in common
 * =============================================================================
 * Mist, fog, smoke, steam, clouds and water all have their shapes from the same
 * noise and are moved by the same wind. What is among the level's walls is
 * worked out by flow.c; what is far behind it is only drawn, in lake.c.
 * ========================================================================== */
#ifndef VAPOUR_AIR_H
#define VAPOUR_AIR_H

#include "surface.h"
#include "vapour.h"

/* For a shader: hash() and cloud(), 0 to 1. */
#define AIR_NOISE \
    "uniform sampler2D uNoise;\n" \
    "float hash(vec2 p) {\n" \
    "  vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));\n" \
    "  q += dot(q, q.yzx + 33.33);\n" \
    "  return fract((q.x+q.y)*q.z);\n" \
    "}\n" \
    "float cloud(vec2 p) {\n" \
    "  vec2 a = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n" \
    "  vec4 h = texture2D(uNoise, (a + vec2(256.5, 64.5)) / vec2(1024.0, 512.0));\n"        /* hash() of the four corners: surface.h */ \
    "  return mix(mix(h.x,h.y,f.x),mix(h.z,h.w,f.x),f.y);\n" \
    "}\n"

/* How much the seconds have gained since the picture before this one: 0 while the game is paused. */
float air_pace(unsigned time, int buffer);
float air_cloud(float x, float y);          /* cloud() of the shaders, the same */
/* As floorf(), which is a call in a 32-bit program and too slow for thousands; for what is not larger than a level. */
static inline float air_whole(float x) {
    int n = (int)x;
    return (float)(n - (x < n));
}
float air_wind(float seconds, float x);     /* -1 to 1, x on screen */
/* How far what rises there leans at so many heights, from the bottom to the top. */
void air_leans(float seconds, float x, float *lean, int stride, int count);
float air_drift(unsigned time);             /* how far it has carried what drifts */

/* ---- what is drawn ---- */
/* A table with the same numbers everywhere: for a shader that needs no more of the air. */
typedef struct AirEven { SurfaceTable table; float cells[4 * 4 * 4]; } AirEven;
SurfaceTable *air_even(AirEven *e, float a, float b, float c);
/* All that the sheets of clouds, mist and rain have in common: one pixel for one of the game's, and gl_TexCoord[0].z in the
 * shader goes over 1024 pixels with the middle of the screen at 0.5. x, y: the screen's corner in the pattern. The caller
 * has to set the colour, and AddPrim it. flow = 0: the shader does not look at it. */
void air_sheet(LightPacket *p, LightProgram *shader, SurfaceTable *flow, float x, float y, unsigned time);
/* What was drawn so far, once more, all of it from line `top` on; `seen`: it looks at the picture from that line on. */
void air_glass(HazePacket *p, LightProgram *shader, SurfaceTable *table, int top, int seen, float x, float y, unsigned time);
/* A sprite is as round as its picture allows, from its middle; who stands upright is slimmer. */
void air_body(const VapourBody *b, float *wide, float *high);

#endif
