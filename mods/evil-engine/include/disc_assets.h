/* =============================================================================
 * disc_assets.h  --  tiles and sprites by what they are, whichever disc they are from
 * =============================================================================
 * The releases have the same tiles in another order, and pack the same sprites differently. So a check
 * sum here is made of what is to be seen, not of the bytes on the disc.
 * ========================================================================== */
#ifndef EVIL_DISC_ASSETS_H
#define EVIL_DISC_ASSETS_H
#include <stddef.h>

typedef struct EvilPicture {
    int frames, flags;
    const unsigned char *table;             /* 36 bytes for each frame */
    const unsigned short *palette;          /* 256 colours */
    unsigned char *numbers;                 /* of the colours, frame after frame; to be freed */
    size_t total;
} EvilPicture;
/* file: a sprite as SpriteRef has it. 0 = it has none of that number, or not in a way that can be. */
int      evil_sprite_open(const unsigned char *file, unsigned id, EvilPicture *p);
void     evil_frame_size(const unsigned char *table, int frame, int *w, int *h);
unsigned evil_sprite_sum(const unsigned char *file, unsigned id);       /* 0 = none */

/* The tiles of a stage that do not move: pixels, colours and flags. header: its asset 100. Returns how many. */
int      evil_tile_sums(const unsigned char *tileFile, const unsigned char *header, unsigned *sums, int most);

/* Any level of any disc that is there: the one that is played, then the library's, also the Japanese one.
 * sum = 0: any look will do. It stays for ever. 0 = nobody has it. */
unsigned char *evil_find_sprite(unsigned id, unsigned sum);
/* The programs of the discs in the library that have it, "SLES-01090 SLPS-01501". */
void     evil_sprite_discs(unsigned id, unsigned sum, char *out, size_t size);

/* What the player should know, over the picture for a few seconds, and in the log. */
void     evil_tell(const char *format, ...);

/* A file of that name in the folders of a mod that has some (own-files), or 0: "stages", "SCIE-1.txt" */
extern const char *(*g_evilFindFile)(const char *kind, const char *name);

#endif
