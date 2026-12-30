/* clouds.h -- shapes of cloud that several shaders draw. uFlow is the wind: lake_breeze(). */
#ifndef VAPOUR_CLOUDS_H
#define VAPOUR_CLOUDS_H
#include "surface.h"
#include "vapour.h"

/* The wind of this step, and that of the one before it, or 0: for LightPacket.before. */
SurfaceTable *lake_breeze(const VapourLake *lake, unsigned time, int camX, const SurfaceTable **before);

/* A squall has caught a roll there: it bends up out of its bed, is drawn out, and whirls into the sky, two strands
 * round each other. dx from where it is caught, leans[] from row 2 of the table; grown = so far up it has got, let = so
 * far up it has let go again. As roll(): how light, and how much it covers. */
#define WHIRL \
    "float leans(float slot, float n) {\n" \
    "  float at = n * 7.0, one = floor(at);\n" \
    "  return mix(texture2D(uFlow, vec2((slot * 8.0 + one + 0.5) / 32.0, 0.625)).x,\n" \
    "             texture2D(uFlow, vec2((slot * 8.0 + min(one + 1.0, 7.0) + 0.5) / 32.0, 0.625)).x, at - one);\n" \
    "}\n" \
    "vec2 whirl(float dx, float up, float high, float w, float thin, float slot, float seed, float t, float grown, float let) {\n" \
    "  float n = up / high;\n" \
    "  if (n > 1.0 || n > grown || up < -thin * 2.0 || abs(dx) > high * 1.1 + w * 5.0) return vec2(0.0);\n" \
    "  float m = max(n, 0.0), u = max(up, 0.0), foot = 3.6 * exp(-u / (w * 0.8));\n"          /* it comes from the right, all but level */ \
    "  float mid = high * 0.5 * (leans(slot, clamp(m - 0.08, 0.0, 1.0)) + leans(slot, clamp(m + 0.08, 0.0, 1.0))) + w * foot;\n" \
    "  mid += w * (1.0 - exp(-u / (w * 1.5))) * ((0.35 + 1.35 * m) * sin(u / w * 0.60 - t * 1.7 + seed) + 1.2 * (cloud(vec2(u / w * 0.5 - t * 0.5, seed)) - 0.5));\n" \
    "  float steep = foot / 0.8, d = (dx - mid) / sqrt(1.0 + steep * steep);\n" \
    "  float wide = mix(thin, w * 1.10, smoothstep(0.0, 0.75, m));\n" \
    "  vec2 p = vec2(d / w * 1.6, (u - t * 20.0) / w * 0.60);\n" \
    "  vec2 curl = vec2(cloud(p * 0.8 + seed), cloud(p * 0.8 + vec2(seed, 7.7))) - 0.5;\n" \
    "  d += wide * curl.x * (0.4 + 0.8 * m);\n" \
    "  float puff = 0.6 * cloud(p * 1.1 + 1.6 * curl) + 0.4 * cloud(p * 2.6 + 1.6 * curl);\n" \
    "  float a = u / w * 0.85 - t * 2.0 + seed * 1.7;\n" \
    "  float d1 = (d - wide * 0.52 * sin(a)) / (wide * 0.50), d2 = (d + wide * 0.58 * sin(a)) / (wide * 0.36), d3 = d / (wide * 1.05);\n" \
    "  float strands = (0.85 * exp(-d1 * d1) + 0.65 * exp(-d2 * d2)) * mix(1.0, smoothstep(0.20, 0.70, puff), smoothstep(0.0, 0.35, m));\n" \
    "  float there = smoothstep(grown, grown - 0.25, n) * smoothstep(let - 0.25, let, n) * smoothstep(1.0, 0.62, n) * smoothstep(-thin * 1.4, 0.0, up);\n" \
    "  return vec2((0.25 + 0.95 * puff) * (0.95 + 0.55 * clamp(-d / wide, -1.0, 1.0) + 0.30 * cos(a)), clamp(0.42 * exp(-d3 * d3) + strands, 0.0, 1.0) * there);\n" \
    "}\n"
/* Folds that curl into each other, drawn out along the wind: noise that is looked up where other noise has pushed it, twice. x = light and
 * dark, yz = how far it was pushed, for the edges. */
#define SWIRL \
    "vec3 swirl(vec2 q, float t) {\n" \
    "  vec2 a = vec2(cloud(q * 0.75 + vec2(t * 0.05, 1.7)), cloud(q * 0.75 + vec2(8.3, -t * 0.04))) - 0.5;\n" \
    "  float turn = 3.4 * (cloud(q * 0.42 + 3.9) - 0.5), c = cos(turn), s = sin(turn);\n" \
    "  vec2 p = q + mat2(c, s, -s, c) * a * 1.7;\n" \
    "  vec2 b = vec2(cloud(p * vec2(1.1, 1.7) + vec2(4.1, t * 0.06)), cloud(p * vec2(1.1, 1.7) + vec2(-t * 0.05, 6.6))) - 0.5;\n" \
    "  p += vec2(b.y, -b.x) * 0.95;\n" \
    "  return vec3(0.68 * cloud(p * vec2(1.2, 2.0)) + 0.32 * cloud(p * vec2(2.4, 3.9) + 2.2), a + 0.6 * b);\n" \
    "}\n"
/* Round heaps of cloud as Monk Rushmore's painted ones: balls that have grown into each other, lit from above. x goes along the bank, up from its
 * line, size = how large a ball is. sea = 1: it is filled below, where it sinks into haze; 0: it floats, and there are gaps. Each ball bobs, and a gust
 * makes it lean over, swell, and tears shreds off its top. How light, and how much it covers. */
#define PUFFS \
    SWIRL \
    "vec2 puffs(float x, float up, float size, float seed, float t, float gust, float sea) {\n" \
    "  if (up > size * 3.7 || (sea < 0.5 && up < -size * 1.9)) return vec2(0.0);\n" \
    "  float wide = size * 1.15;\n" \
    "  vec2 q = vec2(x, up * 1.15) / size + seed;\n" \
    "  vec2 slow = vec2(cloud(q * 0.85 + vec2(0.0, t * 0.07)), cloud(q * 0.85 + vec2(5.2, -t * 0.06))) - 0.5;\n" \
    "  vec3 fold = swirl(q * 0.80, t);\n" \
    "  vec2 curl = fold.yz;\n" \
    "  x += gust * 0.50 * max(up, 0.0) + size * (0.75 * slow.x + 0.30 * curl.x);\n" \
    "  up += size * (0.55 * slow.y + 0.30 * curl.y);\n" \
    "  float cell = floor(x / wide), all = 0.0;\n" \
    "  vec3 n = vec3(0.0);\n" \
    "  for (int j = -2; j < 3; j++) {\n"        /* a ball reaches further than one cell: with fewer it is seen to come and go */ \
    "    float id = cell + float(j), a = hash(vec2(id, seed)), b = hash(vec2(id + 40.0, seed + 3.0));\n" \
    "    float bank = cloud(vec2(id * 0.31, seed + 0.5)), r = size * (0.62 + 0.70 * b * b + 0.40 * bank + 0.10 * gust * sin(t * 2.1 + a * 6.0));\n" \
    "    if (sea < 0.5) r *= smoothstep(0.22, 0.58, bank);\n" \
    "    if (r < 0.8) continue;\n" \
    "    float mid = size * ((bank - 0.5) * (0.6 + 1.7 * sea) + 0.5 * (a - 0.5) + (0.07 + 0.14 * gust) * sin(t * (0.7 + 0.5 * a) + b * 6.3));\n" \
    "    vec2 d = vec2(x - (id + 0.5 + 0.55 * (a - 0.5)) * wide, up - mid) / r;\n" \
    "    if (d.y < 0.0) d.y *= mix(1.35, 0.45, sea);\n" \
    "    float z = max(1.45 - dot(d, d), 0.0) / 1.45, w = z * z * z * z;\n"       /* they melt into one another */ \
    "    all += w;\n" \
    "    n += w * vec3(d, sqrt(z));\n" \
    "  }\n" \
    "  float puff = fold.x;\n" \
    "  float body = all + 0.20 * (puff - 0.5) * smoothstep(0.0, 0.10, all), cover = smoothstep(0.02, 0.22, body);\n" \
    "  n = normalize(n / max(all, 0.001) + vec3(0.70 * curl, 0.25));\n" \
    "  float light = smoothstep(-0.25, 1.0, dot(n, vec3(-0.38, 0.84, 0.38))) * (0.52 + 0.92 * puff);\n" \
    "  float foot = smoothstep(0.85, -0.55, up / size);\n" \
    "  if (sea > 0.5) { light = mix(light, 0.06 + 0.16 * puff, 0.92 * foot); cover = max(cover, smoothstep(-0.2, -0.9, up / size)); }\n" \
    "  else cover *= 0.72 + 0.28 * smoothstep(0.05, 0.40, body);\n" \
    "  float shred = (0.25 + 0.75 * gust) * smoothstep(0.52, 0.85, cloud(vec2(q.x * 0.45 + q.y * 0.5, q.y * 2.2))) * smoothstep(2.4, 0.4, up / size) * smoothstep(-0.8, 0.2, up / size);\n" \
    "  return vec2(mix(0.45, light, cover), max(cover, 0.42 * shred));\n" \
    "}\n"
#endif
