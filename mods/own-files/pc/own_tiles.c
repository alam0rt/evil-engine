/* =============================================================================
 * own_tiles.c  --  the tiles of a stage from a picture
 * =============================================================================
 * tiles/SCIE-1 8c02ab71.png has all tiles of the stage that do not move, 16 beside each other, 16 by 16
 * pixels each. Every release has them in another order; here they are in the order in which the map
 * uses them. The number is made of all of them, so a sheet for other tiles is not taken. How many there are, how many colours each has (256 or 16) and which palette it uses
 * stay as on the disc: other numbers would need other room in video memory, and what fits there
 * decides what the game shows.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "crc32.h"
#include "disc_assets.h"
#include "evil.h"
#include "formats.h"
#include "native_art.h"
#include "own_files.h"

int g_ownRelease = -1;
enum { ACROSS = 16, SIDE = 16, TILE = SIDE * SIDE, TILES = 4096 };

typedef struct Tiles {
    U8 *file, *map;                         /* as on the disc */
    const U8 *pixels, *which, *palettes, *motion;
    U32 pixelsSize, palettesSize;
    int big, count;                         /* of 256 colours; all */
    U16 order[TILES];                       /* which tile is at each place of the sheet */
    unsigned mark;                          /* the number in its name */
} Tiles;

static unsigned s_sums[TILES];
static int by_sum(const void *a, const void *b) {
    unsigned p = s_sums[*(const U16 *)a], q = s_sums[*(const U16 *)b];
    return p < q ? -1 : p > q;
}
static int sort(Tiles *t) {
    static U8 seen[TILES];
    U32 gridsSize = 0, layersSize = 0, i, k;
    const U8 *grids = art_item(t->map, ASSET_MAPS, &gridsSize, NULL), *layers = art_item(t->map, ASSET_LAYERS, &layersSize, NULL);
    int n = 0, used, c;
    if (evil_tile_sums(t->file, art_item(t->map, ASSET_HEADER, NULL, NULL), s_sums, TILES) != t->count || !grids || !layers) return 0;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < get32(grids) && (i + 1) * 92 <= layersSize; i++) {
        const U8 *l = layers + i * 92, *cells = grids + get32(grids + 4 + i * 12 + 8);
        for (k = 0; k < (U32)(get16(l + 4) * get16(l + 6)) && k * 2 < get32(grids + 4 + i * 12 + 4); k++) {
            c = (get16(cells + k * 2) & 0xFFF) - 1;
            if (c < 0 || c >= t->count || seen[c]) continue;
            seen[c] = 1;
            t->order[n++] = (U16)c;
        }
    }
    used = n;
    for (c = 0; c < t->count; c++) if (!seen[c]) t->order[n++] = (U16)c;
    qsort(t->order + used, (size_t)(n - used), sizeof(U16), by_sum);
    t->mark = 0;
    for (c = 0; c < n; c++) {
        unsigned v = s_sums[t->order[c]];
        U8 b[4] = { (U8)v, (U8)(v >> 8), (U8)(v >> 16), (U8)(v >> 24) };
        t->mark = crc32_more(t->mark, b, 4);
    }
    return 1;
}

static void drop(Tiles *t) { free(t->file); free(t->map); memset(t, 0, sizeof(*t)); }
static int read_tiles(Tiles *t, const char *id, int stage) {
    static U8 *other;
    const U8 *header = art_disc_header(), *e = NULL, *h;
    int i, at = (stage - 1) * 2;
    memset(t, 0, sizeof(*t));
    if (g_ownRelease >= 0) header = other ? other : (other = art_read_source(g_ownRelease, 0, 2));
    for (i = 0; header && i < LEVEL_COUNT && !e; i++) if (!memcmp(header + i * LEVEL_BYTES + 0x56, id, 4)) e = header + i * LEVEL_BYTES;
    if (!e || stage < 1 || stage > e[0x0E]) return 0;
    t->file = art_read_source(g_ownRelease, get16(e + LEVEL_TILE_SECTOR + at), get16(e + LEVEL_TILE_SECTORS + at));
    t->map = art_read_source(g_ownRelease, get16(e + LEVEL_MAP_SECTOR + at), get16(e + LEVEL_MAP_SECTORS + at));
    h = art_item(t->map, ASSET_HEADER, NULL, NULL);
    t->pixels = art_item(t->file, ASSET_PIXELS, &t->pixelsSize, NULL);
    t->which = art_item(t->file, ASSET_TILE_PALETTES, NULL, NULL);
    t->palettes = art_item(t->file, ASSET_PALETTES, &t->palettesSize, NULL);
    t->motion = art_item(t->file, EVIL_PALETTE_MOTION, NULL, NULL);
    if (!t->motion) t->motion = art_item(t->map, EVIL_PALETTE_MOTION, NULL, NULL);
    if (h && t->pixels && t->which && t->palettes) {
        t->big = get16(h + 16);
        t->count = t->big + get16(h + 18);
        if (t->count > 0 && t->count < TILES && (U32)(t->big * TILE + (t->count - t->big) * TILE / 2) <= t->pixelsSize && sort(t)) return 1;
    }
    drop(t);
    return 0;
}
static int number_at(const Tiles *t, const U8 *pixels, int tile, int i) {
    if (tile < t->big) return pixels[tile * TILE + i];
    return pixels[t->big * TILE + (tile - t->big) * TILE / 2 + i / 2] >> (i & 1) * 4 & 15;
}
static const U8 *palette_of(const U8 *list, int n, int *size) {
    if (size) *size = (int)get32(list + 4 + n * 12 + 4) / 2;
    return list + get32(list + 4 + n * 12 + 8);
}

/* The sheet of the disc, for the export. */
U8 *own_tiles_sheet(const char *id, int stage, int *w, int *h, unsigned *mark) {
    Tiles t;
    U8 *image = NULL;
    int n, i, at;
    if (!read_tiles(&t, id, stage)) return NULL;
    *w = ACROSS * SIDE;
    *h = (t.count + ACROSS - 1) / ACROSS * SIDE;
    image = calloc((size_t)*w * (size_t)*h, 4);
    *mark = t.mark;
    for (at = 0; image && at < t.count; at++) {
        const U8 *p = palette_of(t.palettes, t.which[n = t.order[at]], NULL);
        for (i = 0; i < TILE; i++) {
            int x = at % ACROSS * SIDE + i % SIDE, y = at / ACROSS * SIDE + i / SIDE;
            colour_to(get16(p + number_at(&t, t.pixels, n, i) * 2), image + (y * *w + x) * 4);
        }
    }
    drop(&t);
    return image;
}

/* ---- for the game ---------------------------------------------------------------- */

static U8 *s_pixels, *s_palettes;           /* stay until another stage has some */
static char s_path[1200];
static unsigned s_stamp;

static int make(const Tiles *t, const U8 *image) {
    int palettes = (int)get32(t->palettes), p, n, at, i, changed = 0, lost = 0, wide = ACROSS * SIDE;
    U16 *want = malloc((size_t)t->count * TILE * sizeof(U16));
    U8 *was = malloc((size_t)t->count * TILE), *numbers = malloc((size_t)t->count * TILE), *own = calloc((size_t)t->count, 1);
    port_lend_back(s_pixels);
    port_lend_back(s_palettes);
    s_pixels = port_lend(t->pixelsSize);
    s_palettes = port_lend(t->palettesSize);
    if (!want || !was || !numbers || !own || !s_pixels || !s_palettes) {
        port_lend_back(s_pixels);
        port_lend_back(s_palettes);
        s_pixels = s_palettes = NULL;
        goto out;
    }
    memcpy(s_pixels, t->pixels, t->pixelsSize);
    memcpy(s_palettes, t->palettes, t->palettesSize);
    for (at = 0; at < t->count; at++) {
        const U8 *colours = palette_of(t->palettes, t->which[n = t->order[at]], NULL);
        for (i = 0; i < TILE; i++) {
            U16 before, *now = &want[n * TILE + i];
            was[n * TILE + i] = (U8)number_at(t, t->pixels, n, i);
            before = get16(colours + was[n * TILE + i] * 2);
            *now = colour_from(image + ((at / ACROSS * SIDE + i / SIDE) * wide + at % ACROSS * SIDE + i % SIDE) * 4);
            own[n] |= *now != before;
        }
        changed |= own[n];
    }
    /* Each palette by itself; those of 16 colours first, which can use only the first 16 of it. */
    for (p = 0; changed && p < palettes; p++) {
        U8 fixed[256] = { 0 };
        int size, group;
        U16 *colours = (U16 *)(void *)palette_of(s_palettes, p, &size);
        if (size > 256) size = 256;
        if (t->motion && t->motion[p * 4] & 1) for (i = t->motion[p * 4 + 1]; i <= t->motion[p * 4 + 2]; i++) fixed[i] = 1;     /* they move */
        for (n = 0; n < t->count; n++) if (t->which[n] == p && !own[n]) for (i = 0; i < TILE; i++) fixed[was[n * TILE + i]] = 1;
        for (group = 0; group < 2; group++) {
            U16 *w = malloc((size_t)t->count * TILE * sizeof(U16));
            U8 *b = malloc((size_t)t->count * TILE), *to = malloc((size_t)t->count * TILE);
            size_t many = 0;
            for (n = 0; w && b && to && n < t->count; n++) if (own[n] && t->which[n] == p && (n < t->big) == group) {
                memcpy(w + many, want + n * TILE, TILE * sizeof(U16));
                memcpy(b + many, was + n * TILE, TILE);
                many += TILE;
            }
            if (many) {
                int l = colours_fit(colours, group ? size : size < 16 ? size : 16, fixed, w, b, to, many);
                if (l > 0) lost += l;
                for (n = 0, many = 0; n < t->count; n++) if (own[n] && t->which[n] == p && (n < t->big) == group) {
                    memcpy(numbers + n * TILE, to + many, TILE);
                    for (i = 0; i < TILE; i++) fixed[to[many + (size_t)i]] = 1;
                    many += TILE;
                }
            }
            free(w);
            free(b);
            free(to);
        }
    }
    for (n = 0; n < t->count; n++) if (own[n]) for (i = 0; i < TILE; i++) {
        U8 *to;
        if (n < t->big) { s_pixels[n * TILE + i] = numbers[n * TILE + i]; continue; }
        to = &s_pixels[t->big * TILE + (n - t->big) * TILE / 2 + i / 2];
        *to = (U8)((*to & (i & 1 ? 0x0F : 0xF0)) | (numbers[n * TILE + i] & 15) << (i & 1) * 4);
    }
    if (lost) {
        char why[WHY];
        snprintf(why, sizeof(why), "has too many colours for the palettes of this stage: %d are only nearly right", lost);
        own_say(s_path, why);
    }
out:
    free(want);
    free(was);
    free(numbers);
    free(own);
    return s_pixels && changed;
}

static int s_good;
int own_tiles_place(const EvilPlace *at) {
    char name[16], why[WHY];
    const char *path;
    unsigned stamp;
    static Tiles t;
    U8 *data, *image = NULL;
    size_t size;
    if (!at->stage || !own_on()) return 0;
    snprintf(name, sizeof(name), "%.4s-%d", at->id, at->stage);
    if (!own_find_sheet(name, 0)) return 0;
    if (!read_tiles(&t, at->id, at->stage)) return 0;
    path = own_find_sheet(name, t.mark);
    if (!path) {
        snprintf(why, sizeof(why), "is for another disc: here the tiles are %08X", t.mark);
        own_say(own_find_sheet(name, 0), why);
        drop(&t);
        return 0;
    }
    stamp = own_stamp(path);
    if (stamp == s_stamp && !strcmp(path, s_path)) {        /* the second half of the same stage */
        drop(&t);
        return s_good;
    }
    snprintf(s_path, sizeof(s_path), "%s", path);
    path = s_path;
    s_stamp = stamp;
    s_good = 0;
    data = file_read(path, 64 << 20, &size);
    if (data) image = png_read(data, size, ACROSS * SIDE, (t.count + ACROSS - 1) / ACROSS * SIDE, why);
    if (image) s_good = make(&t, image);
    else own_say(path, data ? why : "cannot be read");
    free(image);
    free(data);
    drop(&t);
    return s_good;
}
int own_tiles_asset(int number, EvilAsset *a) {
    if (!a->data) return 0;
    if (number == EVIL_TILE_PIXELS) a->data = s_pixels;
    else if (number == EVIL_PALETTES) a->data = s_palettes;
    else return 0;
    return 1;
}
