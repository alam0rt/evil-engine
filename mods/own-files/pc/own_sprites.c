/* =============================================================================
 * own_sprites.c  --  sprites with pictures from a folder
 * =============================================================================
 * sprites/<number>[ any name]/<frame>.png. The new sprite is a copy of the one on the disc in which
 * only pixels and colours differ, so the game plays the same: it goes by the frames' times, boxes and
 * events. It is made once and stays. How a picture is packed there depends on its size alone (each row
 * whole, clear pixels too; the game clears the memory first). So when a file is saved
 * again, its pixels are simply written over: wherever the game is, also in the middle of unpacking,
 * what it reads fits.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "crc32.h"
#include "disc_assets.h"
#include "evil.h"
#include "formats.h"
#include "own_files.h"
#include "port_files.h"
#include "port_runtime.h"

enum { LIST = 12, FRAME = 36, PNG_BYTES = 16 << 20 };

typedef struct Own {
    struct Own *next;
    U32 id;
    int frames;
    char folder[1200];
    unsigned stamp;                         /* of its files, when they were last read */
    U8 *file;                               /* what the game gets */
    size_t size, pixelsAt, paletteAt, total;        /* total: pixels of all frames */
    U8 *was;                                /* the disc's: numbers of the colours */
    U16 colours[256];
    U8 *table;                              /* its frames as they are on the disc */
} Own;
static Own *s_own;
int g_ownSaved;
static const Own *s_saved[32];

static U32 get16(const U8 *p) { return p[0] | (U32)p[1] << 8; }
static U32 get32(const U8 *p) { return get16(p) | get16(p + 2) << 16; }
static void put16(U8 *p, U32 v) { p[0] = (U8)v; p[1] = (U8)(v >> 8); }
static void put32(U8 *p, U32 v) { put16(p, v); put16(p + 2, v >> 16); }
static int wide(const U8 *frame) { return (short)get16(frame + 10); }
static int high(const U8 *frame) { return (short)get16(frame + 12); }
static int runs_a_row(int w) { return (w + 254) / 255; }

/* The number of a frame from "07.png", or -1. */
static int frame_of(const char *name) {
    char *end;
    long n = strtol(name, &end, 10);
    return end != name && (!strcmp(end, ".png") || !strcmp(end, ".PNG")) && n >= 0 && n < 100000 ? (int)n : -1;
}

static unsigned stamp_of(const char *folder) {
    Folder *d = folder_open(folder);
    const char *name;
    unsigned sum = 1;
    char path[1500];
    if (!d) return 0;
    while ((name = folder_next(d))) {
        if (frame_of(name) < 0) continue;
        snprintf(path, sizeof(path), "%s/%s", folder, name);
        sum += own_stamp(path) * 31u + crc32_of((const U8 *)name, strlen(name));
    }
    folder_close(d);
    return sum;
}

/* Writes the pictures there are now into the sprite's memory. */
static void fill(Own *o) {
    U16 *want = malloc((o->total + 1) * sizeof(U16)), palette[256];
    U8 *numbers = malloc(o->total + 1), *own = calloc((size_t)o->frames, 1), fixed[256] = { 0 };
    size_t *start = malloc((size_t)(o->frames + 1) * sizeof(size_t));
    Folder *d = folder_open(o->folder);
    const char *name;
    char path[1500], why[WHY];
    size_t i, at;
    int k, lost;

    memcpy(palette, o->colours, sizeof(palette));
    if (!want || !numbers || !own || !start) goto out;
    for (k = 0, at = 0; k <= o->frames; k++) {
        start[k] = at;
        if (k < o->frames) at += (size_t)(wide(o->table + k * FRAME) * high(o->table + k * FRAME));
    }
    for (i = 0; i < o->total; i++) want[i] = palette[o->was[i]];
    while (d && (name = folder_next(d))) {
        size_t size;
        U8 *data, *image;
        int w, h;
        k = frame_of(name);
        if (k < 0) continue;
        snprintf(path, sizeof(path), "%s/%s", o->folder, name);
        if (k >= o->frames) {
            snprintf(why, sizeof(why), "there are only frames 0 to %d", o->frames - 1);
            own_say(path, why);
            continue;
        }
        evil_frame_size(o->table, k, &w, &h);
        data = file_read(path, PNG_BYTES, &size);
        image = data ? png_read(data, size, w, h, why) : NULL;
        if (image) {
            for (i = 0; i < (size_t)(w * h); i++) want[start[k] + i] = colour_from(image + i * 4);
            own[k] = 1;
        } else own_say(path, data ? why : "cannot be read");
        free(image);
        free(data);
    }
    /* The colours of the frames that stay are not touched. */
    for (k = 0; k < o->frames; k++) if (!own[k]) for (i = start[k]; i < start[k + 1]; i++) fixed[o->was[i]] = 1;
    lost = colours_fit(palette, 256, fixed, want, o->was, numbers, o->total);
    if (lost > 0) {
        snprintf(why, sizeof(why), "has too many colours, so %d are only nearly right (a sprite has 255, for all of its frames)", lost);
        own_say(o->folder, why);
    }
    for (k = 0; k < o->frames; k++) {
        U8 *to = o->file + o->pixelsAt + get32(o->file + 24 + k * FRAME + 32);
        to += 2 + get16(to) * 2;
        memcpy(to, numbers + start[k], start[k + 1] - start[k]);
    }
    memcpy(o->file + o->paletteAt, palette, sizeof(palette));
out:
    folder_close(d);
    free(want);
    free(numbers);
    free(own);
    free(start);
}

static Own *make(U32 id, const U8 *disc, const char *folder) {
    EvilPicture p;
    Own *o;
    size_t size, at;
    int k, x, y;
    if (!evil_sprite_open(disc, id, &p)) return NULL;
    size = 24 + (size_t)p.frames * FRAME;
    for (k = 0; k < p.frames; k++) {
        int w = wide(p.table + k * FRAME), h = high(p.table + k * FRAME);
        size += 4 + (size_t)(h * runs_a_row(w)) * 2 + (size_t)(w * h);
    }
    size = (size + 7) & ~(size_t)3;
    o = calloc(1, sizeof(*o));
    if (o) {
        o->file = port_lend(size + 512);
        o->table = malloc((size_t)p.frames * FRAME);
    }
    if (!o || !o->file || !o->table) {
        if (o) { port_lend_back(o->file); free(o->table); }
        free(o);
        free(p.numbers);
        return NULL;
    }
    o->id = id;
    o->frames = p.frames;
    o->was = p.numbers;
    o->total = p.total;
    o->size = size + 512;
    o->paletteAt = size;
    o->pixelsAt = 24 + (size_t)p.frames * FRAME;
    snprintf(o->folder, sizeof(o->folder), "%s", folder);
    memcpy(o->colours, p.palette, sizeof(o->colours));
    memcpy(o->table, p.table, (size_t)p.frames * FRAME);
    put16(o->file, 1);
    put16(o->file + 2, 24);
    put32(o->file + 4, (U32)o->pixelsAt);
    put32(o->file + 8, (U32)o->paletteAt);
    put32(o->file + 12, id);
    put16(o->file + 16, (U32)p.frames);
    put16(o->file + 20, (U32)p.flags);
    memcpy(o->file + 24, p.table, (size_t)p.frames * FRAME);
    for (k = 0, at = 0; k < p.frames; k++) {
        int w = wide(p.table + k * FRAME), h = high(p.table + k * FRAME), runs = runs_a_row(w) * h;
        U8 *to = o->file + o->pixelsAt + at;
        put32(o->file + 24 + k * FRAME + 32, (U32)at);
        put16(to, (U32)runs);
        to += 2;
        for (y = 0; y < h; y++) for (x = 0; x < w; x += 255, to += 2) put16(to, (U32)((w - x > 255 ? 255 : w - x) | (y && !x ? 0x8000 : 0)));
        at += (2 + (size_t)runs * 2 + (size_t)(w * h) + 1) & ~(size_t)1;
    }
    o->stamp = stamp_of(folder);
    fill(o);
    o->next = s_own;
    return s_own = o;
}

/* The frames without where their pixels are. */
static int same_frames(const Own *o, const U8 *disc) {
    const U8 *list = disc + LIST, *table;
    U32 i, count = get16(disc);
    int k;
    for (i = 0; i < count && get32(list) != o->id; i++) list += 12;
    if (i == count || (int)get16(list + 4) != o->frames) return 0;
    table = disc + get16(disc + 2) + get16(list + 6);
    for (k = 0; k < o->frames; k++) if (memcmp(table + k * FRAME, o->table + k * FRAME, FRAME - 4)) return 0;
    return 1;
}

void *own_sprite(unsigned id, void *below) {
    const char *folder;
    Own *o;
    if (!below || !own_on() || !(folder = own_find("sprites", id))) return 0;
    /* Some levels have another animation under the same number. */
    for (o = s_own; o; o = o->next) if (o->id == id && !strcmp(o->folder, folder) && same_frames(o, below)) return o->file;
    o = make(id, below, folder);
    return o ? o->file : 0;
}

int own_saved(const void *pixels) {
    int i;
    for (i = 0; i < g_ownSaved; i++) if (pixels == s_saved[i]->file + s_saved[i]->pixelsAt) return 1;
    return 0;
}
void own_sprites_look(void) {
    Own *o;
    for (o = s_own; o && g_ownSaved < 32; o = o->next) {
        unsigned now = stamp_of(o->folder);
        if (!now || now == o->stamp) continue;
        o->stamp = now;
        fill(o);
        s_saved[g_ownSaved++] = o;
        own_saved_shared(o->id);
        port_log("own files: %s was read again", o->folder);
    }
}
