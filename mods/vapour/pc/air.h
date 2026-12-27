/* =============================================================================
 * air.h  --  what everything that is seen in the air has in common
 * =============================================================================
 * Mist, fog, smoke, steam, clouds and water all have their shapes from the same
 * noise and are moved by the same wind. What is among the level's walls is
 * worked out by flow.c; what is far behind it is only drawn, in lake.c.
 * ========================================================================== */
#ifndef VAPOUR_AIR_H
#define VAPOUR_AIR_H

/* For a shader: hash() and cloud(), 0 to 1. */
#define AIR_NOISE \
    "float hash(vec2 p) {\n" \
    "  vec3 q = fract(p.xyx * vec3(.1031,.1030,.0973));\n" \
    "  q += dot(q, q.yzx + 33.33);\n" \
    "  return fract((q.x+q.y)*q.z);\n" \
    "}\n" \
    "float cloud(vec2 p) {\n" \
    "  vec2 a = floor(p), f = fract(p); f = f*f*(3.0-2.0*f);\n" \
    "  return mix(mix(hash(a),hash(a+vec2(1,0)),f.x),\n" \
    "             mix(hash(a+vec2(0,1)),hash(a+vec2(1)),f.x),f.y);\n" \
    "}\n"

/* How much the seconds have gained since the picture before this one: 0 while the game is paused. */
float air_pace(unsigned time, int buffer);
float air_cloud(float x, float y);          /* cloud() of the shaders, the same */
float air_wind(float seconds, float x);     /* -1 to 1, x on screen */
/* How far what rises there leans at so many heights, from the bottom to the top. */
void air_leans(float seconds, float x, float *lean, int stride, int count);
float air_drift(unsigned time);             /* how far it has carried what drifts */

#endif
