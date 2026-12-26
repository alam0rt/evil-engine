#include "asset_names.hh"
#include "vapour.h"

extern "C" const VapourFire vapour_fires[] = {
    /* sprite, pictures from and to, heat, soot, how fast it blows up */
    { SPR_OBJECT_SMOKE, 0, 13, 20, 0, 1 },              /* before a vent of the Boiler bursts: a warning, so its picture stays, and is the only smoke */
    { SPR_OBJECT_FIRE_PLATFORM, 0, 4, 100, 11, 12 },
    { SPR_OBJECT_FIRE_PLATFORM, 5, 99, 90, 12, 6 },
    { SPR_OBJECT_FIRE_WALL, 0, 4, 100, 7, 16 },        /* the large ones, as high as the screen */
    { SPR_OBJECT_FIRE_WALL, 5, 13, 90, 8, 9 },
    { SPR_OBJECT_FIRE_WALL, 14, 15, 60, 11, 4 },
};
extern "C" const int vapour_fireCount = sizeof(vapour_fires) / sizeof(vapour_fires[0]);
