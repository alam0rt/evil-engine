#ifndef VAPOUR_BEAMS_H
#define VAPOUR_BEAMS_H
#include "surface.h"
/* Dust in the light of this step, after vapour_beams(): they are only read when all is drawn. */
void beams_motes(const Dot *dots, int count, int buffer);
/* Fireflies shine on what is near them (fireflies.c): how many. */
enum { MOST_FLIES = 96 };
int fireflies_glows(BeamGlow *out, int room);
#endif
