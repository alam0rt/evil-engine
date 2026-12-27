/* =============================================================================
 * map_air.h  --  what a map wants in its air: fog, wind, clouds, snow, birds
 * =============================================================================
 * Of a map that a player has made (level-editor), for whoever draws it (vapour). Every number
 * is looked at when it is read from a file, see AIR_LIMITS.
 * ========================================================================== */
#ifndef EVIL_AIR_H
#define EVIL_AIR_H
#ifdef __cplusplus
extern "C" {
#endif

enum { AIR_NOTHING, AIR_SNOW, AIR_DUST, AIR_EMBERS, AIR_GRAINS };
enum { AIR_CLEAR, AIR_CLOUDS, AIR_HAZE, AIR_SKIES };
enum { AIR_STEADY, AIR_WEATHER, AIR_GUSTS, AIR_WINDS };
typedef struct EvilAir {
    short own;                              /* 1 = what the level has that it is made of, as the player has set it, and nothing below */
    short fog, high;                        /* on the floors: how thick, in percent, and how many pixels high */
    short r, g, b;                          /* its colour: how much light it gives back */
    short fogSize, fogSpeed;                /* of its puffs, in percent */
    short wind, up;                         /* sixteenths of a pixel in a step, to the right, and up */
    short weather;                          /* AIR_WEATHER: it comes and goes with that of the clouds. AIR_GUSTS: as follows */
    short gust, every;                      /* so many percent stronger, every so many seconds */
    short sway, swirl;                      /* it turns up and down, in percent; how long its eddies live, in hundredths */
    short stir;                             /* how much whoever moves in it stirs it, in percent */
    short grains, count, large;             /* AIR_SNOW and so on; how many; so many percent of them are large */
    short sky, thick;                       /* between the far layers: AIR_CLOUDS or AIR_HAZE, of 0 to 100 percent */
    short skySize, skySpeed;                /* in percent; less than 0 = to the right */
    short skyR, skyG, skyB;                 /* all 0 = as what is furthest */
    short birds, most;                      /* a flock every so many seconds, 0 = never; of so many */
} EvilAir;
/* The least and the most of each, in that order, and what a file that does not say it means. */
#define AIR_LIMITS { { 0, 1, 1 }, { 0, 200, 0 }, { 12, 120, 40 }, { 0, 120, 0 }, { 0, 120, 0 }, { 0, 120, 0 }, { 30, 400, 100 }, { 0, 400, 100 }, \
    { -64, 64, 0 }, { -32, 32, 0 }, { 0, 2, 0 }, { 0, 300, 100 }, { 1, 30, 4 }, { 0, 100, 0 }, { 0, 60, 20 }, { 0, 300, 100 }, \
    { 0, 3, 0 }, { 0, 3000, 0 }, { 0, 100, 25 }, { 0, 2, 0 }, { 0, 100, 0 }, { 40, 300, 100 }, { -300, 300, 100 }, \
    { 0, 220, 0 }, { 0, 220, 0 }, { 0, 220, 0 }, { 0, 120, 0 }, { 1, 16, 6 } }
enum { AIR_NUMBERS = sizeof(EvilAir) / sizeof(short) };

typedef struct EvilAirMap {
    const EvilAir *air;
    int level, part;                        /* of the disc, which it is made of */
    const signed char *from;                /* which of the layers there each of its own is */
    int layers;
} EvilAirMap;
/* Is a map of a player's being made ready? 0 = no. events.cc has it, whoever has maps sets it. */
extern int (*evil_air_of)(int level, int stage, EvilAirMap *out);

#ifdef __cplusplus
}
#endif
#endif
