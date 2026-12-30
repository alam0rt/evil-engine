/* =============================================================================
 * joiner.h  --  platforms of any width, made of what a stage has
 * =============================================================================
 * The floors of a stage are cut into strips one tile wide, with all that hangs on them.
 * A platform is a row of such strips. Two may stand side by side if they did so on the
 * disc, or if the new neighbour looks nearly like the one that was there, and the floor
 * goes on at the same height. A stage whose pieces do not repeat gives only its own
 * pieces, whole: so the width can be another than was asked for, but no join is seen.
 * ========================================================================== */
#ifndef JOINER_H
#define JOINER_H
#ifdef __cplusplus
extern "C" {
#endif

enum { JOIN_UP = 3, JOIN_DOWN = 21, JOIN_ROWS = JOIN_UP + JOIN_DOWN, JOIN_WIDE = 200, JOIN_SEEN = 75, JOIN_BESIDE = 9 };

/* In `look`: nothing is to end where it went on, if that can be. Those without it come from older maps, and stay as they are. */
enum { JOIN_NEAT = 1 << 30, JOIN_ENDS = 1 << 29 };      /* JOIN_ENDS, with it: rather ends that are made as ends, and nothing cut off flat below */

typedef struct Joiner Joiner;
struct Stage;
typedef struct Platform {
    int width;                              /* of what one stands on */
    int count, before;                      /* strips; so many of them are left of it */
    int strip[JOIN_WIDE + 2 * JOIN_BESIDE];
    int worst, joins;                       /* 0 = all as on the disc, JOIN_SEEN = one begins to see it */
    int torn;                               /* so many of its strips go on above or below what a strip holds */
    int sliced;                             /* with JOIN_NEAT: so many pixels of it end in a straight line where it went on */
    int ends, stump;                        /* made with JOIN_ENDS; so many pixels below its floor are cut off flat */
    int cut;                                /* 1 = an end where it went on: this stage has none that fits */
} Platform;

Joiner *joiner_new(const struct Stage *disc);       /* 0 = it has no floor */
void joiner_free(Joiner *j);
/* The width that comes nearest to `width`. `look`: another one each time. */
int  joiner_make(Joiner *j, int width, int look, Platform *out);
/* How many rows of it are solid, and how many have a picture, from its floor down. */
void joiner_depth(const Joiner *j, const Platform *p, int *solid, int *seen);
/* So many of its tiles would meet something that is there already: one of both would be cut off. */
int  joiner_clash(const Joiner *j, const Platform *p, const struct Stage *to, int x, int y);
/* Its floor begins at that tile. Into a stage made of the same tiles. */
void joiner_put(const Joiner *j, const Platform *p, struct Stage *to, int x, int y);
/* Takes away what it has put there and what is still as it was. gone: a byte for each tile of the stage, 1 = it was. */
void joiner_take(const Joiner *j, const Platform *p, struct Stage *from, int x, int y, unsigned char *gone);
/* As joiner_put, but only there. */
void joiner_put_back(const Joiner *j, const Platform *p, struct Stage *to, int x, int y, const unsigned char *gone);
/* Each of its tiles, in the order in which they are drawn; x, y: from the first tile of its floor. */
void joiner_each(const Joiner *j, const Platform *p, void (*got)(void *with, int layer, int x, int y, int cell), void *with);
/* Along ground that is there already, for look.c: n tiles, each so high (0 to 16) at its two sides. after: the strip that is to
 * the left of it, or -1; deep: so many rows below the floor there is room, and it looks for pieces that end there by
 * themselves; ends: 1 = nothing stands at its left, 2 = nor at its right. 0 = it has no such pieces. */
int  joiner_fit(const Joiner *j, int n, const unsigned char (*high)[2], const unsigned char *deep, int after, int ends, int look, Platform *out);
/* What a solid wall is filled with, again and again: a piece without holes from inside a wall of the stage, whose
 * sides go together. w = 0: it has none. */
enum { WALL_WIDE = 8, WALL_HIGH = 8, WALL_LAYERS = 4 };
typedef struct JoinWall {
    int w, h, layers, layer[WALL_LAYERS];                   /* of the disc */
    unsigned short cell[WALL_LAYERS][WALL_WIDE * WALL_HIGH];
} JoinWall;
const JoinWall *joiner_wall(const Joiner *j);
/* For tests: platforms of several widths for each stage of the disc, as pictures and numbers. */
void joiner_test(const char *folder);

#ifdef __cplusplus
}
#endif
#endif
