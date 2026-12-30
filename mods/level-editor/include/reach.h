/* =============================================================================
 * reach.h  --  where can Klaymen get to in a map?
 * =============================================================================
 * What he can do comes from lab.h: the game has done it before, and here those arcs are laid over the map, pixel by pixel.
 * From all places of one height he sets off at once, and in each step he can be anywhere between as far to one side and as
 * far to the other as the arc allows, where nothing is in the way.
 *
 * What is not looked at: whether an enemy is in the way, when a moving platform is where (he can wait for it), special
 * weapons, and what a switch does later.
 * ========================================================================== */
#ifndef REACH_H
#define REACH_H
#include "lab.h"
#ifdef __cplusplus
extern "C" {
#endif

struct Stage;
enum { REACH_CELL = 4 };                    /* pixels of the map for each byte of `at` */
enum { REACH_AIR = 1, REACH_FLOOR = 2, REACH_PLACE = 4 };      /* he flies by; he stands there; REACH_PLACE: a platform or something to bounce on that he gets to */
typedef struct Reach { int w, h; unsigned char *at; } Reach;
/* One jump and no more, for the editor; nothing throws him up; without the run button; without jumping at all. */
enum { REACH_ONCE = 1, REACH_NO_BOUNCE = 2, REACH_NO_RUN = 4, REACH_NO_JUMP = 8 };
/* What it takes to get somewhere, the easiest first. */
enum { REACH_WALKS = 1, REACH_JUMPS, REACH_RUNS, REACH_BOUNCES, REACH_LEVELS };
/* x, y: a pixel; the floor below it. part: how much of each arc to the side he uses, in percent: 100 = all that there is. */
Reach *reach_from(const struct Stage *map, const Lab *lab, int x, int y, int part, int flags);
/* All of these at once. */
typedef struct ReachAll { Reach *by[REACH_LEVELS]; } ReachAll;
int  reach_all(ReachAll *all, const struct Stage *map, const Lab *lab, int x, int y, int part);     /* 0 = no lab */
void reach_all_free(ReachAll *all);
const char *reach_word(int level);          /* "WALKING" ... */
int  reach_thing(const ReachAll *all, const struct Stage *map, const Lab *lab, int i);      /* can he take it? With which level, 0 = no; -1 = nothing to take */
int  reach_leaves(const Reach *r, const struct Stage *map, const Lab *lab, int i);
int  reach_exit(const ReachAll *all, const struct Stage *map, const Lab *lab, int i);       /* the same for a teleporter */
int  reach_rise(const Lab *lab, int part);  /* so many tiles up with one jump */
void reach_free(Reach *r);
int  reach_box(const Reach *r, int l, int t, int right, int b, int what);     /* pixels: is any of that in it? */
/* How wide a gap can be, in tiles, if the next floor is `up` tiles higher (below 0: lower). */
int  reach_gap(const Lab *lab, int up, int part);
#ifdef __cplusplus
}
#endif
#endif
