/* far_halls.c -- a level goes on and on: maps made by the map generator (map_far) of what a level has, many times smaller, far behind it, with
 * lamps where one can stand. Of which level, how small and in what colours is in game/vapour_halls.cc. They are built and lit
 * when they are first seen; after that each is one picture. A pixel of them is as large as all others of the game. */
#include "budget.h"
#include "far_halls.h"
#include "disc_tiles.h"
#include "../../level-editor/include/maps.h"
#include "../../title-menu/include/title.h"
#include "vapour.h"
#include "port_runtime.h"
#include <math.h>
#include <stdlib.h>
#include <time.h>

extern void AddPrim(void *ot, void *p);
unsigned hall_any(unsigned x, unsigned y) { unsigned h = x * 2654435761u ^ y * 2246822519u; h = (h ^ h >> 15) * 2246822519u; return h ^ h >> 13; }

/* One can stand there. */
static int solid(const Stage *s, int x, int y) { int k = stage_kind_at(s, x, y); return k && k < 0x3C; }
static int floor_at(const Stage *s, int x, int y) { return solid(s, x, y) && !solid(s, x, y - 1) && !solid(s, x, y - 2); }
/* What stands in the level itself, from back to front. */
/* own: of the part itself, with the buildings just behind it too. */
static int near_layer(const StageLayer *l, int own) {
    if (own && l->scrollX >= 0x8000 && l->scrollX < 0x10000 && l->b > 4 && !l->speedX && l->kind != 3 && !l->skip) return 1;
    return l->scrollX == 0x10000 && l->scrollY == 0x10000 && l->kind != 3 && !l->skip;
}
/* A lamp shines on what is round it, and a little in the air. */
static void lamp(float *light, unsigned char *out, int w, int h, int x, int y, int reach, int number) {
    int dx, dy;
    for (dy = -reach; dy <= reach; dy++) for (dx = -reach; dx <= reach; dx++) {
        float r = sqrtf((float)(dx * dx + dy * dy)) / reach, much = (1 - r) * (1 - r);
        int at = (y + dy) * w + (x + dx + w) % w;
        if (r >= 1 || y + dy < 0 || y + dy >= h) continue;
        if (dx * dx + dy * dy < 2) much = 4;
        if (much > light[at]) out[at * 4 + 2] = (unsigned char)number;
        light[at] += much;
    }
}
/* Behind the stone: ropes from one platform to the next, and ladders down to what is below. */
static void dot(unsigned char *out, int w, int h, int x, int y, int grey) {
    unsigned char *to = &out[(y * w + (x + w) % w) * 4];
    if (y < 0 || y >= h || to[3]) return;
    to[0] = (unsigned char)grey;
    to[3] = 254;
}
static void ropes(unsigned char *out, int w, int h, const Stage *s, int small, Folk *f) {
    int i, k, x, y, n = s->map.platformCount;
    for (i = 0; i < n; i++) {
        const struct MapPlatform *a = &s->map.platforms[i];
        unsigned dice = hall_any((unsigned)a->x, (unsigned)a->y);
        int right = (a->x + a->got) * 16, best = -1, foot = a->x + 1 + (int)(dice >> 8) % (a->got > 2 ? a->got - 2 : 1), ladder = dice % 3 == 0;
        for (k = 0; k < n; k++) {
            const struct MapPlatform *b = &s->map.platforms[k];
            int gap = b->x - a->x - a->got;
            if (gap < 1 || gap > 34 || abs(b->y - a->y) > 6) continue;
            if (best < 0 || b->x < s->map.platforms[best].x) best = k;
        }
        if (best >= 0) {
            const struct MapPlatform *b = &s->map.platforms[best];
            int x0 = right / small, x1 = b->x * 16 / small, wide = x1 - x0, sag = wide / 9 + 1;
            for (x = -1; x <= wide; x++) {
                float t = wide ? (float)x / wide : 0;
                y = (int)((a->y + (b->y - a->y) * t) * 16 / small + 4 * sag * t * (1 - t));
                dot(out, w, h, x0 + x, y, 70);
                if (small < 6) { dot(out, w, h, x0 + x, y - 3, 34); if (x % 5 == 2) { dot(out, w, h, x0 + x, y - 1, 40); dot(out, w, h, x0 + x, y - 2, 40); } }
            }
        }
        if (dice % 5 > 2) continue;
        for (y = a->y + 3; y < s->header.height && y < a->y + 46 && !floor_at(s, foot, y); y++) { }
        if (y >= s->header.height || y >= a->y + 46) continue;
        if (!ladder && f->liftCount < FOLK_LIFTS) f->lifts[f->liftCount++] = (FolkLift){ (short)(foot * 16 / small), (short)(a->y * 16 / small), (short)(y * 16 / small) };
        for (k = a->y * 16 / small; k < y * 16 / small; k++) {
            x = foot * 16 / small;
            dot(out, w, h, x, k, 60);
            if (ladder && small < 9) { dot(out, w, h, x + 3, k, 60); if (k % 3 == 0) { dot(out, w, h, x + 1, k, 48); dot(out, w, h, x + 2, k, 48); } }
        }
    }
}
/* What reaches furthest down of all within `near` of it is a leg, and goes on to the bottom; not what is flat, which floats.
 * What begins right below the air hangs from somewhere, and goes on up. */
static void legs(unsigned char *out, int w, int h, int near, int air) {
    int *low = malloc((size_t)w * sizeof *low), x, y, k;
    if (!low) return;
    for (x = 0; x < w; x++) for (low[x] = h - 1; low[x] >= 0 && !out[(low[x] * w + x) * 4 + 3]; low[x]--) { }
    for (x = 0; x < w; x++) {
        int most = low[x];
        for (k = -near; k <= near; k++) if (low[(x + k + w) % w] > most) most = low[(x + k + w) % w];
        for (y = air; air && y < air + 3 && y < h; y++) if (out[(y * w + x) * 4 + 3] > 127) {
            for (k = 1; k <= y; k++) {
                int back = k % (2 * near), from = y + (back < near ? back : 2 * near - back);
                if (from >= h || !out[(from * w + x) * 4 + 3]) from = y;
                memcpy(&out[((y - k) * w + x) * 4], &out[(from * w + x) * 4], 4);
            }
            break;
        }
        if (low[x] < near || low[x] < most - 2) continue;
        for (k = 0; k < near && out[((low[x] - k) * w + x) * 4 + 3]; k++) { }
        if (k < near) continue;
        for (y = low[x] + 1; y < h; y++) {
            int back = (y - low[x]) % (2 * near), from = low[x] - (back < near ? back : 2 * near - back);       /* to and fro, so that nothing repeats at once */
            if (from < 0 || !out[(from * w + x) * 4 + 3]) from = low[x];
            memcpy(&out[(y * w + x) * 4], &out[(from * w + x) * 4], 4);
        }
    }
    free(low);
}
/* The part itself; what one can stand on is listed as the platforms of a map are. */
static Stage *own_part(const VapourHalls *v) {
    Stage *s = tiles_of(v->id, v->part);
    int x, y, from;
    if (!s) return 0;
    s->map.platformCount = 0;
    for (y = 2; y < s->header.height; y++) for (x = 0; x < s->header.width; x++) {
        if (!floor_at(s, x, y)) continue;
        for (from = x; x < s->header.width && x - from < 60 && floor_at(s, x, y); x++) { }
        if (x - from > 2 && s->map.platformCount < STAGE_PLATFORMS) s->map.platforms[s->map.platformCount++] = (struct MapPlatform){ (short)from, (short)y, (short)(x - from), (short)(x - from), 0 };
    }
    return s;
}
/* The row that a strip stands on. */
static float strip_row(const VapourHall *how) { return how->seed ? MAP_STRIP + how->strip * 0.5f : how->open; }
/* Red: how light the stone is; green: how much of a lamp is there; blue: a number of that lamp, for its flicker; alpha: there is something. */
static int make(SurfaceTable *table, Folk *folk, const VapourHalls *v, const VapourHall *how) {
    clock_t from = clock();
    int small = how->small, w = how->wide * 16 / small, h = how->high * 16 / small, i, x, y;
    Stage *s = !how->seed ? own_part(v) : map_far(&(MapFar){ v->id, v->part, how->wide, how->high, how->seed, how->empty, how->open, how->strip });
    unsigned char *out = calloc((size_t)w * h, 4);
    float *light = calloc((size_t)w * h, sizeof *light);
    if (!s || !out || !light) {
        port_log("vapour: no hall of %s %d, %d x %d", v->id, v->part, how->wide, how->high);
        free(out);
        free(light);
        stage_close(s);
        return 0;
    }
    {
        const DiscTiles tiles = tiles_in(s);
        for (i = 0; i < s->layerCount; i++) {
            const StageLayer *l = &s->layers[i];
            if (!s->cells[i] || (how->only ? i != how->only - 1 : !near_layer(l, !how->seed))) continue;
            for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
                enum { FINE = 3 };
                float sum[4] = { 0 }, grey;
                unsigned char *to = &out[(y * w + x) * 4];
                int n;
                for (n = 0; n < FINE * FINE; n++) {
                    int px = x * small + (n % FINE * 2 + 1) * small / (2 * FINE), py = y * small + (n / FINE * 2 + 1) * small / (2 * FINE);
                    int cx = px / 16 - l->l, cy = py / 16 - l->t - (how->only ? how->empty : 0);
                    if (l->repeatX && l->r > 0 && cx >= 0) cx %= l->r;
                    if (cx < 0 || py / 16 < l->t + (how->only ? how->empty : 0) || cy < 0 || cx >= l->r || cy >= l->b) continue;
                    add_colour(sum, colour_of(&tiles, s->cells[i][cy * l->r + cx] & 0xFFF, px & 15, py & 15));
                }
                if (sum[3] < (how->mine ? FINE * FINE / 2 : 2)) continue;
                grey = (0.4f * sum[0] + 0.5f * sum[1] + 0.1f * sum[2]) / sum[3];
                to[0] = (unsigned char)(255 * grey);
                to[3] = (unsigned char)(how->mine ? 255 : 255 * sum[3] / (FINE * FINE));     /* its edges are soft */
            }
        }
        for (y = 2; how->apart && y < s->header.height - 1; y++) for (x = 1; x < s->header.width - 1; x++) {
            unsigned number = hall_any(x / how->apart, y / 5 + how->seed * 31);
            if (!floor_at(s, x, y) || number % how->apart != (unsigned)x % how->apart) continue;
            lamp(light, out, w, h, (x * 16 + 8) / small, (y * 16 - 18) / small, how->shine, number >> 16 & 255);
        }
    }
    if (how->only) legs(out, w, h, 48 / small, how->empty * 16 / small);
    folk->liftCount = 0;
    if (how->seed && how->mine) ropes(out, w, h, s, small, folk);
    folk_build(folk, v, how, s);
    for (i = 0; i < w * h; i++) {       /* on stone by how light it is, and a little in the air */
        float lit = light[i], much = out[i * 4 + 3] ? out[i * 4] / 255.0f * 2.6f * lit : 0;
        much += 0.22f * lit * lit / (0.5f + lit);
        out[i * 4 + 1] = (unsigned char)(255 * (much > 1 ? 1 : much));
        if (how->strip) {                   /* its feet are lost in the mist */
            float left = 1 - ((float)(i / w * small) / 16 - strip_row(how) - (how->seed ? how->strip * 0.5f + 3 : 0)) / (how->seed || how->only ? 15 : 3);
            if (left < 0) left = 0;
            if (left < 1) { out[i * 4 + 1] = (unsigned char)(out[i * 4 + 1] * left); out[i * 4 + 3] = (unsigned char)(out[i * 4 + 3] * left * (2 - left)); }
        }
    }
    port_log("vapour: a hall in %d ms", (int)((clock() - from) / (CLOCKS_PER_SEC / 1000)));
    free(light);
    stage_close(s);
    *table = (SurfaceTable){ .picture = out, .w = w, .h = h, .changed = 1, .texture = table->texture };
    return 1;
}
/* Clouds that drift by in front of a hall, a little faster than it: long and flat, lighter above. They are drawn with it, so
 * they cost no sheet of their own. more[0]: how far they are ahead of it to the side, and behind the point how much there is
 * of them; more[1]: how far down. */
#define BANK \
    "vec2 bank(vec2 at, float much, float t) {\n" \
    "  at.x += t * 5.0;\n" \
    "  float big = cloud(at / vec2(170.0, 46.0)), low = cloud(at / vec2(61.0, 11.0) + 7.3), up = cloud((at + vec2(0.0, -5.0)) / vec2(61.0, 11.0) + 7.3);\n" \
    "  float d = 0.68 * big + 0.32 * low;\n" \
    "  return vec2(smoothstep(0.86 - 0.62 * much, 1.10 - 0.62 * much, d), 0.85 + 0.9 * (low - up));\n" \
    "}\n"
float bank_at(const LightPacket *p, float x, float y) {
    float ahead = floorf(p->more[0]), much = p->more[0] - ahead, d;
    if (much <= 0) return 0;
    x += ahead + p->time * 5;
    y += p->more[1];
    d = 0.68f * air_cloud(x / 170, y / 46) + 0.32f * air_cloud(x / 61 + 7.3f, y / 11 + 7.3f);
    d = (d - 0.86f + 0.62f * much) / 0.24f;
    d = d < 0 ? 0 : d > 1 ? 1 : d;
    return 0.62f * d * d * (3 - 2 * d);
}
/* uSize: how wide and high, and behind the point how much haze is before it, and which colour its lamps have. */
#define HALLS(back) \
    "#version 120\n" \
    "uniform vec4 uLight, uSize;\n" \
    "uniform sampler2D uFlow;\n" \
    AIR_NOISE BANK \
    "void main() {\n" \
    "  vec2 size = floor(uSize.xy), more = fract(uSize.xy), uv = (floor(gl_TexCoord[0].xy) + 0.5) / size;\n" \
    "  float down = clamp(uv.y, 0.0, 1.0), t = uLight.w;\n" \
    "  vec4 c = abs(uv.y - 0.5) > 0.5 ? vec4(0.0) : texture2D(uFlow, vec2(fract(uv.x), uv.y));\n" \
    "  float day = step(0.75, more.y);\n" \
    "  vec3 haze = uLight.rgb * mix(0.40 + 0.60 * down, 1.0, day), lamps = more.y < 0.25 ? vec3(1.0, 0.56, 0.20) : more.y < 0.5 ? vec3(0.45, 1.0, 0.40) : vec3(0.75, 0.45, 1.0);\n" \
    "  haze += lamps * (more.y - floor(more.y * 4.0) * 0.25 - 0.02) * 1.6 * down * down;\n" \
    "  float own = c.b * 40.0, burns = 0.86 + 0.09 * sin(t * (3.0 + 2.0 * fract(own)) + own) + 0.05 * sin(t * 9.7 + own * 3.0);\n" \
    "  vec3 all = mix(c.r * uLight.rgb * (5.0 - 3.7 * day), haze, more.x) * c.a + c.g * burns * lamps * (1.0 - 0.5 * more.x);\n" \
    "  vec4 far = " back " > 0.5 ? vec4(all + haze * 0.42 * (1.0 - c.a), 1.0) : vec4(all, c.a) * (1.0 - 0.40 * more.x);\n" \
    "  if (fract(uSize.z) > 0.005) {\n" \
    "    vec2 b = bank(floor(gl_TexCoord[0].xy) + vec2(floor(uSize.z), uSize.w), fract(uSize.z), t);\n" \
    "    b.x *= 0.62;\n" \
    "    far = far * (1.0 - b.x) + vec4(mix(uLight.rgb, vec3(dot(uLight.rgb, vec3(0.333))), 0.35) * (1.3 + 1.2 * (1.0 - more.x)) * b.y, 1.0) * b.x;\n" \
    "  }\n" \
    "  gl_FragColor = far;\n" \
    "}\n"
static struct { SurfaceTable table; Folk folk; const VapourHalls *of; int good, top, low; } made[HALLS_DEEP];      /* top, low: where the first and the last line are that have something */
static int is_made(const VapourHalls *v, int depth) {      /* parts of a level can have the same */
    const VapourHalls *old = made[depth].of;
    if (old == v) return 1;
    if (!old || strcmp(old->id, v->id) || old->walk != v->walk || old->work != v->work || old->fire != v->fire || old->part != v->part || memcmp(&old->halls[depth], &v->halls[depth], sizeof v->halls[depth])) return 0;
    made[depth].of = v;
    return 1;
}
static void build(const VapourHalls *v, int depth) {
    free((void *)made[depth].table.picture);
    made[depth].table.picture = 0;
    made[depth].good = make(&made[depth].table, &made[depth].folk, v, &v->halls[depth]);
    made[depth].of = v;
    if (made[depth].good) {
        const SurfaceTable *t = &made[depth].table;
        int all = t->w * t->h, i;
        for (i = 0; i < all && !(t->picture[i * 4 + 1] | t->picture[i * 4 + 3]); i++) { }
        made[depth].top = i / t->w;
        for (i = all - 1; i > 0 && !(t->picture[i * 4 + 1] | t->picture[i * 4 + 3]); i--) { }
        made[depth].low = i / t->w + 1;
    }
}
void vapour_halls_ready(const VapourHalls *v) {
    int i, done = 0, all = 0;
    for (i = 0; i < HALLS_DEEP; i++) all += v->halls[i].small && !is_made(v, i);
    for (i = 0; i < HALLS_DEEP; i++) if (v->halls[i].small && !is_made(v, i)) {
        port_loading(v->level, v->what, done++, all);
        build(v, i);
    }
    if (all) port_loading(v->level, v->what, all, all);
}
void vapour_hall(const VapourHalls *v, int depth, int last, void *layer, int camX, int camY, int middle, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static LightProgram shaders[2] = { { .fragment = HALLS("1.0"), .name = "furthest hall" }, { .fragment = HALLS("0.0"), .name = "far hall" } };
    static LightPacket packets[2][HALLS_DEEP];
    const VapourHall *how = &v->halls[depth];
    LightPacket *p = &packets[buffer][depth];
    float k = how->pace / 1000.0f, down = how->strip ? how->rise / 1000.0f : k, x = camX * k + how->x;
    float y = how->strip ? (camY - middle) * down + strip_row(how) * 16 / how->small - how->y : camY * k + how->y;
    if (!is_made(v, depth)) build(v, depth);       /* it was switched on just now */
    if (!made[depth].good) return;
    FollowLayer(layer);
    air_sheet(p, &shaders[depth != 0 || !(v->hide & 1)], &made[depth].table, x, y, time);
    FollowLayer(0);
    p->soft = 0;
    p->covers = 1;
    p->level = k;
    p->down = down;
    p->pace = air_pace(time, buffer);
    p->grow = made[depth].table.w + how->haze / 100.0f;
    p->much = made[depth].table.h + 0.02f + v->lamps * 0.25f + v->glow / 100.0f;
    p->r = v->r / 100.0f;
    p->g = v->g / 100.0f;
    p->b = v->b / 100.0f;
    if (how->bank) {                                /* each has its own */
        p->more[0] = floorf(camX * k * 0.22f) + depth * 517 + how->bank / 100.0f;
        p->more[1] = floorf(camY * down * 0.22f) + depth * 211;
    }
    p->pile = last ? PILE_LAST : PILE_ON;
    if (!how->bank && p->shader == &shaders[1]) p->only = (SheetBox){ -9999, (int)(made[depth].top - y) - 2, 9999, (int)(made[depth].low - y) + 3 };
    if (folk_draw(&made[depth].folk, v, depth, &made[depth].table, p, x, y, time, ot, buffer)) p->pile = PILE_ON;      /* they are in front of it, so the last */
    AddPrim(ot, p);
}
