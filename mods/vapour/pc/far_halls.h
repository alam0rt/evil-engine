/* far_halls.h -- between far_halls.c, which builds and draws the halls, and far_folk.c, which has them lived in. */
#ifndef VAPOUR_FAR_HALLS_H
#define VAPOUR_FAR_HALLS_H
#include "air.h"
#include "../../level-editor/include/stage.h"

enum { FOLK_FRAMES = 20, FOLK_LIFTS = 200 };
/* One picture of somebody, as many times smaller as the hall: its points, from where the feet are. */
typedef struct FolkDot { signed char x, y; unsigned char r, g, b; } FolkDot;
typedef struct FolkMove { FolkDot *dots; int first[FOLK_FRAMES + 1], frames; float stride; } FolkMove;     /* stride: pixels for each picture */
typedef struct FolkFloor { short x, y, wide; } FolkFloor;      /* pixels of the hall's picture */
typedef struct FolkLift { short x, top, low; } FolkLift;
typedef struct Folk {
    FolkMove walk, work, fire;
    FolkFloor floors[STAGE_PLATFORMS];
    FolkLift lifts[FOLK_LIFTS];
    int floorCount, liftCount;
} Folk;
unsigned hall_any(unsigned x, unsigned y);  /* always the same for the same two */
void folk_build(Folk *f, const VapourHalls *v, const VapourHall *how, const Stage *s);
void folk_free(Folk *f);
/* How much cloud is at a place of the hall's picture, 0..1: the same as the shader says. */
float bank_at(const LightPacket *sheet, float x, float y);
/* Its light: how much of the level's, which is paler there. */
#define BANK_LIGHT(haze) (1.3f + 1.2f * (1 - (haze)))
#define BANK_PALE 0.35f
/* 1 = there are any. sheet: that of the hall, set up already; x, y: what of the picture is at the screen's corner. Before the sheet, so that they are in front of it. */
int folk_draw(const Folk *f, const VapourHalls *v, int depth, const SurfaceTable *picture, const LightPacket *sheet, float x, float y, unsigned time, void *ot, int buffer);
#endif
