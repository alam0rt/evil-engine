/* streams.c -- a little of a lake of clouds that finds its way through a tower: in over a ledge, along the floor and up
 * the walls, and out of a window. The way is a line in the level (VapourStream). How far each place is along it, and how far
 * beside it, is worked out once, into a table. */
#include "budget.h"
#include <math.h>
#include <stdlib.h>
#include "air.h"

extern void AddPrim(void *ot, void *p);
enum { MOST = 12, CELL = 2, SIDE = 112, ROOM = 26, STEPS = 12 };     /* one cell of the table is so many pixels, and it has so many to a side; so far beside the line; pieces between two points */
typedef struct Way { SurfaceTable table; int x, y; float turn; } Way;

/* A smooth line through all of its points. */
static float smooth(const VapourStream *s, int k, float f, int what) {
    float p[4];
    int i;
    for (i = 0; i < 4; i++) {
        int at = k + i - 1;
        at = at < 0 ? 0 : at >= s->count ? s->count - 1 : at;
        p[i] = what == 0 ? s->at[at].x : what == 1 ? s->at[at].y : s->at[at].wide;
    }
    return 0.5f * (2 * p[1] + (p[2] - p[0]) * f + (2 * p[0] - 5 * p[1] + 4 * p[2] - p[3]) * f * f + (3 * p[1] - p[0] - 3 * p[2] + p[3]) * f * f * f);
}
/* xyzw: how far along, how far to the side where the room is (less than 0: into the floor or the wall), 1 = as wide as it is there; how much of
 * it there can be, which is nothing where two parts of the way meet; how much of the way is done. */
static int make(Way *way, const VapourStream *s) {
    enum { MORE = STREAM_POINTS * STEPS + 1 };
    static float x[MORE], y[MORE], wide[MORE], gone[MORE];
    int n = (s->count - 1) * STEPS, i, cx, cy, l = 32767, t = 32767, r = -32768, b = -32768;
    float *cells = calloc(SIDE * SIDE * 4, sizeof *cells);
    if (!cells) return 0;
    for (i = 0; i <= n; i++) {
        int k = i == n ? s->count - 2 : i / STEPS;
        float f = i / (float)STEPS - k;
        x[i] = smooth(s, k, f, 0);
        y[i] = smooth(s, k, f, 1);
        wide[i] = smooth(s, k, f, 2);
        gone[i] = i ? gone[i - 1] + hypotf(x[i] - x[i - 1], y[i] - y[i - 1]) : 0;
    }
    for (i = 0; i < s->count; i++) {
        if (s->at[i].x < l) l = s->at[i].x;
        if (s->at[i].x > r) r = s->at[i].x;
        if (s->at[i].y < t) t = s->at[i].y;
        if (s->at[i].y > b) b = s->at[i].y;
    }
    way->x = (l + r) / 2 - SIDE * CELL / 2;
    way->y = (t + b) / 2 - SIDE * CELL / 2;
    for (cy = 0; cy < SIDE; cy++) for (cx = 0; cx < SIDE; cx++) {
        float px = way->x + (cx + 0.5f) * CELL, py = way->y + (cy + 0.5f) * CELL, best = 1e9f, broad = 1, *to = &cells[(cy * SIDE + cx) * 4];
        for (i = 0; i < n; i++) {
            float ax = x[i + 1] - x[i], ay = y[i + 1] - y[i], bx = px - x[i], by = py - y[i], all = ax * ax + ay * ay, f, dx, dy, d;
            if (all <= 0) continue;
            f = (ax * bx + ay * by) / all;
            f = f < 0 ? 0 : f > 1 ? 1 : f;
            dx = bx - ax * f;
            dy = by - ay * f;
            d = dx * dx + dy * dy;
            if (d >= best) continue;
            best = d;
            to[0] = gone[i] + (gone[i + 1] - gone[i]) * f;
            to[1] = sqrtf(d) * (ax * by - ay * bx < 0 ? -1 : 1);
            broad = wide[i] + (wide[i + 1] - wide[i]) * f;
        }
        best = (ROOM - sqrtf(best)) / 9;
        best = best < 0 ? 0 : best > 1 ? 1 : best;
        to[1] /= broad;
        to[2] = best * best * (3 - 2 * best);
        to[3] = to[0] / gone[n];
    }
    way->turn = s->outside ? gone[s->outside * STEPS] / gone[n] : 2;
    way->table = (SurfaceTable){ .bend = cells, .w = SIDE, .h = SIDE, .changed = 1, .exact = 1 };
    return 1;
}
/* It arches off itself, too: a strand leaves it, bows over what is below and comes down into it again further on.
 * uSize.z: 1 = it only gets on its way now and then. uSize.x: 1 and after what part of its way it is outside; uSize.y: 1 = what is inside, 2 = what is outside. */
static const char k_stream[] =
    "#version 120\n"
    "uniform vec4 uLight, uSize;\n"
    "uniform sampler2D uFlow;\n"
    AIR_NOISE
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy, size = vec2(224.0);\n"
    "  gl_FragColor = vec4(0.0);\n"
    "  if (min(at.x, at.y) < 0.0 || at.x > size.x || at.y > size.y) return;\n"
    "  vec4 way = texture2D(uFlow, at / size);\n"
    "  float t = uLight.w, s = way.x - t * 11.0;\n"                      /* the same wisp has the same number */
    "  vec2 q = vec2(s * 0.040, way.y * 0.75);\n"
    "  vec2 curl = vec2(cloud(q * 1.3 + vec2(0.0, t * 0.10)), cloud(q * 1.3 + vec2(5.2, -t * 0.08))) - 0.5;\n"
    "  float d = way.y / 1.45 - 0.75 * max(cloud(vec2(s * 0.026, 3.0)) - 0.36, 0.0) + 0.55 * curl.y;\n"       /* it heaves, off the floor and back to it */
    "  float puff = 0.62 * cloud(q * vec2(0.9, 1.5) + 1.3 * curl) + 0.38 * cloud(q * vec2(2.1, 3.4) + 1.9 * curl + 3.1);\n"
    "  float turn = s * 0.085 + 3.0 * curl.x, d1 = (d - 0.45 * sin(turn)) / 0.34, d2 = (d - 0.20 + 0.45 * sin(turn)) / 0.26;\n"
    "  float body = d < 0.0 ? exp(-d * d * 5.0) : exp(-d * d * 1.25);\n"                    /* it lies on what it goes along */
    "  float arch = 0.0;\n"
    "  for (float i = 0.0; i < 2.0; i += 1.0) {\n"
    "    float u = s / 66.0 + 0.5 * i, id = floor(u) + 31.0 * i, own = hash(vec2(id, 5.0)), life = 0.5 + 0.5 * sin(t * (0.30 + 0.20 * own) + own * 40.0);\n"
    "    if (own < 0.55) continue;\n"
    "    float along = (fract(u) - 0.5) / 0.42, high = (0.7 + 1.1 * hash(vec2(id, 9.0))) * life;\n"
    "    if (abs(along) > 1.0) continue;\n"
    "    float bow = way.y / 1.45 + 0.70 * curl.y - high * sqrt(1.0 - along * along), thin = 0.24 + 0.16 * abs(along) + 0.10 * puff;\n"      /* round, so that it goes down into the stream, not along it */
    "    arch = max(arch, exp(-bow * bow / (thin * thin)) * smoothstep(0.10, 0.55, life) * smoothstep(0.22, 0.70, puff));\n"
    "  }\n"
    "  float there = 0.55 + 0.45 * smoothstep(0.25, 0.60, cloud(vec2(s * 0.017, 8.0)));\n"          /* sometimes more comes, sometimes less */
    "  float much = there * (body * (0.30 + 0.75 * smoothstep(0.25, 0.62, puff)) + (0.36 * exp(-d1 * d1) + 0.26 * exp(-d2 * d2)) * smoothstep(0.20, 0.60, puff));\n"
    "  much += 0.55 * arch * (1.0 - much);\n"
    "  much *= mix(1.0 - smoothstep(-0.02, 0.02, way.w + 1.0 - uSize.x), smoothstep(-0.02, 0.02, way.w + 1.0 - uSize.x), uSize.y - 1.0);\n"
    "  float ends = uSize.z > 0.5 ? mix(-0.1, 1.0, smoothstep(0.36, 0.60, cloud(vec2(t * 0.055, 4.0)))) : 1.0;\n"
    "  much *= smoothstep(0.0, 0.08, way.w) * smoothstep(ends, ends - 0.20, way.w);\n"
    "  much = min(much, 0.88) * way.z;\n"
    "  gl_FragColor = vec4(uLight.rgb * (0.62 + 1.05 * puff + 0.35 * clamp(d, -1.0, 1.0)) * much, much);\n"
    "}\n";
void vapour_stream(int n, const VapourStream *from, int outside, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shader = { .fragment = k_stream, .name = "stream" };
    static LightPacket packets[2][2][MOST];
    static struct { int level, stage, good; Way way; } ways[MOST];
    LightPacket *p;
    Way *way;
    int x, y;
    if (n >= MOST) return;
    way = &ways[n].way;
    if (ways[n].level != from->level || ways[n].stage != from->stage) ways[n].level = from->level, ways[n].stage = from->stage, ways[n].good = make(way, from);
    x = way->x - camX;
    y = way->y - camY;
    if (!ways[n].good || x + SIDE * CELL < -500 || x > 820 || y + SIDE * CELL < -300 || y > 700) return;
    p = &packets[buffer][outside][n];
    air_sheet(p, &shader, &way->table, -x, -y, time);
    p->covers = p->air = 1;
    p->level = p->down = 1;
    p->grow = 1 + way->turn;
    p->much = 1 + outside;
    p->more[0] = from->sometimes;
    p->r = from->r / 100.0f;
    p->g = from->g / 100.0f;
    p->b = from->b / 100.0f;
    p->pace = air_pace(time, buffer);
    p->only = (SheetBox){ x, y, x + SIDE * CELL, y + SIDE * CELL };
    AddPrim(ot, p);
}
