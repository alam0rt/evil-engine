#ifndef VAPOUR_MIST_H
#define VAPOUR_MIST_H

#include "surface.h"
#include "vapour.h"

typedef struct MistSettings {
    int resolution, curl, fade, passes;
} MistSettings;
extern MistSettings mist_settings;

/* A field of (velocity X, velocity Y, density, curl), how many pixels a cell is wide, and how
 * far its middle is from that of the picture, in cells. */
typedef struct Mist {
    SurfaceTable table;
    float cell, offX, offY;
    /* Only for the air among the level's walls: its first cell, counted from the level's corner. */
    int left, top;
} Mist;
Mist *mist_flow(const VapourField *f);
void mist_reset(void);
/* The air at a place in the level, in pixels per step. 0 = it is not known there. */
int mist_speed(float x, float y, float *dx, float *dy);
int mist_camera(int *x, int *y);        /* where the picture's corner is in the level; 0 = nothing is shown */
/* What of the level the grid covers. */
void mist_area(int *l, int *t, int *r, int *b);

#endif
