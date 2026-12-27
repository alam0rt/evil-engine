/* =============================================================================
 * maps.h  --  maps of one's own: files that end in .smm
 * =============================================================================
 * A map is made of what one stage of the disc has (its base): its tiles, far layers,
 * sprites and sounds. The ground, the things and the size are its own. The file is text and
 * holds none of the game's art: it names each tile and sprite by a check sum, so a map
 * from another disc finds them, or says what is missing. See README.md for the lines.
 *
 * A map can come from a stranger. Nothing in it is run, and every number is looked at
 * before it is used; what does not fit is left out, and is counted.
 * ========================================================================== */
#ifndef MAPS_H
#define MAPS_H
#include <stddef.h>
#include "map_air.h"
#ifdef __cplusplus
extern "C" {
#endif

struct Stage;
enum {
    MAP_LEVEL = 29,                         /* its number as a level: own_stage.h */
    MAP_WIDE = 1200, MAP_HIGH = 400, MAP_NARROW = 21, MAP_LOW = 16, MAP_CELLS = 160000,     /* tiles */
    MAP_THINGS = 1200, MAP_BYTES = 8 << 20
};

int  map_base_can(const char *id);          /* can this level be a base? Not where he swims, flies or fights a boss */
struct Stage *map_new(const char *base, int part, int width, int height);       /* empty; 0 = no such stage */
struct Stage *map_blank(const struct Stage *map);   /* the same without what was put into it */
int  map_size(struct Stage *map, int width, int height, int dx, int dy);        /* what is there moves by dx, dy */
void map_parallax(struct Stage *map);       /* each far layer as fast as it can go without coming to its end */
int  map_save(const struct Stage *map, const char *path);
/* 0 = it cannot be read, and `why` says so; else `why` says what was left out, or is empty. */
struct Stage *map_load(const char *path, char *why, size_t size);
void map_air_new(EvilAir *air);             /* as the level has it */
void map_air_read(const char *words, EvilAir *air);     /* "own 0 fog 90 ...": the rest as in map_air_new() */
void map_air_limit(EvilAir *air);           /* each number within what is possible */
int  map_air(int level, int stage, EvilAirMap *out);        /* for evil_air_of */
void map_exits(struct Stage *map);          /* they lead out of it */
void map_top(void *file, const struct Stage *map);          /* for stage_save */

/* ---- the maps that the player has ---- */
typedef struct MapEntry { char path[1200], title[41], author[41], key[17], base[5]; int part, width, height; } MapEntry;
int  map_peek(const char *path, MapEntry *out);             /* the first lines of the file; 0 = it is not a map */
int  map_list(MapEntry *out, int most);
int  map_save_own(const struct Stage *map, char *path, size_t size);    /* path: where it was read from, or empty: named by its title */
/* A file from someone else: read, looked at and written again, so that only what is known is kept. 0 = no, and why. */
int  map_import(const char *from, char *path, size_t size, char *why, size_t whySize);

/* The one that is played as MAP_LEVEL. It keeps a copy. */
void map_use(const struct Stage *map, const char *path);
const char *map_used_path(void);
const struct Stage *map_used(void);
unsigned map_used_sum(void);                /* of all that is in it: best times are for one map as it is */

/* ---- platforms.c: what is made of tiles that join up, and stays one thing ------- */
struct Joiner *platform_joiner(const struct Stage *s);      /* for its base; kept until another is asked for. 0 = no floor */
/* Its floor begins at that tile; one that touches others on the same line becomes one with them. Its number, or -1. */
int  platform_add(struct Stage *s, struct Joiner *j, int x, int y, int width, int look);
void platform_remove(struct Stage *s, struct Joiner *j, int i);     /* the last one gets its number */
int  platform_at(const struct Stage *s, int x, int y);      /* -1 = none */

/* ---- generate.c: a map out of nothing ---------------------------------------- */
typedef struct MapRecipe {
    char base[5];
    int  part, width, height, seed;
    int  closed;                            /* 0 = platforms over a pit; 1 = floors above each other, no pit */
    int  rough, enemies, treats;            /* 0 to 3 */
} MapRecipe;
struct Joiner;
struct Stage *map_generate(const MapRecipe *r, struct Joiner *j);   /* j: of the base; 0 = it has no floor that can be used */

/* ---- check_map.c: can it be played? ------------------------------------------ */
enum { MAP_WRONG = 2, MAP_ODD = 1, MAP_PC_ONLY = 0 };   /* not legal; worth a look; too much for a PlayStation */
typedef struct MapIssue { int how, x, y; char text[100]; } MapIssue;       /* x, y: tiles, or -1 */
int  map_check(const struct Stage *map, MapIssue *out, int most);   /* the worst first; how many */
typedef struct MapLoad { int things, thingsMost, tiles, tilesMost, area, areaMost, near, nearMost; } MapLoad;
void map_load_of(const struct Stage *map, MapLoad *out);    /* and the most that a stage of the disc has */
void map_test(const char *folder);          /* for tests: makes, saves, reads and checks many */

const char *map_folder(void);               /* where they are, with a separator at its end; 0 in tests without PORT_MAPS */

#ifdef __cplusplus
}
#endif
#endif
