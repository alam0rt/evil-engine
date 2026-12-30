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

int  map_base_can(const char *id);          /* can this level be a base? Not where he flies or fights a boss */
/* What he does in it goes with its base. MAP_WATER: he swims with Finn, seen from above (the level FINN). */
enum { MAP_FOOT, MAP_WATER };
int  map_play_of(const char *base);
struct Stage *map_base(const char *base, int part);     /* the stage of the disc; to be closed. 0 = not one that can be a base */
struct Stage *map_new(const char *base, int part, int width, int height);       /* empty; 0 = no such stage */
struct Stage *map_new_far(const char *id, int part, int width, int height);      /* of any level, also one that he falls through: only to be looked at */
struct Stage *map_blank(const struct Stage *map);   /* the same without what was put into it */
/* The same with the tiles, backdrops and colours of another level (look.c); what he can do and what lives there stays
 * that of the base. look: 0 or "" = none. */
struct Stage *map_new_look(const char *base, int part, const char *look, int lookPart, int width, int height);
/* The same for a map that is made of that stage of the disc. In its own tileset, and with its size, it has all layers. */
struct Stage *map_new_copy(const char *base, int part, const char *look, int lookPart, int width, int height);
int  map_size(struct Stage *map, int width, int height, int dx, int dy);        /* what is there moves by dx, dy */
void map_parallax(struct Stage *map);       /* each far layer as fast as it can go without coming to its end */
int  map_save(const struct Stage *map, const char *path);
/* 0 = it cannot be read, and `why` says so; else `why` says what was left out, or is empty. */
struct Stage *map_load(const char *path, char *why, size_t size);
void map_air_new(EvilAir *air);             /* as the level has it */
void map_air_read(const char *words, EvilAir *air);     /* "own 0 fog 90 ...": the rest as in map_air_new() */
void map_air_limit(EvilAir *air);           /* each number within what is possible */
int  map_air(int level, int stage, EvilAirMap *out);        /* for evil_air_of */
/* ---- paths.c ---------------------------------------------------------------
 * The group of a thing that flies or moves is its path: 0 = none, else one of its level's, from 1 on, or one of the
 * map's own, from PATH_OWN on. The game gets the level's list with the map's after it. */
struct Stage;
struct StageObject;
struct StageZone;
enum { PATH_OWN = 1001 };
enum { PATH_ACROSS, PATH_DOWN, PATH_CIRCLE, PATH_EIGHT, PATH_SWOOP, PATH_LINE, PATH_RING, PATH_SHAPES };      /* the last two are drawn */
typedef struct MapPath MapPath;
enum { PATH_NEVER, PATH_CAN, PATH_FLIES };
int  path_kind(const struct StageObject *o);                    /* does its group say a path? PATH_FLIES: it should have one */
MapPath *path_of(struct Stage *s, const struct StageObject *o);     /* one of the map's own, or 0 */
MapPath *path_new(struct Stage *s, struct StageObject *o, const MapPath *like);     /* its own from now on; 0 = there are too many */
void path_limit(MapPath *p);
int  path_points(const MapPath *p, short (*to)[2], int most);   /* 8 steps from each to the next, and from the last to the first */
int  path_seen(const struct Stage *s, const struct StageObject *o, short (*to)[2], int most);   /* of any thing; how many */
void path_tidy(struct Stage *s);                                /* each has its own, and none is left over */
int  path_most(const struct Stage *s);                          /* how many its level has */
void *path_list(const struct Stage *s, struct StageObject *things);     /* for the game; the things' groups are changed to fit */
int  thing_wait(const struct StageObject *o);                   /* its group says when it begins: the least that is too late, in steps; or 0 */
int  path_first_line(const struct Stage *s);                    /* behind the map's own ones */
void map_exits(struct Stage *map);          /* they lead out of it */
void map_top(void *file, const struct Stage *map);          /* for stage_save */

/* ---- the maps that the player has ---- */
typedef struct MapEntry { char path[1200], title[41], author[41], key[17], base[5], play[12]; int part, width, height; } MapEntry;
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
enum { PLATFORM_FITTED = -1 };              /* its look: it was made of another tileset, and drawn along its ground */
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
    int  stage;                             /* 1 = no map by chance: this part itself */
    char play[12];                          /* a mode of play_mode.h, or empty */
    int  sparse;                            /* 0 to 3: how much of what he can do the way asks for */
    int  flow;                              /* FLOW_..: where the way goes, if not closed */
    int  movers, tricks;                    /* platforms that go; those with a clock or a switch. 0 = none, 1 = few, 2 = as the level has them, 3 = many */
    int  secrets;                           /* 0 to 3: how many hidden areas */
} MapRecipe;
enum { FLOW_ACROSS, FLOW_UP, FLOW_DOWN, FLOW_WINDING, FLOWS };
struct Joiner;
struct Lab; struct LabThing;
int map_bounce_gap(struct Stage *s, const struct Lab *lab, const struct LabThing *t, int x, int row, int part, int dir);     /* puts it into a gap that begins at tile x and goes to that side; how wide that is to be */
struct Stage *map_generate(const MapRecipe *r, struct Joiner *j);   /* j: of the base; 0 = it has no floor that can be used */

/* One to be seen from far away (mods/vapour/pc/far_halls.c): the same platforms by the same rules, but many ways
 * over and under each other, in clusters that climb and fall, with great dark holes between them. Nothing is in it to play with, and nothing is measured, so it is quick. */
typedef struct MapFar {
    const char *base;
    int part, width, height, seed;
    int empty;                              /* 0 to 255 */
    int open;                               /* round that row a gorge winds through it, 0 = none */
    int strip;                              /* not 0: only one long line of platforms, its floors within so many rows from MAP_STRIP on */
} MapFar;
enum { MAP_STRIP = 8 };
struct Stage *map_far(const MapFar *want);

/* ---- canal.c: maps with MAP_WATER ---------------------------------------------
 * Drawn on a grid of cells of 4 x 4 tiles: each is water or land, and its tiles, slopes and
 * walls follow from those beside it. The outermost ones are always land. */
enum { CANAL = 4 };
int  canal_map(const struct Stage *s);
int  canal_water(const struct Stage *s, int cx, int cy);
void canal_set(struct Stage *s, int cx, int cy, int water);     /* only says so: canal_lay makes it */
void canal_lay(struct Stage *s, int x0, int y0, int x1, int y1);    /* after a change in these cells */
void canal_lay_all(struct Stage *s);
void canal_exit(struct Stage *s, int cx, int cy);           /* there, and nowhere else */
int  canal_line(struct Stage *s, const char *line);         /* "map canal 3 0fe0"; 0 = no */
int  canal_thing(const struct StageObject *o);              /* can it be in the water? */
/* The walls that go down to the bottom, for asset 504: strips between lines, which are the last CANAL_LINES lists of
 * path_list(). `first` is the number of the first of them. */
enum { CANAL_LINES = 16 };
extern const short k_canalLines[CANAL_LINES][2][2];
void *canal_walls(const struct Stage *s, int first, unsigned short *count);
struct Stage *canal_generate(const MapRecipe *r);

/* ---- pieces.c: towers, windows, statues of the level that a map has its tiles from -------- */
enum { PIECE_STANDS, PIECE_INSIDE, PIECE_BUILDING, PIECE_LAYERS = 8 };
typedef struct Piece {
    int how, x, y, w, h;                    /* x, y: where the disc has it */
    int foot;                               /* so many rows are above the floor it stands on */
    int layers, layer[PIECE_LAYERS];        /* of the disc */
    unsigned short *cells[PIECE_LAYERS];
    unsigned char *kinds;                   /* what a building is to stand on */
} Piece;
const Piece *pieces_of(const struct Stage *map, int *count);
int  piece_window(int cell);                /* does that tile belong to a window? After pieces_of */
int  piece_layer(const struct Stage *map, int layer);       /* which of the map's is that layer of the disc? -1 = none */
void piece_put(struct Stage *map, const Piece *p, int x, int y, int ground);
struct JoinWall;
void pieces_strew(struct Stage *map, const struct JoinWall *wall);      /* some where they fit; what is played stays */

/* ---- look.c: another tileset -----------------------------------------------------
 * The ground, things and zones are kept as they are. Only what is drawn is made anew, along the ground.
 * from: a map, or a stage of the disc, which becomes one. before: the same map when it had this tileset last, or 0. */
struct Stage *map_switched(const struct Stage *from, const char *look, int part, const struct Stage *before);   /* 0 = not possible */
struct Stage *map_dressed(const struct Stage *map);         /* a copy with nothing but what is drawn by itself; no set pieces */
struct Stage *map_from_stage(const char *base, int part, const char *look, int lookPart);   /* 0 = not possible */
void map_dress(struct Stage *map);                          /* draws all of its ground */
int  map_thing_ok(const struct Stage *map, struct StageObject *o);     /* can it be in a map? */
int  map_zone_ok(const struct Stage *map, struct StageZone *z);

/* ---- check_map.c: can it be played? ------------------------------------------ */
enum { MAP_WRONG = 2, MAP_ODD = 1, MAP_PC_ONLY = 0, MAP_FINE = -1 };   /* not legal; worth a look; too much for a PlayStation; good to know */
#define MAP_LOST "THE EXIT LOOKS OUT OF REACH"
#define MAP_CUT "CUT OFF AT ITS"             /* what the generator joins often is: said, but no reason to make another */
#define MAP_HARD "ONLY THE HARDEST JUMPS LEAD TO THE EXIT"
#define MAP_WITH "CAN BE FINISHED "
typedef struct MapIssue { int how, x, y; char text[100]; } MapIssue;       /* x, y: tiles, or -1 */
int  map_check(const struct Stage *map, MapIssue *out, int most);   /* the worst first; how many */
typedef struct MapLoad { int things, thingsMost, tiles, tilesMost, area, areaMost, near, nearMost; } MapLoad;
void map_load_of(const struct Stage *map, MapLoad *out);    /* and the most that a stage of the disc has */
/* ---- check_look.c: is something cut off? ---- */
typedef struct MapCut { int layer, x, y, side, tiles; } MapCut;    /* in tiles of the layer; side: top, bottom, left, right */
int  map_cuts(const struct Stage *map, int own, MapCut *out, int most);
const char *map_cut_side(int side);
void map_cut_place(const struct Stage *map, const MapCut *c, int *x, int *y);
void map_cuts_all(void);
void map_scenery_all(const char *folder);
void map_scenery(struct Stage *map);        /* nothing behind the ground hangs in the air; for a new map */
void map_picture(const struct Stage *map, const char *path);
void map_test(const char *folder);          /* for tests: makes, saves, reads and checks many */
void map_reach_test(void);                  /* PORT_TEST_REACH: is the exit found in the stages of the disc? */
void map_ground(const char *path);          /* for tools/make_par.py */

const char *map_folder(void);               /* where they are, with a separator at its end; 0 in tests without PORT_MAPS */

#ifdef __cplusplus
}
#endif
#endif
