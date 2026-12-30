/* far_folk.c -- who lives in the far halls: some run to and fro on the ledges, some stand and work, and lifts go up and down the
 * ropes. They are pictures of the level's own sprites, as many times smaller as the hall is, and each of their points is a pixel
 * of the game. Where one is comes from the time alone. */
#include "budget.h"
#include "far_halls.h"
#include "view.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

extern void AddPrim(void *ot, void *p);
static unsigned get2(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned get4(const unsigned char *p) { return get2(p) | get2(p + 2) << 16; }

/* ---- their pictures ---- */
enum { FRAME = 36, BIG = 160 };
static void one_picture(FolkMove *m, const unsigned char *f, const unsigned char *frame, int small, int room) {
    static float sum[BIG][BIG][4];
    const unsigned char *run = f + get4(f + 4) + get4(frame + 32), *palette = f + get4(f + 8), *px;
    int left = (short)get2(frame + 6), top = (short)get2(frame + 8), i, k, n = (int)get2(run), x = 0, y = 0, count = m->first[m->frames];
    memset(sum, 0, sizeof sum);
    px = run + 2 + 2 * n;
    for (i = 0; i < n; i++) {
        unsigned v = get2(run + 2 + 2 * i);
        if (v & 0x8000) { x = 0; y++; }
        x += v >> 8 & 127;
        for (k = 0; k < (int)(v & 255); k++, x++, px++) {
            unsigned c = get2(palette + *px * 2);
            int cx = (left + x + BIG / 2 * small) / small, cy = (top + y + (BIG - 8) * small) / small;
            float *to;
            if (!(c & 0x7FFF) || cx < 0 || cy < 0 || cx >= BIG || cy >= BIG) continue;
            to = sum[cy][cx];
            to[0] += (float)(c & 31); to[1] += (float)(c >> 5 & 31); to[2] += (float)(c >> 10 & 31); to[3]++;
        }
    }
    for (y = 0; y < BIG; y++) for (x = 0; x < BIG; x++) if (sum[y][x][3] >= small * small * 0.38f && count < room) {
        const float *c = sum[y][x], by = 255 / 31.0f / c[3];
        m->dots[count++] = (FolkDot){ (signed char)(x - BIG / 2), (signed char)(y - (BIG - 8)), (unsigned char)(c[0] * by), (unsigned char)(c[1] * by), (unsigned char)(c[2] * by) };
    }
    m->first[++m->frames] = count;
}
static void pictures(FolkMove *m, const Stage *s, unsigned id, int small) {
    const unsigned char *f = id ? stage_sprite(s, id) : 0, *frames;
    int i, n, room;
    memset(m, 0, sizeof *m);
    if (!f) return;
    frames = f + get2(f + 2);
    n = (int)(get4(f + 4) - get2(f + 2)) / FRAME;
    if (n > FOLK_FRAMES) n = FOLK_FRAMES;
    room = n * (96 / small + 2) * (96 / small + 2);
    m->dots = calloc((size_t)room, sizeof *m->dots);
    for (i = 0; m->dots && i < n; i++) {
        m->stride += abs((short)get2(frames + i * FRAME + 14));
        one_picture(m, f, frames + i * FRAME, small, room);
    }
    m->stride = m->stride > 0 ? m->stride / n / small : 6.0f / small;
}
void folk_build(Folk *f, const VapourHalls *v, const VapourHall *how, const Stage *s) {
    int i;
    folk_free(f);
    pictures(&f->walk, s, v->walk, how->small);
    pictures(&f->work, s, v->work, how->small);
    pictures(&f->fire, s, v->fire, how->small * 2);        /* as large as in the level they would hide too much */
    f->floorCount = s->map.platformCount;
    for (i = 0; i < f->floorCount; i++) {
        const struct MapPlatform *p = &s->map.platforms[i];
        f->floors[i] = (FolkFloor){ (short)(p->x * 16 / how->small), (short)(p->y * 16 / how->small), (short)(p->got * 16 / how->small) };
    }
}
void folk_free(Folk *f) {
    free(f->walk.dots);
    free(f->work.dots);
    free(f->fire.dots);
    f->walk.dots = f->work.dots = f->fire.dots = 0;
    f->floorCount = 0;
}

/* ---- where they are ---- */
enum { DOTS = 9000 };
typedef struct Pen { Dot *dots; int count, wide; float x, y, fit, fitX, fitY, left, right, low; const SurfaceTable *picture; const VapourHalls *v; float haze, base[3], air[3], bank[3], veil; const LightPacket *sheet; } Pen;
static const float lampColours[4][3] = { { 1, 0.56f, 0.20f }, { 0.45f, 1, 0.40f }, { 0.75f, 0.45f, 1 }, { 1, 0.95f, 0.85f } };

/* Its place on screen, or 0 if it is not seen. The hall's picture repeats. */
static int seen(Pen *p, float *x, float *y) {
    p->veil = bank_at(p->sheet, *x, *y);        /* clouds before them */
    *x -= p->x;
    *x -= floorf((*x - p->left + 20) / p->wide) * p->wide;
    *y -= p->y;
    return *x < p->right + 20 && *y > -20 - g_viewMarginY && *y < p->low;
}
static void point(Pen *p, float x, float y, float r, float g, float b) {
    if (p->count >= DOTS) return;
    r += (p->bank[0] - r) * p->veil;
    g += (p->bank[1] - g) * p->veil;
    b += (p->bank[2] - b) * p->veil;
    p->dots[p->count++] = (Dot){ x, y, 0, 0, 1, (unsigned char)(r > 1 ? 255 : r * 255), (unsigned char)(g > 1 ? 255 : g * 255), (unsigned char)(b > 1 ? 255 : b * 255) };
}
static void somebody(Pen *p, const FolkMove *m, int frame, int flip, float hx, int hy, float fire) {
    float x = floorf(hx), y = (float)hy, warm[3], lit;
    const unsigned char *floor_;
    const float *lamp = lampColours[p->v->lamps];
    int i, k, at = (int)x % p->wide;
    if (!m->frames || !seen(p, &x, &y)) return;
    x = p->fitX + p->fit * x;
    y = p->fitY + p->fit * y;
    floor_ = p->picture->picture + ((hy < p->picture->h ? hy : p->picture->h - 1) * p->picture->w + at) * 4;
    lit = 1.4f * floor_[1] / (floor_[0] + 20.0f);
    if (lit > 0.85f) lit = 0.85f;
    lit += fire;                            /* from a fire near them; more than 1: it is one itself */
    if (lit > 1.2f) lit = 1.2f;
    for (k = 0; k < 3; k++) warm[k] = p->base[k] * (1 - p->haze) + lamp[k] * (1 - 0.8f * p->haze) * lit;
    for (i = m->first[frame]; i < m->first[frame + 1]; i++) {
        const FolkDot *d = &m->dots[i];
        point(p, x + (flip ? -1 - d->x : d->x), y + d->y, d->r / 255.0f * warm[0] + p->air[0], d->g / 255.0f * warm[1] + p->air[1], d->b / 255.0f * warm[2] + p->air[2]);
    }
}
/* They shine by themselves. */
static void flames(Pen *p, const FolkMove *m, int frame, float hx, int hy) {
    float x = floorf(hx), y = (float)hy, much = (1 - 0.6f * p->haze) / 255;
    int i;
    if (!seen(p, &x, &y)) return;
    x = p->fitX + p->fit * x;
    y = p->fitY + p->fit * y;
    for (i = m->first[frame]; i < m->first[frame + 1]; i++) {
        const FolkDot *d = &m->dots[i];
        if (d->r < 110) continue;               /* its smoke would be a black rim */
        point(p, x + d->x, y + d->y, d->r * much, d->g * much, d->b * much);
    }
}
static float near_fire(float away, int small, float burns) {
    float r = fabsf(away) * small / 160;
    return r < 1 ? burns * (1 - r) : 0;
}
/* An open basket with somebody in it. */
static void lift(Pen *p, const FolkMove *who, const FolkLift *l, int small, unsigned time, unsigned dice) {
    enum { STAY = 100 };
    const float *lamp = lampColours[p->v->lamps];
    int wide = 26 / small, high = 12 / small, way = (l->low - l->top) * small / 2 + 1, at = (int)((time + dice % 4096) % (unsigned)(2 * (way + STAY))), i, k;
    float down = at < STAY ? 0 : at < STAY + way ? (float)(at - STAY) / way : at < 2 * STAY + way ? 1 : 1 - (float)(at - 2 * STAY - way) / way;
    float x = (float)(l->x - wide / 2), y = floorf(l->top + (l->low - l->top) * down) - 1, bright = 1 - 0.8f * p->haze;
    if (!seen(p, &x, &y)) return;
    x = p->fitX + p->fit * x;
    y = p->fitY + p->fit * y;
    for (k = 0; k < high + 1; k++) for (i = 0; i < wide + 1; i++) {
        float on = k ? 0.22f : 0.45f;
        if (k && small < 9 && i && i < wide) continue;
        point(p, x + i, y - k, on * lamp[0] * bright + p->air[0], on * lamp[1] * bright + p->air[1], on * lamp[2] * bright + p->air[2]);
    }
    if (small < 9) point(p, x, y - high - 1, lamp[0] * bright, lamp[1] * bright, lamp[2] * bright);
    if (who->frames && dice % 3) somebody(p, who, (int)((time / 5 + dice) % (unsigned)who->frames), dice >> 9 & 1, (float)l->x, (int)(l->top + (l->low - l->top) * down) - 1, 0);
}
int folk_draw(const Folk *f, const VapourHalls *v, int depth, const SurfaceTable *picture, const LightPacket *sheet, float x, float y, unsigned time, void *ot, int buffer) {
    BUDGET(BUDGET_EFFECTS);
    static Dot dots[2][HALLS_DEEP][DOTS];
    static DotPacket packets[2][HALLS_DEEP];
    const VapourHall *how = &v->halls[depth];
    DotPacket *out = &packets[buffer][depth];
    float down = (y + 120) / picture->h, light[3] = { v->r / 100.0f, v->g / 100.0f, v->b / 100.0f }, fit = sheet->fit > 0 ? sheet->fit : 1;
    Pen p = { dots[buffer][depth], 0, picture->w, x, y, fit, sheet->fit > 0 ? sheet->fitX : 0, sheet->fit > 0 ? sheet->fitY : 0, 0, 0, 0, picture, v, how->haze / 100.0f, { 0 }, { 0 }, { 0 }, 0, sheet };
    float fireAt, burns;
    int i, k;
    p.left = (-g_viewMargin - p.fitX) / fit;
    p.right = (320 + g_viewMargin - p.fitX) / fit;
    p.low = (260 + g_viewMarginY - p.fitY) / fit;
    if (down < 0) down = 0;
    if (down > 1) down = 1;
    for (k = 0; k < 3; k++) {
        p.base[k] = v->lamps == 3 ? 0.3f + 0.8f * light[k] : how->strip ? 0.12f + 2 * light[k] : 6 * light[k];
        p.bank[k] = (light[k] + ((light[0] + light[1] + light[2]) / 3 - light[k]) * BANK_PALE) * BANK_LIGHT(p.haze);
        p.air[k] = p.haze * (light[k] * (v->lamps == 3 ? 1 : 0.4f + 0.6f * down) + lampColours[v->lamps][k] * v->glow * 0.016f * down * down);
    }
    for (i = 0; how->folk && i < f->floorCount; i++) {
        const FolkFloor *l = &f->floors[i];
        unsigned dice = hall_any((unsigned)i, (unsigned)how->seed);
        int n = (l->wide * how->small / 16 + (int)(dice >> 20) % how->folk) / how->folk, room = l->wide - 32 / how->small;
        float there = l->x, high = l->y;
        if (room < 2 || !n || high - y < -30 - g_viewMarginY || high - y > p.low + 30) continue;
        there -= x;
        there -= floorf((there - p.left + 20 + l->wide) / p.wide) * p.wide;
        if (there > p.right + 20) continue;
        fireAt = l->x + l->wide * 0.5f;
        burns = 0;
        if (f->fire.frames && dice % 3 == 0) {          /* they do not mind */
            enum { EACH = 3, EVERY = 170 };
            int frame = (int)((time + (dice >> 8)) % EVERY) / EACH;
            if (frame < f->fire.frames) {
                burns = 1 - (float)frame / f->fire.frames;
                flames(&p, &f->fire, frame, fireAt, l->y);
            }
        }
        for (k = 0; k < n; k++) {
            unsigned own = hall_any(dice, (unsigned)k);
            float from = l->x + 16.0f / how->small;
            if (f->work.frames && (own % 5 < 2 || !f->walk.frames)) {
                somebody(&p, &f->work, (int)((time / 4 + (own >> 8)) % (unsigned)f->work.frames), own >> 5 & 1, from + (float)((own >> 12) % (unsigned)room), l->y, near_fire(from + (float)((own >> 12) % (unsigned)room) - fireAt, how->small, burns));
            } else if (f->walk.frames) {
                float way = (time + own % 9000) * f->walk.stride * (0.20f + 0.10f * (own >> 16 & 3) / 3), at = fmodf(way, 2.0f * room);
                somebody(&p, &f->walk, (int)(way / f->walk.stride) % f->walk.frames, at < room, from + (at < room ? at : 2 * room - at), l->y, near_fire(from + (at < room ? at : 2 * room - at) - fireAt, how->small, burns));
            }
        }
    }
    for (i = 0; how->folk && i < f->liftCount; i++) lift(&p, &f->work, &f->lifts[i], how->small, time, hall_any((unsigned)i, 77));
    if (!p.count) return 0;
    SetDots(out);
    out->dots = p.dots;
    out->count = p.count;
    out->level = sheet->level;
    out->down = sheet->down;
    out->pile = sheet->pile;
    AddPrim(ot, out);
    return 1;
}
