/* Every sprite of the game that gives light, and in which of its pictures. All of the light is tuned here.
 * Found by looking at all 392 animations of the disc: what is bright and see-through, and then by eye. */
#include "asset_names.hh"
#include "vapour.h"

/* What burns: its light comes and goes softly, and flickers. What is sudden: at once, and goes where the sprite goes. */
enum { BURNS, SUDDEN };

extern "C" const VapourShine vapour_shines[] = {
    /* sprite, its pictures from and to, kind, reach in pixels, colour in percent */
    { SPR_OBJECT_FIRE_BALL, 0, 19, BURNS, 230, 190, 105, 45 },          /* the burning skulls: Castle, Worm Graveyard */
    { SPR_OBJECT_FIRE_PLATFORM, 0, 5, BURNS, 200, 170, 100, 38 },       /* the Boiler's vents */
    { SPR_OBJECT_FIRE_PLATFORM, 6, 9, BURNS, 160, 130, 70, 25 },
    { SPR_OBJECT_FIRE_PLATFORM, 10, 13, BURNS, 110, 60, 30, 10 },
    { SPR_OBJECT_FIRE_WALL, 0, 12, BURNS, 260, 180, 115, 48 },          /* and its large jets */
    { SPR_OBJECT_FIRE_WALL, 13, 15, BURNS, 130, 70, 40, 15 },
    { SPR_CLAYBALL_PARALLAX_C, 1, 37, BURNS, 190, 150, 90, 32 },        /* the bowls of Soar Head; picture 0 is an axe */
    { SPR_FLARE_DISC_6, 0, 0, BURNS, 130, 85, 52, 48 },                 /* the lamp on a password sign */
    { SPR_OBJECT_CURLY_BONUS_EXIT, 0, 0, BURNS, 70, 10, 34, 40 },       /* the swirl to a bonus room */
    { 0x6A351094, 0, 7, BURNS, 110, 58, 30, 60 },                       /* a Universe Enema that waits to be taken */
    { 0x222222D8, 0, 0, BURNS, 150, 14, 48, 90 },                       /* beams below the electric platforms of Evil Engine 9 */
    { 0x082E03D8, 0, 0, BURNS, 120, 14, 48, 90 },
    { 0x262E0319, 0, 0, BURNS, 90, 14, 48, 90 },

    { SPR_PROJECTILE_FIRE_SHOT_1, 0, 9, SUDDEN, 170, 150, 88, 34 },     /* Joe-Head-Joe spits them */
    { SPR_OBJECT_SPARKS, 0, 5, SUDDEN, 80, 90, 48, 14 },                /* from the glowing monkeys of the Shrines */
    { SPR_PROJECTILE_NORMAL_BALL, 0, 5, SUDDEN, 110, 36, 80, 16 },      /* Klaymen's green shots */
    { SPR_PROJECTILE_ROBOT, 0, 5, SUDDEN, 110, 85, 24, 24 },
    { 0x987140D0, 0, 4, SUDDEN, 80, 70, 65, 30 },                       /* yellow shots at the Elevated Structure of Terror */
    { SPR_FX_EXPLODE_NORMAL, 0, 3, SUDDEN, 180, 150, 120, 60 },
    { SPR_FX_EXPLODE_NORMAL, 4, 6, SUDDEN, 140, 40, 64, 54 },
    { SPR_FX_EXIT_DISAPPEAR, 0, 4, SUDDEN, 90, 60, 64, 16 },
    { SPR_FX_PICKUP_SPARKLE, 0, 3, SUDDEN, 60, 20, 30, 64 },
    { SPR_KLAY_DIE_EXPLODE, 15, 16, SUDDEN, 220, 75, 82, 122 },       /* the star in the middle of it */
    { SPR_KLAY_CAR_EXPLODE, 2, 3, SUDDEN, 220, 75, 82, 122 },
    { 0x02A10C60, 0, 0, SUDDEN, 220, 120, 60, 115 },                    /* the Universe Enema: a burst, a glow, a galaxy, a fire */
    { 0x02841E65, 0, 9, SUDDEN, 170, 95, 36, 80 },
    { 0x0A921E2C, 0, 17, SUDDEN, 220, 40, 75, 130 },
    { 0x0A921E2C, 18, 34, SUDDEN, 300, 180, 125, 75 },

    { SPR_BOSS_WIZARD_ATTACK_LIGHTNING_01, 0, 3, SUDDEN, 170, 16, 100, 60 },    /* the Monkey Mage */
    { SPR_BOSS_WIZARD_ATTACK_LIGHTNING_01, 4, 14, SUDDEN, 240, 90, 95, 180 },
    { SPR_BOSS_WIZARD_ATTACK_LIGHTNING_01, 15, 20, SUDDEN, 170, 16, 100, 60 },
    { 0x024D704E, 0, 33, SUDDEN, 150, 14, 85, 14 },
    { 0x883D14B4, 0, 16, SUDDEN, 150, 14, 85, 14 },
    { 0x08DE7215, 0, 20, SUDDEN, 150, 14, 85, 14 },
    { SPR_BOSS_WIZARD_DIE_LIGHTNING_01, 0, 6, SUDDEN, 150, 14, 85, 14 },
    { 0x0244655D, 0, 9, SUDDEN, 170, 110, 28, 12 },
};
extern "C" const int vapour_shineCount = sizeof(vapour_shines) / sizeof(vapour_shines[0]);

/* A thing of the level with a light of its own, whatever becomes of it: level, type, how far above its place, and the same. */
extern "C" const VapourNook vapour_nooks[] = {
    { 20, 99, 30, 100, 34, 44, 15 },    /* the holes in the walls of the Castle, in which a monkey with a spear lives */
};
extern "C" const int vapour_nookCount = sizeof(vapour_nooks) / sizeof(vapour_nooks[0]);

/* How strong all of it is in a level, in percent. The Castle is nearly black, so it needs all; elsewhere there is light already. */
extern "C" const VapourDim vapour_dims[] = { { 20, 100 }, { 0, 65 } };
