/* disc_tiles.h -- the tiles of a part of a level, as they are on the player's disc. */
#ifndef VAPOUR_DISC_TILES_H
#define VAPOUR_DISC_TILES_H
#include "../../level-editor/include/stage.h"
#include <string.h>

typedef struct DiscTiles { const unsigned char *px, *which, *palettes; int big, all; } DiscTiles;
static inline DiscTiles tiles_in(const Stage *s) {
    DiscTiles t = { stage_asset(s->tileFile, 300, 0), stage_asset(s->tileFile, 301, 0), stage_asset(s->tileFile, 400, 0), s->header.bigTiles, 0 };
    if (t.px && t.which && t.palettes) t.all = t.big + s->header.smallTiles;
    return t;
}
/* The colour of a tile's pixel, or -1 where there is none. */
static inline int colour_of(const DiscTiles *t, int n, int x, int y) {
    unsigned at;
    unsigned short c;
    int i;
    if (n < 1 || n > t->all) return -1;
    if (n <= t->big) i = t->px[(n - 1) * 256 + y * 16 + x];
    else i = t->px[t->big * 256 + (n - 1 - t->big) * 128 + y * 8 + x / 2] >> (x & 1) * 4 & 15;
    memcpy(&at, t->palettes + 4 + t->which[n - 1] * 12 + 8, 4);
    memcpy(&c, t->palettes + at + i * 2, 2);
    return c ? c & 0x7FFF : -1;
}
/* The mean of what is there. */
static inline void add_colour(float *sum, int c) {
    if (c < 0) return;
    sum[0] += (c & 31) / 31.0f;
    sum[1] += (c >> 5 & 31) / 31.0f;
    sum[2] += (c >> 10 & 31) / 31.0f;
    sum[3] += 1;
}
/* To be closed with stage_close; 0 = it is not there. */
static inline Stage *tiles_of(const char *id, int part) {
    StageLevel levels[32];
    int i, n = stage_levels(levels, 32);
    for (i = 0; i < n; i++) if (!strcmp(levels[i].id, id)) return stage_open(i, part);
    return 0;
}
#endif
