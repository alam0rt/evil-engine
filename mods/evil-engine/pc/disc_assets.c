/* disc_assets.c  --  see include/disc_assets.h. */
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "assets.h"
#include "crc32.h"
#include "disc_assets.h"
#include "library.h"
#include "native_art.h"

const char *(*g_evilFindFile)(const char *kind, const char *name);

/* ---- sprites ------------------------------------------------------------------ */

enum { LIST = 12, FRAME = 36, MOST_FRAMES = 1000, MOST_PIXELS = 1 << 24 };

void evil_frame_size(const U8 *table, int frame, int *w, int *h) {
    *w = (short)get16(table + frame * FRAME + 10);
    *h = (short)get16(table + frame * FRAME + 12);
}
/* Runs of clear and of solid pixels; bit 15 begins a row. */
static void unpack(const U8 *packed, int w, int h, U8 *to) {
    U32 runs = get16(packed), i;
    const U8 *run = packed + 2, *solid = run + runs * 2;
    int x = 0, y = 0;
    for (i = 0; i < runs; i++) {
        U32 v = get16(run + i * 2);
        int n = (int)(v & 255);
        if (v & 0x8000) { x = 0; y++; }
        x += (int)(v >> 8 & 127);
        if (y < h && x < w) memcpy(to + y * w + x, solid, (size_t)(x + n > w ? w - x : n));
        solid += n;
        x += n;
    }
}

int evil_sprite_open(const U8 *file, unsigned id, EvilPicture *p) {
    U32 i, count = get16(file);
    const U8 *list = file + LIST;
    size_t total = 0;
    int k, w, h;
    for (i = 0; i < count && get32(list) != id; i++) list += 12;
    if (i == count || !get32(file + 8)) return 0;
    p->frames = get16(list + 4);
    p->flags = get16(list + 8);
    p->table = file + get16(file + 2) + get16(list + 6);
    p->palette = (const U16 *)(const void *)(file + get32(file + 8));
    if (p->frames < 1 || p->frames > MOST_FRAMES) return 0;
    for (k = 0; k < p->frames; k++) {
        evil_frame_size(p->table, k, &w, &h);
        if (w < 0 || h < 0 || w > 1024 || h > 1024) return 0;
        total += (size_t)(w * h);
    }
    if (total > MOST_PIXELS || !(p->numbers = calloc(total + 1, 1))) return 0;
    p->total = total;
    for (k = 0, total = 0; k < p->frames; k++) {
        evil_frame_size(p->table, k, &w, &h);
        unpack(file + get32(file + 4) + get32(p->table + k * FRAME + 32), w, h, p->numbers + total);
        total += (size_t)(w * h);
    }
    return 1;
}

unsigned evil_sprite_sum(const U8 *file, unsigned id) {
    EvilPicture p;
    U8 colour[2];
    unsigned sum = 0;
    size_t i;
    int k;
    if (!file || !evil_sprite_open(file, id, &p)) return 0;
    for (k = 0; k < p.frames; k++) sum = crc32_more(sum, p.table + k * FRAME, FRAME - 4);      /* all but where its pixels are */
    for (i = 0; i < p.total; i++) {
        U16 c = p.palette[p.numbers[i]];
        colour[0] = (U8)c;
        colour[1] = (U8)(c >> 8);
        sum = crc32_more(sum, colour, 2);
    }
    free(p.numbers);
    return sum ? sum : 1;
}

/* ---- tiles --------------------------------------------------------------------- */

int evil_tile_sums(const U8 *file, const U8 *header, unsigned *sums, int most) {
    U32 pixelsSize = 0, whichSize = 0;
    const U8 *pixels = art_item(file, EVIL_TILE_PIXELS, &pixelsSize, NULL), *which = art_item(file, EVIL_TILE_PALETTES, &whichSize, NULL);
    const U8 *flags = art_item(file, EVIL_TILE_FLAGS, NULL, NULL), *palettes = art_item(file, EVIL_PALETTES, NULL, NULL);
    int big = header ? get16(header + 16) : 0, count = header ? big + get16(header + 18) : 0, n;
    if (!pixels || !which || !palettes || count > most || (U32)(big * 256 + (count - big) * 128) > pixelsSize || (U32)count > whichSize) return 0;
    for (n = 0; n < count; n++) {
        const U8 *e = palettes + 4 + which[n] * 12;
        U8 more[2] = { flags ? flags[n] : 0, n < big };
        sums[n] = crc32_of(n < big ? pixels + n * 256 : pixels + big * 256 + (n - big) * 128, n < big ? 256 : 128);
        sums[n] = crc32_more(sums[n], palettes + get32(e + 8), get32(e + 4));
        sums[n] = crc32_more(sums[n], more, 2);
    }
    return count;
}

/* ---- any disc -------------------------------------------------------------------- */

/* Only the lists are read to find something. */
static U8 *part(int release, U32 sector, U32 from, U32 size) {
    U32 first = from / 2048, count = (from + size + 2047) / 2048 - first;
    U8 *all = size && size < 1u << 22 ? art_read_source(release, sector + first, count) : NULL, *to = all ? port_lend(size) : NULL;
    if (to) memcpy(to, all + from % 2048, size);
    free(all);
    return to;
}
static U8 *in_block(int release, U32 sector, U32 sectors, unsigned id, unsigned sum) {
    U8 *start, *list = NULL, *found = NULL;
    const U8 *e;
    U32 at = 0, size = 0, i, n, most = sectors * 2048;
    if (!sector || !sectors || !(start = art_read_source(release, sector, 1))) return NULL;
    n = get32(start);
    for (i = 0; i < n && i < 100; i++) {
        e = start + 4 + i * 12;
        if (get32(e) == ASSET_SPRITES) { size = get32(e + 4); at = get32(e + 8); }
    }
    free(start);
    if (size < 4 || at > most || size > most - at || !(start = part(release, sector, at, 4))) return NULL;
    n = get32(start);
    port_lend_back(start);
    if (n && n < 5000 && 4 + n * 12 <= size) list = part(release, sector, at, 4 + n * 12);
    for (i = 0; list && i < n; i++) {
        e = list + 4 + i * 12;
        if (get32(e) != id) continue;
        if (get32(e + 8) <= size && get32(e + 4) <= size - get32(e + 8)) found = part(release, sector, at + get32(e + 8), get32(e + 4));
        if (found && sum && evil_sprite_sum(found, id) != sum) { port_lend_back(found); found = NULL; }
        break;
    }
    port_lend_back(list);
    return found;
}
static U8 *in_release(int release, unsigned id, unsigned sum) {
    U8 *header = art_read_source(release, 0, 2), *found = NULL;
    int i, k;
    for (i = 0; header && i < LEVEL_COUNT && !found; i++) {
        const U8 *e = header + i * LEVEL_BYTES;
        found = in_block(release, get16(e), get16(e + 2), id, sum);
        for (k = 0; k < e[0x0E] && k < 7 && !found; k++) found = in_block(release, get16(e + LEVEL_MAP_SECTOR + k * 2), get16(e + LEVEL_MAP_SECTORS + k * 2), id, sum);
    }
    free(header);
    return found;
}

U8 *evil_find_sprite(unsigned id, unsigned sum) {
    static struct { unsigned id, sum; int releases; U8 *file; } known[256];
    static int count;
    int i, r;
    U8 *file = NULL;
    for (i = 0; i < count; i++) if (known[i].id == id && known[i].sum == sum && (known[i].file || known[i].releases == library_count())) return known[i].file;
    for (r = -1; r < library_count() && !file; r++) file = in_release(r, id, sum);
    for (i = 0; i < count && (known[i].id != id || known[i].sum != sum); i++) { }
    if (i == 256) return file;              /* stays all the same */
    if (i == count) count++;
    known[i].id = id;
    known[i].sum = sum;
    known[i].releases = library_count();
    return known[i].file = file;
}

void evil_sprite_discs(unsigned id, unsigned sum, char *out, size_t size) {
    int r;
    size_t n = 0;
    out[0] = 0;
    for (r = 0; r < library_count(); r++) {
        U8 *file = in_release(r, id, sum);
        const char *serial = library_get(r)->serial;
        if (file && n + 18 < size && strcmp(serial, "BLB")) {     /* BLB: a GAME.BLB without its disc */
            size_t k = strlen(serial);
            if (n) out[n++] = ' ';
            memcpy(out + n, serial, k + 1);
            n += k;
        }
        port_lend_back(file);
    }
}
