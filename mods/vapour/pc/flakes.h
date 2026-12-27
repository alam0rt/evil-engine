/* flakes.h -- the snow of Sno 3: each flake that the level's own two layers show, by itself. */
#ifndef VAPOUR_FLAKES_H
#define VAPOUR_FLAKES_H

/* A flake as it was drawn, around its middle. */
typedef struct FlakeDot { signed char x, y; unsigned char r, g, b; } FlakeDot;
typedef struct Flake { const FlakeDot *dots; int count; } Flake;
int flakes_any(unsigned any, Flake *out);       /* for snow among the walls: most are dots. 0 = none are known */
/* Small whirls that everything in the wind goes through, in pixels per step; x, y in the level. */
void flakes_whirl(float x, float y, float *dx, float *dy);
void flakes_step(unsigned time);

#endif
