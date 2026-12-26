#include "vapour.h"

/* 0 to 255, another one for each n, and the same each time. */
static int Any(unsigned n) {
    n = (n ^ (n >> 7) ^ 0x5A17) * 0x9E3779B1u;
    n = (n ^ (n >> 15)) * 0x85EBCA6Bu;
    return n >> 24;
}
/* From one of them to the next without a corner. */
static int Between(unsigned time, int every, unsigned which) {
    unsigned n = time / every;
    int f = (time % every) * 256 / every;
    int a = Any(n + which), b = Any(n + 1 + which);
    f = f * f * (768 - 2 * f) >> 16;
    return a + ((b - a) * f >> 8);
}

extern "C" void vapour_wind(const VapourWind *w, unsigned time, int *x, int *y) {
    int bx = w->x * 16, by = w->y * 16;
    if (w->every > 0) {
        /* Squared: most of the time it is not far from the least, and then a gust comes. */
        int g = Between(time, w->every, 0), s = Between(time, w->every * 3, 1000) - 128;
        int more = 256 + w->gust * (g * g >> 8) / 100, turn = w->sway * s / 100;
        int tx = bx - (by * turn >> 7), ty = by + (bx * turn >> 7);
        bx = tx * more >> 8;
        by = ty * more >> 8;
    }
    *x = bx;
    *y = by;
}
