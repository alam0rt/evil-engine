#include "asset_names.hh"
#include "vapour.h"

#define COUNT(list) (sizeof(list) / sizeof(list[0]))

static const VapourCue soarHead[] = {
    /* The yellow bird brings its wings down on 3..5 of 10. */
    { SPR_OBJECT_FLIGHTY_BIRD_FLY, 4, 12, 0 },
    /* The chute opens wide on 3, then settles. While gliding the
     * wings stay spread and the body leaves a steady wake. */
    { SPR_KLAY_FLIGHTY_CHUTE_OPEN, 4, 18, 20 },
    { SPR_SMALL_BIRD_FLY_01, VAPOUR_DROPS, 6, 0 },
    { SPR_OBJECT_BALL_COLLECT_ONE, VAPOUR_CALM, 0, 0 },
    { SPR_FX_PICKUP_SPARKLE, VAPOUR_CALM, 0, 0 },
};

/* The floating boxes with a hint: the text, and what is behind it. */
extern "C" const unsigned vapour_shown[] = { SPR_OBJECT_TEXT_BOX_MESSAGES, SPR_OBJECT_TEXT_BOX };
extern "C" const int vapour_shownCount = COUNT(vapour_shown);

/* Nothing is in the air there but what the fires do. */
#define FIRES(level) { level, 0, 0, 0, 0, 0, 0, 0, 0, 1, VAPOUR_NOTHING, 0, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 }

/* The Castle: fog in front of Klaymen (1000) and behind the ramparts (1050 and more), and its burning skulls. */
#define CASTLE(stage, thick, high) { 20, stage, 60, 30, 27, 1040, 0, 0, 0, 1, VAPOUR_NOTHING, 0, { 0, 0, 0, 0, 0, 15 }, 1, thick, high }

/* Monkey Shrines: mist from the pool and the falls, which the wind takes over the floors and off the blocks. */
#define SHRINE(stage, r, g, b, thick, high) { 3, stage, r, g, b, 1040, 0, 0, 0, 1, VAPOUR_NOTHING, 0, { 14, 0, 0, VAPOUR_WEATHER, 0, 20 }, 1, thick, high }

extern "C" const VapourPlace vapour_places[] = {
    /* level, stage, tint, depth, layers to hide, cues; among, grains, how many, wind; fires; fog, how high */
    FIRES(0),               /* wherever something explodes */
    { 18, 1, 46, 58, 66, 800, 1 | 2, soarHead, COUNT(soarHead), 0, 0, 0, { 0, 0, 0, 0, 0, 0 }, 0, 0, 0 },   /* Soar Head: its two strips of clouds */
    SHRINE(1, 25, 21, 11, 90, 44),
    SHRINE(2, 22, 12, 31, 90, 44),
    SHRINE(3, 18, 16, 14, 110, 52),
    SHRINE(4, 19, 17, 8, 110, 52),
    FIRES(6),               /* the Boiler: its vents */
    /* Sno, where it snows. */
    { 7, 3, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_SNOW, 2600, { 42, 0, 0, VAPOUR_WEATHER, 0, 24 }, 1, 0, 0, 1 },
    CASTLE(1, 115, 52),
    CASTLE(2, 115, 52),
    CASTLE(3, 115, 52),
    CASTLE(4, 115, 52),
    CASTLE(5, 115, 52),
    /* Evil Engine #9: motes of dust in the hard light, and air that hardly moves. */
    { 25, 1, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 25, 2, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 25, 3, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 25, 4, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 25, 5, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    /* Shards: in its shafts. */
    { 19, 1, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 19, 2, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 19, 3, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 19, 5, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    { 19, 6, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_MOTES, 1300, { 2, -1, 60, 170, 60, 26 }, 1, 0, 0 },
    /* Ynt Death Garden: a little pollen on what he walks on. */
    { 11, 1, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    { 11, 2, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    { 11, 3, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    { 11, 4, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    { 11, 5, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    { 11, 6, 0, 0, 0, 1040, 0, 0, 0, 1, VAPOUR_POLLEN, 560, { 0, 0, 0, 0, 0, 25 }, 1, 0, 0 },
    FIRES(23),              /* Worm Graveyard: burning skulls */
};
extern "C" const int vapour_placeCount = COUNT(vapour_places);
