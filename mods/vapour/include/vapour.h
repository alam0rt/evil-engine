/* =============================================================================
 * vapour.h  --  what is in the air of a place, and what moves it
 * =============================================================================
 * game/vapour_places.cc has a row for each place with something in its air;
 * everywhere else nothing happens. game/vapour.cc watches the sprites there and
 * hands on what they do. All of this is in whole numbers and the same on the
 * PlayStation; vapour_render draws it, in pc/ or psx/.
 * ========================================================================== */
#ifndef VAPOUR_H
#define VAPOUR_H
#ifdef __cplusplus
extern "C" {
#endif

/* What a sprite does to the air besides moving through it. */
typedef struct VapourCue {
    unsigned sprite;
    short frame;            /* when this picture starts, or one of those below     */
    short down;             /* it pushes that much air down, in pixels per step    */
    short lift;             /* so many pixels above its middle                     */
} VapourCue;
enum { VAPOUR_DROPS = -1,   /* when its upper edge comes down: wings               */
       VAPOUR_CALM = -2 };  /* never, and it does not stir the air when it moves   */

typedef struct VapourPlace {
    unsigned char level, stage;
    unsigned char r, g, b;
    short depth;            /* it is in front of what is that far back             */
    unsigned hide;          /* the layers it takes the place of, a bit for each:
                             * 1 = the first in the level's file; 0 = none         */
    const VapourCue *cues;
    int cueCount;
} VapourPlace;

extern const VapourPlace vapour_places[];
extern const int vapour_placeCount;

/* Position on screen, impulse in pixels per step. Positive y is down. */
typedef struct Puff { short x, y, dx, dy, flap; } Puff;
enum { MAX_PUFFS = 16 };

/* Origin in eighths of a game pixel, time in game steps. */
typedef struct VapourField {
    int x, y;
    unsigned time;
    unsigned char r, g, b;
    int count;
    Puff puffs[MAX_PUFFS];
} VapourField;

/* ---- for the calls that ../patches.py puts into the game ------------------ */
extern int vapour_collect;
void vapour_stage(int level, int stage);    /* its layers are made next            */
void vapour_layer(int number, void *grid);
void vapour_begin(void *world);
void vapour_sprite(void *entity);
int vapour_depth(void *world);              /* 0 = nothing to draw                 */
int vapour_hides(void *grid);
void vapour_draw(void);

/* ---- what pc/ and psx/ have to say ---------------------------------------- */
int vapour_wanted(void);
const VapourPlace *vapour_elsewhere(void);  /* for a stage without a row, or 0     */
void vapour_render(const VapourField *field, void *ot, int buffer);
void vapour_grid(const VapourField *field, void *ot, int buffer);  /* the console's */

#ifdef __cplusplus
}
#endif
#endif
