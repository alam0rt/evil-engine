/* =============================================================================
 * formats.h  --  PNG, WAV and ZIP, and how the disc keeps pictures and sounds
 * =============================================================================
 * Knows neither the game nor the port, so tests/formats_test.c can try it alone. The files may
 * come from anyone: sizes are checked before anything is reserved, and whatever is wrong with one
 * gives 0 and a reason.
 * ========================================================================== */
#ifndef OWN_FORMATS_H
#define OWN_FORMATS_H
#include <stddef.h>

typedef unsigned char  U8;
typedef unsigned short U16;
typedef unsigned int   U32;

enum { WHY = 160 };                         /* room for a reason */

/* The whole file, with a zero after it; 0 if it is not there or larger than most. */
U8 *file_read(const char *path, size_t most, size_t *size);
int file_write(const char *path, const void *data, size_t size);

/* The number of bytes that came out, or -1: broken, or more than there is room for. */
long inflate_raw(const U8 *in, size_t size, U8 *out, size_t room);

/* RGBA. The size has to be w by h; if it is not, why says which it is and has to be. */
U8 *png_read(const U8 *file, size_t size, int w, int h, char *why);
/* The size alone; 0 = not a PNG. */
int png_size(const U8 *file, size_t size, int *w, int *h);
/* The file, to be freed. */
U8 *png_make(const U8 *rgba, int w, int h, size_t *size);

/* A colour of the console: 5 bits each of red, green and blue, and bit 15 for see-through. 0 is clear.
 * In a PNG see-through is about half opaque. */
U16  colour_from(const U8 *rgba);
void colour_to(U16 c, U8 *rgba);
/* Numbers for n pixels in a palette of `size`. was: their numbers before, or 0; a pixel that has not
 * changed keeps its own. fixed[i]: that place of the palette is not to be changed. New colours
 * take places that are not needed any more; if there are too few, similar ones become one.
 * Returns how many colours that are wanted are not there exactly. */
int  colours_fit(U16 *palette, int size, const U8 *fixed, const U16 *want, const U8 *was, U8 *numbers, size_t n);

/* One channel, 16 bits; the samples, to be freed. */
short *wav_read(const U8 *file, size_t size, int *count, int *rate, char *why);
U8    *wav_make(const short *samples, int count, int rate, size_t *size);
short *wav_at_rate(const short *samples, int count, int from, int to, int *now);
/* The console's: 16 bytes for 28 samples. loops: over and over from its start. */
U8    *adpcm_make(const short *samples, int count, int loops, size_t *size);
short *adpcm_read(const U8 *data, size_t size, int *count);

/* Calls got() for every file of a ZIP, with a name that has been found harmless: letters, digits, blanks
 * and _ - . in at most four parts, none of which begins with a point. Everything is
 * checked before the first call. Returns how many files there were, 0 with a reason. */
enum { ZIP_FILES = 20000, ZIP_BYTES = 256 << 20 };
int zip_each(const U8 *file, size_t size, int (*got)(void *with, const char *name, const U8 *data, size_t size), void *with, char *why);
int name_is_harmless(const char *name);

#endif
