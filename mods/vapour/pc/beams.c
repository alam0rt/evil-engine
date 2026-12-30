/* beams.c -- a hard light in the backdrop, with real shadows (BeamPacket in surface.h). */
#include "beams.h"
#include "air.h"
#include "budget.h"
#include "surface.h"
#include "vapour.h"
#include "view.h"
#include <math.h>

extern void AddPrim(void *ot, void *p);

static BeamPacket packets[2][BEAMS_DRAW + 1];

void beams_motes(const Dot *dots, int count, int buffer) {
    packets[buffer][BEAMS_DRAW].motes = dots;
    packets[buffer][BEAMS_DRAW].moteCount = count;
}

void vapour_beams(const VapourBeam *b, void *backdrop, const VapourGlow *glows, int count, int what, void *ot, int buffer) {
    static BeamGlow lists[2][MAX_GLOWS + MOST_FLIES];
    BeamPacket *p = &packets[buffer][what];
    float fit, fitX, fitY, long_, air = 1;               /* in little light things shine little, too */
    int i;
    SetBeams(p);
    p->what = what;
    port_view_fit(backdrop, &fit, &fitX, &fitY);
    p->x = b->x * fit + fitX;
    p->y = b->y * fit + fitY;
    long_ = sqrtf((float)(b->wayX * b->wayX + b->wayY * b->wayY));
    p->wayX = b->wayX / long_;
    p->wayY = b->wayY / long_;
    p->size = b->size / 100.0f;
    p->fade = b->fade;
    p->sun = b->sun / 100.0f;
    p->body = b->body * fit;
    p->r = b->r / 100.0f;
    p->g = b->g / 100.0f;
    p->b = b->b / 100.0f;
    p->reach = b->reach * fit;
    p->dark = b->dark / 100.0f;
    p->hazeR = b->hazeR / 100.0f;
    p->hazeG = b->hazeG / 100.0f;
    p->hazeB = b->hazeB / 100.0f;
    p->moteCount = 0;
    p->shafts = 0;
    p->day = b->day / 100.0f;
    p->fans = b->fans;
    p->sky = b->sky / 100.0f;
    p->toneR = b->toneR / 100.0f;
    p->toneG = b->toneG / 100.0f;
    p->toneB = b->toneB / 100.0f;
    p->bright = b->bright ? b->bright / 100.0f : 1;
    p->blur = b->blur / 10.0f;
    p->black = b->black / 255.0f;
    p->glows = lists[buffer];
    p->glowCount = what == BEAMS_DRAW ? count : 0;
    if (b->day) air = b->day / 100.0f;
    for (i = 0; i < p->glowCount; i++)
        lists[buffer][i] = (BeamGlow){ glows[i].x, glows[i].y, glows[i].w, glows[i].h, glows[i].reach, glows[i].r * air / 100, glows[i].g * air / 100, glows[i].b * air / 100 };
    if (what == BEAMS_DRAW) p->glowCount += fireflies_glows(lists[buffer] + p->glowCount, MOST_FLIES);
    AddPrim(ot, p);
}

void vapour_shafts(int x, int y, int apart, int goX, int goY, unsigned time, int buffer) {
    BeamPacket *p = &packets[buffer][BEAMS_DRAW];
    p->shafts = apart * p->wayY;                /* from one to the next, not along the picture */
    p->shaftX = x;
    p->shaftY = y;
    p->shaftGoX = goX / 65536.0f;
    p->shaftGoY = goY / 65536.0f;
    p->time = time * 0.02f;
    p->pace = air_pace(time, buffer);
}
