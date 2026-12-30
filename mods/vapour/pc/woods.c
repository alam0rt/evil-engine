/* woods.c  --  Ynt Weeds: what lifts Klaymen up there, and its rain. The mist between the trees is in lake.c. */
#include "budget.h"
#include <math.h>

#include "air.h"
#include "ground.h"
#include "mist.h"
#include "surface.h"
#include "vapour.h"

extern void AddPrim(void *ot, void *p);

static void send(LightPacket *p, LightProgram *shader, SurfaceTable *flow, float x, float y, unsigned time, void *ot, int buffer) {
    air_sheet(p, shader, flow, x, y, time);
    p->covers = 1;
    p->pace = air_pace(time, buffer);
    AddPrim(ot, p);
}

/* Air that goes up, as high as the level, with steam in it: three strands that wind round each other. They stand where
 * they always stood, as Klaymen has to find them. The air is worked out with that of the level (mist.c): where it goes otherwise
 * than up, because of who is in it or runs through, it bends the strands and takes steam out of them.
 * gl_TexCoord[0].xy is the place in the level, .zw in uFlow; uLight.xyz where each lift is. */
static const char k_lifts[] =
    "#version 120\n"
    "uniform vec4 uLight;\n"
    "uniform sampler2D uFlow;\n"
    AIR_NOISE
    "void main() {\n"
    "  vec2 at = gl_TexCoord[0].xy;\n"
    "  vec4 air = texture2D(uFlow, gl_TexCoord[0].zw);\n"                  /* x, y: 1 = 4 pixels in a step or more; z: steam */
    "  float t = uLight.w, light = 0.0, cover = 0.0;\n"
    "  vec2 off = air.xy * 4.0;\n"
    "  float wild = smoothstep(0.5, 1.8, length(vec2(off.x, 0.6 * (off.y + 1.4))));\n"      /* its own small eddies are not worth a look */
    "  for (int i = 0; i < 3; i++) {\n"
    "    float dx = at.x - (i == 0 ? uLight.x : i == 1 ? uLight.y : uLight.z);\n"
    "    if (abs(dx) > 100.0) continue;\n"
    "    float in_ = 1.0 - smoothstep(24.0, 40.0, abs(dx));\n"
    "    dx -= clamp(off.x * 9.0, -24.0, 24.0) * wild * in_;\n"
    "    float y = at.y + t * 78.0, own = float(i) * 5.3;\n"      /* it all goes up */
    "    vec2 p = vec2(dx / 13.0 + own, y / 34.0);\n"
    "    vec2 curl = vec2(cloud(p), cloud(p + vec2(5.2, t * 0.3))) - 0.5;\n"
    "    float d = dx + (9.0 + 12.0 * wild) * curl.x + 3.0 * sin(y / 61.0 + own), a = y / 25.0 + own, apart = 9.0 + 7.0 * wild;\n"
    "    float puff = 0.6 * cloud(p * vec2(1.3, 1.1) + 1.5 * curl) + 0.4 * cloud(p * vec2(3.0, 2.3) + 1.5 * curl);\n"
    "    float d1 = (d - apart * sin(a)) / 6.0, d2 = (d - apart * sin(a + 2.1)) / 5.0, d3 = (d - apart * sin(a + 4.2)) / 4.0;\n"
    "    float strands = exp(-d1 * d1) * (0.75 + 0.35 * cos(a)) + 0.8 * exp(-d2 * d2) * (0.75 + 0.35 * cos(a + 2.1)) + 0.7 * exp(-d3 * d3) * (0.75 + 0.35 * cos(a + 4.2));\n"
    "    float body = exp(-d * d / 330.0);\n"
    "    float loose = clamp(air.z, 0.0, 1.0) * smoothstep(0.25, 0.75, puff) * smoothstep(8.0, 26.0, abs(dx)) * (1.0 - smoothstep(70.0, 100.0, abs(dx)));\n"
    "    cover = max(cover, clamp(0.40 * body + 0.62 * strands * smoothstep(0.10, 0.60, puff) + 0.70 * loose, 0.0, 0.85));\n"
    "    light = max(light, 0.42 * body + 0.62 * strands * (0.35 + 0.9 * puff) + 0.45 * loose);\n"
    "  }\n"
    "  gl_FragColor = vec4(vec3(0.24, 0.40, 0.75) * (0.40 + 0.75 * light), 1.0) * cover;\n"
    "}\n";

/* As wide as three of those, in Ynt Death Garden: clouds of steam that climb and turn over. Who goes through pushes them aside, and
 * they whirl behind him until the air is calm. It hides a little of what is behind it, and never burns out to white: he has to be seen
 * in it. uSize.y is how bright the level is. */
#define STEAMS(much) \
    "#version 120\n" \
    "uniform vec4 uLight, uSize;\n" \
    "uniform sampler2D uFlow;\n" \
    AIR_NOISE \
    "void main() {\n" \
    "  vec2 at = gl_TexCoord[0].xy, off = texture2D(uFlow, gl_TexCoord[0].zw).xy * 4.0;\n" \
    "  float t = uLight.w, cover = 0.0, light = 0.0;\n" \
    "  for (int i = 0; i < 3; i++) {\n" \
    "    float dx = at.x - (i == 0 ? uLight.x : i == 1 ? uLight.y : uLight.z), own = float(i) * 5.3;\n" \
    "    if (abs(dx) > 105.0) continue;\n" \
    "    float wild = smoothstep(0.35, 1.7, length(vec2(off.x, 0.55 * max(off.y + 1.0, 0.0)))) * (1.0 - smoothstep(60.0, 100.0, abs(dx)));\n" \
    "    vec2 q = vec2(dx - clamp(off.x * 10.0, -30.0, 30.0) * wild, at.y + t * 74.0 - clamp((off.y + 1.4) * 4.0, -12.0, 12.0) * wild);\n" \
    "    vec2 p = vec2(q.x / 25.0 + own, q.y / 30.0);\n" \
    "    vec2 curl = vec2(cloud(p + vec2(0.0, t * 0.25)), cloud(p + vec2(5.2, t * 0.3))) - 0.5;\n" \
    "    p += (0.35 + 0.85 * wild) * curl;\n" \
    /* Soft lumps in soft lumps, hardly bent: bent a lot they are folds of silk. The small ones climb a little faster. */ \
    "    float puff = 0.50 * cloud(p * 0.9) + 0.30 * cloud(p * 2.1 + vec2(3.1, t * 0.3)) + 0.20 * cloud(p * 4.6 + vec2(7.7, t * 0.7));\n" \
    "    float d = abs(q.x + (20.0 + 26.0 * wild) * curl.x + 5.0 * sin(q.y / 70.0 + own)) + 60.0 * (0.5 - puff);\n" \
    "    float body = 1.0 - smoothstep(4.0, 62.0, d), thick = smoothstep(0.22, 0.80, puff + 0.10 * body);\n" \
    "    float a = body * (0.30 + 0.70 * thick) * (1.0 - 0.60 * wild * (1.0 - thick));\n" \
    "    if (a > cover) { cover = a; light = 0.62 + 0.55 * puff + 0.10 * body; }\n" \
    "  }\n" \
    "  gl_FragColor = vec4(min(vec3(0.90, 0.93, 0.66) * light * uSize.y, 0.92), 1.0) * (cover * " much ");\n" \
    "}\n"

static void lifts(LightPacket *p, LightProgram *shader, const VapourField *air, const short *x, int count, int wide, int camX, int camY, unsigned time, void *ot, int buffer) {
    static AirEven calm;
    const Mist *mist = air && air->liftCount ? mist_now(air) : 0;
    float seen[MAX_LIFTS] = { -10000, -10000, -10000 };
    int i, n = 0;
    for (i = 0; i < count && n < MAX_LIFTS; i++) if (x[i] - camX > -200 && x[i] - camX < 520) seen[n++] = x[i];
    if (!n) return;
    /* If nobody is in it, the air goes up everywhere, and nothing bends them. */
    send(p, shader, mist ? (SurfaceTable *)&mist->table : air_even(&calm, 0, -0.4f, 0), camX, camY, time, ot, buffer);
    if (mist) {
        p->cell = mist->cell;
        p->offX = mist->offX;
        p->offY = mist->offY;
    }
    p->level = p->down = 1;
    p->only = (SheetBox){ 9999, -9999, -9999, 9999 };
    for (i = 0; i < n; i++) {
        p->only.l = (int)fminf(p->only.l, seen[i] - camX - wide);
        p->only.r = (int)fmaxf(p->only.r, seen[i] - camX + wide);
    }
    p->r = seen[0];
    p->g = seen[1];
    p->b = seen[2];
}
void vapour_lifts(const VapourWoods *w, const VapourField *air, const short *x, int count, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shader = { .fragment = k_lifts, .name = "lifts" };
    static LightPacket packets[2];
    (void)w;
    lifts(&packets[buffer], &shader, air, x, count, 140, camX, camY, time, ot, buffer);
}
void vapour_steams(int near, int alone, const VapourField *air, const short *x, int count, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[3] = { { .fragment = STEAMS("0.74"), .name = "steam" }, { .fragment = STEAMS("0.30"), .name = "steam" }, { .fragment = STEAMS("0.68"), .name = "steam" } };
    static LightPacket packets[2][2];
    LightPacket *p = &packets[buffer][near];
    p->much = vapour_garden_light() / 102.0f;
    lifts(p, &shaders[alone ? 2 : near], air, x, count, 106, camX, camY, time, ot, buffer);
}

/* Rain in depths, the nearer the longer and the faster. It comes in sheets that the wind drives along, with little between
 * them, the same through all depths, and slants with the gusts. uFlow has a cell for each 4 pixels across, for the ray of rain that goes through
 * there in the middle of the screen: 0 = where on the screen it meets the level, and whether that is a side; row 1 = the wind. */
#define RAIN \
    "#version 120\n" \
    "uniform vec4 uLight;\n" \
    "uniform sampler2D uFlow;\n" \
    AIR_NOISE \
    "float sheet(float x, float y, float s, float t, float gust) {\n" \
    "  float big = cloud(vec2(x / (190.0 + 70.0 * s) + t * 0.95, 3.0));\n" \
    "  float fine = cloud(vec2(x / (38.0 + 60.0 * s) + t * (1.1 + 1.5 * s), s * 5.0 + y / 300.0));\n" \
    "  return smoothstep(0.42 - 0.08 * gust, 0.74 - 0.06 * gust, big * 0.84 + fine * 0.20);\n" \
    "}\n" \
    "float streaks(float x, float y, float s, float t, float much) {\n" \
    "  float wide = 3.5 + 7.0 * s * s, tall = 34.0 + 100.0 * s, fast = 320.0 + 620.0 * s;\n" \
    "  float lane = floor(x / wide), off = abs(x - (lane + 0.5) * wide), own = hash(vec2(lane, s * 40.0 + 1.0));\n" \
    "  float v = (y - t * fast * (0.85 + 0.3 * own)) / tall + own * 31.0, n = floor(v), f = v - n;\n" \
    "  float drop = step(1.0 - 0.75 * much, hash(vec2(lane + 3.0, n))) * smoothstep(0.0, 0.8, f) * smoothstep(1.0, 0.92, f);\n" \
    "  return drop * (1.0 - smoothstep(0.35 + 0.4 * s, 0.95 + 0.7 * s, off));\n" \
    "}\n" \
    "float middle() { return (gl_TexCoord[0].z - 0.5) * 1024.0; }\n"
static const char k_far[] = RAIN
    "void main() {\n"
    "  float sx = middle(), cam = gl_TexCoord[0].x - sx, y = gl_TexCoord[0].y, t = uLight.w, sum = 0.0;\n"
    "  vec2 wind = texture2D(uFlow, vec2(0.5, 0.75)).xy;\n"
    "  for (int i = 0; i < 3; i++) {\n"
    "    float s = float(i) / 4.0, q = sx + wind.y * (y - 120.0) + 9000.0, x = q + cam * (0.10 + 1.2 * s * s) + 311.0 * s;\n"
    "    float much = sheet(q + cam * 0.6, y, s, t, wind.x);\n"
    "    sum += streaks(x, y, s, t, 0.15 + 0.85 * much) * (0.15 + 0.95 * much) * (0.55 + 0.35 * s) + 0.42 * much;\n"
    "  }\n"
    "  gl_FragColor = vec4(uLight.rgb, 1.0) * clamp(sum * 0.30, 0.0, 0.6);\n"
    "}\n";
static const char k_near[] = RAIN
    "vec4 ray(float q) { return texture2D(uFlow, vec2((floor(q / 4.0) + 0.5) / 256.0 + 0.5, 0.25)); }\n"
    "void main() {\n"
    "  float sx = middle(), cam = gl_TexCoord[0].x - sx, y = gl_TexCoord[0].y, t = uLight.w;\n"
    "  vec2 wind = texture2D(uFlow, vec2(0.5, 0.75)).xy;\n"
    "  float q = sx + wind.y * (y - 120.0), ends = ray(q).x, much = sheet(q + cam * 0.6 + 9000.0, y, 0.75, t, wind.x);\n"
    "  float here = 1.0 - smoothstep(ends - 1.0, ends + 3.0, y);\n"         /* behind a platform it is dry */
    "  float front = sheet(q + cam * 0.6 + 9000.0, y, 1.0, t, wind.x);\n"
    "  float sum = here * (0.95 * streaks(q + cam + 9000.0, y, 0.75, t, 0.05 + 0.95 * much) * (0.30 + 0.85 * much)\n"
    "            + 0.80 * streaks(q + cam * 1.4 + 9400.0, y, 1.0, t, 0.02 + 0.80 * front) * (0.30 + 0.75 * front) + 0.34 * much);\n"
    "  gl_FragColor = vec4(uLight.rgb, 1.0) * clamp(sum * 0.36, 0.0, 0.7);\n"
    "}\n";

enum { RAYS = 256, RAY = 4, NOWHERE = 9999 };
/* Follows each ray from well above the screen to the first thing in its way. */
static void follow(float *cells, float slant, const VapourBody *bodies, int count, int camX, int camY) {
    int i, y, fine, k;
    for (i = 0; i < RAYS; i++) {
        float q = (i + 0.5f) * RAY - RAYS * RAY / 2;                       /* from the middle of the screen */
        cells[i * 4] = NOWHERE;
        cells[i * 4 + 1] = 0;
#define X(y) ((int)floorf(q - slant * ((y) - 120)) + 160 + camX)
        for (y = -200; y < 300; y += 8) {     /* no floor is thinner */
            if (!ground_blocked(X(y), y + camY)) continue;
            for (fine = y; fine > y - 8 && ground_blocked(X(fine - 1), fine - 1 + camY); fine--) { }
            if (y == -200) break;               /* it begins in a wall */
            cells[i * 4] = fine;
            cells[i * 4 + 1] = !ground_blocked(X(fine) + 6, fine + 4 + camY) && !ground_blocked(X(fine) + 10, fine + 8 + camY);
            break;
        }
        for (k = 0; k < count; k++) {
            const VapourBody *b = &bodies[k];
            float wide, high, cx = b->x + b->w * 0.5f, cy = b->y + b->h * 0.5f;
            air_body(b, &wide, &high);
            float at = (q - slant * (cy - 120) + 160 - cx) / wide, lean = slant * high / wide;     /* now it is a circle: x = at - lean * v */
            float under = 1 + lean * lean - at * at, v;
            if (under <= 0) continue;
            v = (at * lean - sqrtf(under)) / (1 + lean * lean);
            if (cy + v * high >= cells[i * 4]) continue;
            cells[i * 4] = cy + v * high;
            cells[i * 4 + 1] = at - lean * v > 0.85f;
        }
#undef X
    }
}

/* sheet() of the shaders, for the depth of the platforms. */
static float sheet(float q, float y, float t, float gust) {
    float x = (air_cloud(q / 242.5f + t * 0.95f, 3) * 0.84f + air_cloud(q / 83 + t * 2.225f, 3.75f + y / 300) * 0.20f - 0.42f + 0.08f * gust) / (0.32f + 0.02f * gust);
    return x < 0 ? 0 : x > 1 ? 1 : x * x * (3 - 2 * x);
}

/* Where the rain hits something it bursts: drops that fly up and on with the wind, or back from a side, and fall. In the
 * level's pixels, speeds in a step. */
enum { DROPS = 1400 };
static struct Drop { float x, y, dx, dy; int age, life; } drops[DROPS];
static int dropCount;

static float any(void) {                /* not rand(): that is the game's */
    static unsigned seed = 1;
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 12) / 1048576.0f;
}
static void burst(const float *cells, float slant, float gust, int camX, int camY, unsigned time) {
    int i, n;
    for (i = n = 0; i < dropCount; i++) {
        struct Drop d = drops[i];
        d.dy += 0.36f;
        d.dx += (-1.2f - 3.0f * gust - d.dx) * 0.05f;
        d.x += d.dx;
        d.y += d.dy;
        if (++d.age > d.life || (d.dy > 0 && ground_blocked((int)d.x, (int)d.y))) continue;
        drops[n++] = d;
    }
    dropCount = n;
    for (i = 0; i < RAYS; i++) {
        float q = (i + any()) * RAY - RAYS * RAY / 2, y = cells[i * 4], hard;
        int side = cells[i * 4 + 1] > 0.5f, many;
        if (y < -120 || y > 360) continue;
        hard = sheet(q + (camX + 160) * 0.6f + 9000, y, time * 0.02f, gust);
        if (any() > 0.05f + 0.40f * hard) continue;
        for (many = 1 + (int)(any() * 2.6f); many-- && dropCount < DROPS;) {
            struct Drop *d = &drops[dropCount++];
            float up = 1.6f + 3.4f * any() * any() + 0.8f * hard, across = (any() - 0.5f) * 2.6f;
            d->x = q - slant * (y - 120) + 160 + camX + (side ? 1 : 0);
            d->y = y + camY - 1;
            d->dx = side ? 0.7f * up : across - 0.8f - 1.6f * gust;
            d->dy = side ? across - 0.6f : -up;
            d->age = 0;
            d->life = 9 + (int)(any() * 9);
        }
    }
}
static void draw_drops(const VapourWoods *w, int camX, int camY, void *ot, int buffer) {
    static LinePacket packets[2];
    static Line lines[2][DROPS];
    LinePacket *p = &packets[buffer];
    int i;
    for (i = 0; i < dropCount; i++) {
        const struct Drop *d = &drops[i];
        lines[buffer][i] = (Line){ d->x - camX, d->y - camY, d->dx, d->dy, d->age ? 0.72f * (1 - 0.75f * d->age / d->life) : 0 };
    }
    SetLines(p);
    p->lines = lines[buffer];
    p->count = dropCount;
    p->r = (w->r + 12) / 100.0f;
    p->g = (w->g + 12) / 100.0f;
    p->b = (w->b + 12) / 100.0f;
    p->wide = 0.8f;
    p->tail = 1;
    if (dropCount) AddPrim(ot, p);
}

void vapour_rain(int near, const VapourWoods *w, const VapourBody *bodies, int count, int camX, int camY, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[2] = { { .fragment = k_far, .name = "far rain" }, { .fragment = k_near, .name = "near rain" } };
    static LightPacket packets[2][2];
    static float cells[2][2][RAYS * 4 * 2];
    static SurfaceTable tables[2][2];
    LightPacket *p = &packets[buffer][near];
    SurfaceTable *table = &tables[buffer][near];
    float *c = cells[buffer][near], gust = (-air_wind(time * 0.02f, 160) - 0.32f) / 0.5f, slant;
    static unsigned last;
    int i;
    if (gust < 0) gust = 0;
    slant = 0.30f + 0.26f * gust;
    for (i = 0; i < RAYS; i++) {
        c[(RAYS + i) * 4] = gust;
        c[(RAYS + i) * 4 + 1] = slant;
    }
    if (near) {
        ground_ready();
        follow(c, slant, bodies, count, camX, camY);
        if (time != last) {             /* not while the game is paused */
            if (time != last + 1) dropCount = 0;
            burst(c, slant, gust, camX, camY, time);
            last = time;
        }
        draw_drops(w, camX, camY, ot, buffer);
    }
    *table = (SurfaceTable){ .bend = c, .w = RAYS, .h = 2, .changed = 1, .exact = 1, .texture = table->texture };
    send(p, &shaders[near], table, camX, 0, time, ot, buffer);
    if (near) p->level = p->down = 1;
    p->r = w->r / 100.0f;
    p->g = w->g / 100.0f;
    p->b = w->b / 100.0f;
}
