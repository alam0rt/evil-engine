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
typedef struct EvilAir {
    short own;                              /* 1 = what the level has that it is made of, as the player has set it, and nothing below */
    short fog, high;                        /* on the floors: how thick, in percent, and how many pixels high */
    short r, g, b;                          /* its colour: how much light it gives back */
    short wind, weather;                    /* sixteenths of a pixel in a step, to the right; 1 = it comes and goes */
    short grains, count;                    /* AIR_SNOW and so on */
    short sky, thick;                       /* between the far layers: AIR_CLOUDS or AIR_HAZE, of 0 to 100 percent */
    short skyR, skyG, skyB;
    short birds, most;                      /* a flock every so many seconds, 0 = never; of so many */
} EvilAir;
/* The least and the most of each, in that order. */
#define AIR_LIMITS { { 0, 1 }, { 0, 200 }, { 12, 120 }, { 0, 120 }, { 0, 120 }, { 0, 120 }, { -64, 64 }, { 0, 1 }, \
    { 0, 3 }, { 0, 3000 }, { 0, 2 }, { 0, 100 }, { 0, 220 }, { 0, 220 }, { 0, 220 }, { 0, 120 }, { 1, 16 } }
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
