#ifndef VAPOUR_MIST_H
#define VAPOUR_MIST_H

#include "surface.h"
#include "vapour.h"

typedef struct MistSettings {
    int resolution, curl, fade, passes;
} MistSettings;
extern MistSettings mist_settings;

/* A screen-centred field of (velocity X, velocity Y, density, curl), and how many
 * pixels a cell is wide. */
SurfaceTable *mist_flow(const VapourField *f, float *cell);
void mist_reset(void);

#endif
