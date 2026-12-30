/* grains.h -- loose things in the air: they fly, fall, lie on the ground in heaps, and are
 * taken along again. All in pixels of the level, and pixels per step. */
#ifndef VAPOUR_GRAINS_H
#define VAPOUR_GRAINS_H

#include "surface.h"

enum { GRAINS_MOST = 8192, GRAIN_FINE = 6 /* VAPOUR_FINE */, GRAIN_KINDS = 7 };

typedef struct GrainKind {
    const char *name;
    float weight;                       /* how much faster it falls in each step    */
    float drag;                         /* 0 to 1: how much of the air's speed it takes in a step */
    float lift;                         /* air that fast takes it off the ground    */
    int   slope;                        /* it slides off where the ground goes down within that many pixels:
                                         * 1 = steep heaps, 6 = nearly flat         */
    int   lie;                          /* so many percent may lie about            */
    int   large;                        /* so many percent are two pixels wide      */
    int   life;                         /* steps until it is gone, 0 = for ever     */
    int   dust;                         /* so many percent of those with a life have none: they are heavier and lie on
                                         * the ground until they are stirred up, and come down again */
    unsigned char colours[4][3];        /* any of them; with a life one after the other */
} GrainKind;
extern const GrainKind grain_kinds[GRAIN_KINDS];

typedef struct GrainAir {               /* what the air does at a place             */
    void (*speed)(float x, float y, float *dx, float *dy);
    int  (*blocked)(int x, int y);
    int  (*turned)(float *x, float *y, float *dx, float *dy);   /* somebody was in its way; or 0 */
    int  l, t, r, b;                    /* there are grains in here                 */
    float windX, windY;
    int large;                          /* so many percent of them are; 0 = as of its kind, less = none */
} GrainAir;

void grains_reset(void);
void grains_step(const GrainAir *air, int kind, int count);
/* As they are to be drawn, l and t at 0, 0; how many. lit: 128 = in their own colours. flakes: snow that flies looks like the level's. */
int  grains_dots(Dot *out, int most, int l, int t, const unsigned char *lit, int flakes);
/* The same for motes, which are only seen where light falls on them: r is how bright each is now, g is not 0 if it lies. */
int  grains_motes(Dot *out, int most, int l, int t);
int  grains_lying(void);
int  grains_at(int i, int *x, int *y);  /* 0 = no more of them                      */

#endif
