#include "asset_names.hh"
#include "vapour.h"

extern "C" const VapourFire vapour_fires[] = {
    /* sprite, pictures from and to, heat, soot, how fast it blows up, how much of it smokes */
    { SPR_OBJECT_SMOKE, 0, 13, 20, 0, 1, 0 },           /* before a vent of the Boiler bursts: a warning, so its picture stays, and is the only smoke */
    { SPR_OBJECT_FIRE_PLATFORM, 0, 4, 100, 30, 7, 45 },
    { SPR_OBJECT_FIRE_PLATFORM, 5, 99, 90, 25, 3, 45 },
    { SPR_OBJECT_FIRE_WALL, 0, 4, 100, 10, 12, 80 },    /* the large ones, as high as the screen */
    { SPR_OBJECT_FIRE_WALL, 5, 12, 90, 6, 5, 90 },
    { SPR_OBJECT_FIRE_WALL, 13, 15, 60, 11, 1, 100 },   /* and what they leave */
};
extern "C" const int vapour_fireCount = sizeof(vapour_fires) / sizeof(vapour_fires[0]);
