/* looks.h  --  what the filters do, in GLSL. `uv` begins at the top left; `px` counts the game's pixels. */
#ifndef FILTERS_LOOKS_H
#define FILTERS_LOOKS_H

static const char k_vertex[] =
    "#version 130\n"
    "out vec2 uv;\n"
    "void main() { uv = vec2(gl_Vertex.x, 1.0 - gl_Vertex.y) * 0.5 + vec2(0.5, 0.0); gl_Position = gl_Vertex; }\n";

/* uGame: the size in the game's pixels, how many of the window's one has, steps of the game. */
static const char k_common[] =
    "#version 130\n"
    "uniform sampler2D uPicture;\n"
    "uniform vec4 uGame;\n"
    "vec3 at(vec2 p) { p /= uGame.xy; return textureLod(uPicture, vec2(p.x, 1.0 - p.y), 0.0).rgb; }\n"
    "float bright(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }\n"
    "vec3 toLight(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }\n"
    "vec3 toScreen(vec3 c) { c = clamp(c, 0.0, 1.0); return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }\n"
    "float chance(vec2 p) { vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }\n"
    "float cloud(vec2 p) {\n"
    "  vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"
    "  return mix(mix(chance(i), chance(i + vec2(1, 0)), f.x), mix(chance(i + vec2(0, 1)), chance(i + vec2(1, 1)), f.x), f.y);\n"
    "}\n";

static const char k_pixel[] = "in vec2 uv;\nout vec4 result;\n";

/* BT.1886 with a black of 1/200: b = 0.005^(1/2.4) / (1 - 0.005^(1/2.4)), a = (1 - 0.005^(1/2.4))^2.4, less that black.
 * Then from the phosphors of SMPTE C to those of BT.709, which are sRGB's; columns. */
static const char k_true[] =
    "void main() {\n"
    "  vec3 light = (0.75610 * pow(at(uv * uGame.xy) + 0.12355, vec3(2.4)) - 0.005) / 0.995;\n"
    "  light = mat3(0.93954, 0.01777, -0.00162, 0.05018, 0.96579, -0.00437, 0.01028, 0.01643, 1.00599) * light;\n"
    "  result = vec4(toScreen(light), 1.0);\n"
    "}\n";

/* Oklab: Bjorn Ottosson's matrices. */
static const char k_vivid[] =
    "void main() {\n"
    "  vec3 c = toLight(at(uv * uGame.xy));\n"
    "  vec3 m = pow(mat3(0.4122215, 0.2119035, 0.0883025, 0.5363325, 0.6806995, 0.2817188, 0.0514460, 0.1073970, 0.6299787) * c, vec3(1.0 / 3.0));\n"
    "  vec3 lab = mat3(0.2104543, 1.9779985, 0.0259040, 0.7936178, -2.4285922, 0.7827718, -0.0040720, 0.4505937, -0.8086758) * m;\n"
    "  float strength = length(lab.yz);\n"
    "  lab.yz *= 1.0 + 0.28 * smoothstep(0.0, 0.04, strength) * (1.0 - smoothstep(0.08, 0.32, strength));\n"
    "  lab.x = mix(lab.x, smoothstep(0.0, 1.0, lab.x), 0.22);\n"
    "  m = mat3(1.0, 1.0, 1.0, 0.3963378, -0.1055613, -0.0894842, 0.2158038, -0.0638542, -1.2914855) * lab;\n"
    "  c = mat3(4.0767417, -1.2684380, -0.0041961, -3.3077116, 2.6097574, -0.7034186, 0.2309699, -0.3413194, 1.7076147) * (m * m * m);\n"
    "  result = vec4(toScreen(c), 1.0);\n"
    "}\n";

static const char k_tv[] =
    "vec3 seen(vec2 p) { vec3 c = at(p); return c * c; }\n"        /* near enough to light, and quick */
    "vec3 line(float x, float y) {\n"          /* a line of the tube: the beam is wider than high */
    "  vec3 a = seen(vec2(x - 0.6, y)), b = seen(vec2(x, y)), c = seen(vec2(x + 0.6, y));\n"
    "  return a * 0.25 + b * 0.5 + c * 0.25;\n"
    "}\n"
    "void main() {\n"
    "  vec2 d = uv * 2.0 - 1.0;\n"
    "  d *= 1.0 + 0.022 * d.yx * d.yx;\n"
    "  vec2 edge = smoothstep(vec2(1.0), vec2(0.992), abs(d));\n"
    "  vec2 p = (d * 0.5 + 0.5) * uGame.xy;\n"
    "  float row = floor(p.y) + 0.5, off = p.y - row, other = off < 0.0 ? -1.0 : 1.0;\n"
    "  vec3 a = line(p.x, row), b = line(p.x, row + other);\n"
    "  vec3 wide = 0.26 + 0.12 * a, wideB = 0.26 + 0.12 * b;\n"
    "  vec3 c = a * exp(-0.5 * off * off / (wide * wide)) + b * exp(-0.5 * (1.0 - abs(off)) * (1.0 - abs(off)) / (wideB * wideB));\n"
    "  c = mix(seen(p), c * 1.25, smoothstep(2.0, 3.5, uGame.z));\n"       /* too few pixels for lines */
    "  vec3 glow = vec3(0.0);\n"
    "  for (int i = 0; i < 5; i++) { float t = float(i) * 1.2566; glow += seen(p + vec2(cos(t), sin(t)) * (i % 2 == 0 ? 2.5 : 5.0)); }\n"
    "  c += glow * 0.029;\n"
    "  int stripe = int(mod(gl_FragCoord.x, 3.0));\n"
    "  vec3 mask = vec3(stripe == 0, stripe == 1, stripe == 2);\n"
    "  c *= mix(vec3(1.0), 0.72 + 0.84 * mask, 0.55);\n"
    "  c *= 1.45 * (1.0 - 0.16 * dot(d, d) * 0.5);\n"
    "  result = vec4(sqrt(clamp(c, 0.0, 1.0)) * edge.x * edge.y, 1.0);\n"
    "}\n";

static const char k_silent[] =
    "void main() {\n"
    "  float turn = floor(uGame.w / 3.0);\n"         /* some 17 pictures a second */
    "  vec2 p = uv * uGame.xy + (vec2(chance(vec2(turn, 1.0)), chance(vec2(turn, 2.0))) - 0.5) * vec2(0.4, 0.7);\n"
    "  vec3 c = toLight(at(p));\n"
    "  float v = pow(dot(c, vec3(0.10, 0.52, 0.38)), 1.0 / 3.0);\n"
    "  v = mix(v, smoothstep(0.12, 0.80, v), 0.6);\n"
    "  v += (chance(floor(p * 1.5) + turn * 17.0) - 0.5) * 0.10 * (1.0 - 0.6 * v);\n"
    "  v *= 0.97 + 0.04 * chance(vec2(turn, 3.0));\n"
    "  for (int i = 0; i < 2; i++) {\n"
    "    float when = floor(turn / 7.0) + float(i) * 31.0;\n"
    "    if (chance(vec2(when, 4.0)) < 0.45) {\n"
    "      float x = chance(vec2(when, 5.0)) * uGame.x + (cloud(vec2(p.y * 0.02, turn * 0.3)) - 0.5) * 4.0;\n"
    "      v += 0.22 * smoothstep(0.6, 0.1, abs(p.x - x)) * step(0.35, cloud(vec2(p.y * 0.05, turn)));\n"
    "    }\n"
    "  }\n"
    "  vec2 speck = vec2(chance(vec2(turn, 6.0)), chance(vec2(turn, 7.0))) * uGame.xy;\n"
    "  if (chance(vec2(turn, 8.0)) < 0.25) v *= smoothstep(1.0, 2.2, length(p - speck) + 1.5 * cloud(p * 0.9));\n"
    "  vec2 d = uv * 2.0 - 1.0;\n"
    "  v *= 1.0 - 0.38 * smoothstep(0.5, 1.9, dot(d, d));\n"
    "  v = clamp(v, 0.0, 1.0);\n"
    "  result = vec4(mix(vec3(0.05, 0.035, 0.025), vec3(1.0, 0.95, 0.83), v) * mix(vec3(1.05, 0.97, 0.86), vec3(1.0), v), 1.0);\n"
    "}\n";

/* Letters. Each place has four points, and its letter is chosen there: for each pixel it took ten times as long.
 * Before k_letters_vertex: GLYPHS, kBits and the two halves of kParts, which filters_pc.c makes from its letters. A letter takes
 * 6 x 8 dots in 3 x 4 of the game's pixels, so a picture has 107 x 60. */
enum { LETTER_W = 3, LETTER_H = 4 };
static const char k_letters_vertex[] =
    "const vec2 PLACE = vec2(3.0, 4.0);\n"
    "out vec2 vDot;\n"
    "flat out uvec2 vBits;\n"
    "flat out vec3 vInk, vPaper;\n"
    "void main() {\n"
    "  vec2 from = gl_Vertex.xy * PLACE, corner = gl_Vertex.zw;\n"
    "  vec3 mean = vec3(0.0);\n"
    "  float v[6], middle = 0.0;\n"
    "  for (int i = 0; i < 6; i++) {\n"
    "    vec3 c = at(from + PLACE * vec2(0.25 + 0.5 * float(i % 2), (0.5 + float(i / 2)) / 3.0));\n"
    "    mean += c / 6.0;\n"
    "    v[i] = pow(bright(c), 0.55);\n"
    "    middle += v[i] / 6.0;\n"
    "  }\n"
    "  for (int i = 0; i < 6; i++) v[i] = clamp(middle + (v[i] - middle) * 1.4, 0.0, 1.0);\n"
    "  vec3 left = vec3(v[0], v[2], v[4]), right = vec3(v[1], v[3], v[5]);\n"
    "  int best = 0; float least = 99.0;\n"
    "  for (int i = 0; i < GLYPHS; i++) {\n"
    "    vec3 a = kLeft[i] - left, b = kRight[i] - right;\n"
    "    float far = dot(a, a) + dot(b, b);\n"
    "    if (far < least) { least = far; best = i; }\n"
    "  }\n"
    "  vBits = kBits[best];\n"
    "#ifdef GREEN\n"
    "  vInk = vec3(0.25, 1.0, 0.42) * (0.55 + 0.45 * middle); vPaper = vec3(0.0, 0.055, 0.02) + vec3(0.01, 0.10, 0.04) * middle;\n"
    "#else\n"
    "  float top = max(max(mean.r, mean.g), max(mean.b, 0.02));\n"
    "  vInk = mean / top * (0.40 + 0.60 * sqrt(top)); vPaper = mean * 0.30;\n"
    "#endif\n"
    "  vDot = corner * vec2(6.0, 8.0);\n"
    "  vec2 to = (from + corner * PLACE) / uGame.xy * 2.0 - 1.0;\n"
    "  gl_Position = vec4(to.x, -to.y, 0.0, 1.0);\n"
    "}\n";
static const char k_letters_pixel[] =
    "in vec2 vDot;\n"
    "flat in uvec2 vBits;\n"
    "flat in vec3 vInk, vPaper;\n"
    "out vec4 result;\n"
    "void main() {\n"
    "  ivec2 d = ivec2(vDot);\n"
    "  uint lit = d.x < 5 && d.y < 7 ? (d.y < 4 ? vBits.x >> uint(d.y * 5 + d.x) : vBits.y >> uint((d.y - 4) * 5 + d.x)) & 1u : 0u;\n"
    "  result = vec4(lit == 1u ? vInk : vPaper, 1.0);\n"
    "}\n";

static const char k_pocket[] =
    "void main() {\n"
    "  vec2 p = uv * uGame.xy / 2.0, cell = floor(p), f = fract(p);\n"
    "  float v = pow(bright(at(cell * 2.0 + 1.0)), 0.75);\n"
    "  ivec2 b = ivec2(mod(cell, 4.0));\n"
    "  int x = b.x ^ b.y;\n"
    "  float order = float((x & 1) << 3 | (b.y & 1) << 2 | (x & 2) | (b.y & 2) >> 1);\n"
    "  float shade = floor(clamp(v * 3.0 + (order + 0.5) / 16.0 * 0.8 + 0.1, 0.0, 3.0));\n"
    "  vec3 c = shade < 0.5 ? vec3(0.07, 0.20, 0.10) : shade < 1.5 ? vec3(0.21, 0.38, 0.17) : shade < 2.5 ? vec3(0.50, 0.63, 0.18) : vec3(0.68, 0.76, 0.27);\n"
    "  float wide = 1.0 / (uGame.z * 2.0);\n"            /* the gaps of its glass: a pixel of the window */
    "  float gap = max(step(1.0 - wide, f.x), step(1.0 - wide, f.y));\n"
    "  result = vec4(mix(c, vec3(0.62, 0.71, 0.30), gap * 0.22), 1.0);\n"
    "}\n";

static const char k_comic[] =
    "float dots(vec2 p, float turn, int ink) {\n"
    "  float s = sin(turn), c = cos(turn), size = 2.0;\n"
    "  mat2 m = mat2(c, s, -s, c);\n"
    "  vec2 q = m * p / size, middle = floor(q) + 0.5;\n"
    "  vec2 from = middle * size * m;\n"                /* m turned back */
    "  vec3 seen = (at(from + vec2(0.5)) + at(from - vec2(0.5))) * 0.5;\n"
    "  vec3 has = 1.0 - pow(seen, vec3(0.46));\n"
    "  float black = min(has.r, min(has.g, has.b)), v = ink == 3 ? smoothstep(0.35, 1.0, black) : has[ink] - black * 0.55;\n"
    "  float r = sqrt(clamp(v, 0.0, 1.0)) * 0.76, soft = 0.7 / (uGame.z * size);\n"
    "  return v < 0.02 ? 0.0 : smoothstep(r + soft, r - soft, length(q - middle));\n"
    "}\n"
    "void main() {\n"
    "  vec2 p = uv * uGame.xy;\n"
    "  vec3 c = vec3(0.98, 0.95, 0.87) * (0.97 + 0.03 * cloud(p * 1.7));\n"
    "  c *= mix(vec3(1.0), vec3(0.08, 0.62, 0.86), dots(p, 0.2618, 0));\n"
    "  c *= mix(vec3(1.0), vec3(0.88, 0.14, 0.48), dots(p, 1.3090, 1));\n"
    "  c *= mix(vec3(1.0), vec3(1.0, 0.88, 0.10), dots(p, 0.0, 2));\n"
    "  c *= mix(vec3(1.0), vec3(0.10, 0.09, 0.11), dots(p, 0.7854, 3));\n"
    "  c = mix(c, pow(at(p), vec3(0.7)), 0.30);\n"     /* or whoever is small gets lost among the dots */
    "  result = vec4(c, 1.0);\n"
    "}\n";

static const char k_pencil[] =
    "float tone(vec2 p) { float v = bright(at(p)); return mix(v, sqrt(v), 0.6); }\n"
    "float strokes(vec2 p, float turn, float much, float seed) {\n"
    "  float s = sin(turn), c = cos(turn);\n"
    "  vec2 q = vec2(c * p.x + s * p.y, c * p.y - s * p.x);\n"
    "  q.y += (cloud(q * vec2(0.05, 0.3) + seed) - 0.5) * 1.6;\n"
    "  float line = abs(fract(q.y / 2.6) - 0.5) * 2.0;\n"
    "  return smoothstep(1.0 - much, 1.25 - much, line) * step(0.001, much) * (0.55 + 0.45 * cloud(q * vec2(0.12, 1.1) + seed));\n"
    "}\n"
    "void main() {\n"
    "  float seed = floor(uGame.w / 8.0) * 7.3;\n"
    "  vec2 p = uv * uGame.xy, w = p + (vec2(cloud(p * 0.11 + seed), cloud(p * 0.11 + seed + 40.0)) - 0.5) * 1.3;\n"
    "  float a = tone(w + vec2(-1, -1)), b = tone(w + vec2(0, -1)), c = tone(w + vec2(1, -1)), d = tone(w + vec2(-1, 0));\n"
    "  float e = tone(w + vec2(1, 0)), f = tone(w + vec2(-1, 1)), g = tone(w + vec2(0, 1)), h = tone(w + vec2(1, 1));\n"
    "  float edge = length(vec2(c + 2.0 * e + h - a - 2.0 * d - f, f + 2.0 * g + h - a - 2.0 * b - c));\n"
    "  float v = (a + b + c + d + e + f + g + h) / 8.0;\n"
    "  float lead = 0.85 * smoothstep(0.28, 1.0, edge);\n"
    "  lead = max(lead, 0.60 * strokes(p, 0.75, clamp((0.72 - v) * 1.5, 0.0, 0.85), seed));\n"
    "  lead = max(lead, 0.72 * strokes(p, -0.60, clamp((0.42 - v) * 1.8, 0.0, 0.85), seed + 9.0));\n"
    "  lead = max(lead, 0.80 * smoothstep(0.24, 0.04, v));\n"
    "  float grain = chance(floor(p * uGame.z / max(1.0, floor(uGame.z / 2.5))));\n"
    "  lead *= 0.80 + 0.28 * grain;\n"
    "  result = vec4(mix(vec3(0.96, 0.94, 0.89) - 0.025 * grain, vec3(0.17, 0.17, 0.20), clamp(lead, 0.0, 1.0)), 1.0);\n"
    "}\n";
#endif
