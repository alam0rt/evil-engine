#ifndef VAPOUR_FLOW_H
#define VAPOUR_FLOW_H

#include "surface.h"
#include "vapour.h"

typedef struct FlowSettings {
    int resolution, curl, fade, passes;
} FlowSettings;
extern FlowSettings vapour_settings;

/* A screen-centred field of (velocity X, velocity Y, density, curl). */
SurfaceTable *vapour_flow(const VapourField *f, float *cell);
void vapour_reset(void);

#endif
