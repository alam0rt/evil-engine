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
    { SPR_OBJECT_FIRE_BALL, 0, 11, 100, 9, 1, 100 },    /* the burning skulls of the Castle and of Worm Graveyard: up, tail below */
    { SPR_OBJECT_FIRE_BALL, 12, 19, 100, 12, 1, 45 },   /* and down again, tail above */
    { SPR_PROJECTILE_FIRE_SHOT_1, 0, 9, 90, 12, 0, 100 },       /* Joe-Head-Joe spits them */
    { SPR_FX_EXPLODE_NORMAL, 1, 4, 90, 40, 1, 100 },    /* small explosions, everywhere: an enemy, a shot, a platform */
    { SPR_OBJECT_SPARKS, 0, 5, 45, 9, 1, 100 },         /* from the glowing monkeys of the Shrines */
};
extern "C" const int vapour_fireCount = sizeof(vapour_fires) / sizeof(vapour_fires[0]);

/* 226 is FX_AMBIENT_TORCH: the burning bowls of Soar Head, the only painted flames in the game. */
extern "C" const VapourTorch vapour_torches[] = {
    { 226, -8, -38, 32, 52, 90, 8, 1, 45 },
};
extern "C" const int vapour_torchCount = sizeof(vapour_torches) / sizeof(vapour_torches[0]);
