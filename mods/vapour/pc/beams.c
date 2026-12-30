/* beams.c -- a hard light in the backdrop, with real shadows (BeamPacket in surface.h). */
#include "beams.h"
#include "budget.h"
#include "surface.h"
#include "vapour.h"
#include <math.h>

extern void AddPrim(void *ot, void *p);

static BeamPacket packets[2][BEAMS_DRAW + 1];

void beams_motes(const Dot *dots, int count, int buffer) {
    packets[buffer][BEAMS_DRAW].motes = dots;
    packets[buffer][BEAMS_DRAW].moteCount = count;
}

void vapour_beams(const VapourBeam *b, const VapourGlow *glows, int count, int what, void *ot, int buffer) {
    static BeamGlow lists[2][MAX_GLOWS];
    BeamPacket *p = &packets[buffer][what];
    float long_;
    int i;
    SetBeams(p);
    p->what = what;
    p->x = b->x;
    p->y = b->y;
    long_ = sqrtf((float)(b->wayX * b->wayX + b->wayY * b->wayY));
    p->wayX = b->wayX / long_;
    p->wayY = b->wayY / long_;
    p->size = b->size / 100.0f;
    p->fade = b->fade;
    p->sun = b->sun / 100.0f;
    p->body = b->body;
    p->r = b->r / 100.0f;
    p->g = b->g / 100.0f;
    p->b = b->b / 100.0f;
    p->reach = b->reach;
    p->dark = b->dark / 100.0f;
    p->hazeR = b->hazeR / 100.0f;
    p->hazeG = b->hazeG / 100.0f;
    p->hazeB = b->hazeB / 100.0f;
    p->moteCount = 0;
    p->glows = lists[buffer];
    p->glowCount = what == BEAMS_DRAW ? count : 0;
    for (i = 0; i < p->glowCount; i++)
        lists[buffer][i] = (BeamGlow){ glows[i].x, glows[i].y, glows[i].w, glows[i].h, glows[i].reach, glows[i].r / 100.0f, glows[i].g / 100.0f, glows[i].b / 100.0f };
    AddPrim(ot, p);
}
