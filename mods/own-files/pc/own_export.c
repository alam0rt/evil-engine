/* own_export.c  --  writes the pictures and sounds of the player's own disc, to start from. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

#include "disc_assets.h"
#include "evil.h"
#include "formats.h"
#include "library.h"
#include "native_art.h"
#include "own_files.h"
#include "port_runtime.h"

U8 *own_tiles_sheet(const char *id, int stage, int *w, int *h, unsigned *mark);

static char s_to[1024];
static unsigned *s_done;                    /* numbers that have been written */
static int s_doneCount, s_failed;
enum { MOST = 8192 };

static int again(unsigned id) {
    int i;
    for (i = 0; i < s_doneCount; i++) if (s_done[i] == id) return 1;
    if (s_doneCount < MOST) s_done[s_doneCount++] = id;
    return 0;
}
static void write_png(const char *path, const U8 *image, int w, int h) {
    size_t size;
    U8 *file = png_make(image, w, h, &size);
    if (!file || !file_write(path, file, size)) s_failed = 1;
    free(file);
}
static void name_of(char *out, size_t size, const char *kind, unsigned id) {
    const char *name = own_asset_name(id);
    snprintf(out, size, "%s/%s/%08X%s%s", s_to, kind, id, name ? " " : "", name ? name : "");
}

static void sprites(const U8 *block) {
    const U8 *list = art_item(block, ASSET_SPRITES, NULL, NULL);
    U32 i, count = list ? get32(list) : 0;
    for (i = 0; i < count && i < 5000; i++) {
        U32 id = get32(list + 4 + i * 12);
        EvilPicture p;
        char folder[1200], path[1300];
        size_t at = 0, n;
        int k, w, h;
        if (again(id) || !evil_sprite_open(list + get32(list + 4 + i * 12 + 8), id, &p)) continue;
        name_of(folder, sizeof(folder), "sprites", id);
        mkdir(folder, 0755);
        for (k = 0; k < p.frames; k++) {
            U8 *image;
            evil_frame_size(p.table, k, &w, &h);
            if (!w || !h) continue;
            image = malloc((size_t)(w * h) * 4);
            for (n = 0; image && n < (size_t)(w * h); n++) colour_to(p.palette[p.numbers[at + n]], image + n * 4);
            snprintf(path, sizeof(path), "%s/%02d.png", folder, k);
            if (image) write_png(path, image, w, h);
            else s_failed = 1;
            free(image);
            at += (size_t)(w * h);
        }
        free(p.numbers);
    }
}
static void sounds(const U8 *block) {
    const U8 *list = art_item(block, ASSET_SAMPLES, NULL, NULL), *settings = art_item(block, ASSET_SAMPLE_SETTINGS, NULL, NULL);
    U32 i, count = list ? get32(list) : 0;
    for (i = 0; i < count && i < 500; i++) {
        const U8 *e = list + 4 + i * 12;
        char path[1200];
        int samples;
        short *data;
        size_t size;
        U8 *file;
        if (again(get32(e))) continue;
        data = adpcm_read(list + get32(e + 8), get32(e + 4), &samples);
        file = data ? wav_make(data, samples, settings && settings[i * 4 + 2] & 1 ? 22050 : 11025, &size) : NULL;
        name_of(path, sizeof(path) - 4, "sounds", get32(e));
        strcat(path, ".wav");
        if (!file || !file_write(path, file, size)) s_failed = 1;
        free(file);
        free(data);
    }
}

int own_export(const char *to, const char *from) {
    static const char *const k_kinds[] = { "sprites", "sounds", "tiles" };
    const U8 *header;
    char path[1200];
    int i, k, half;
    for (i = 0; from && i < library_count() && g_ownRelease < 0; i++) {
        const LibraryRelease *r = library_get(i);
        if (!strcasecmp(r->serial, from) || (strlen(from) >= 8 && !strncmp(r->sha256, from, strlen(from)))) g_ownRelease = i;
    }
    if (from && g_ownRelease < 0) {
        port_log("own files: %s is not in the library", from);
        return 0;
    }
    header = art_read_source(g_ownRelease, 0, 2);
    if (!header || !to || !*to) return 0;
    snprintf(s_to, sizeof(s_to), "%s", to);
    mkdir(s_to, 0755);
    for (i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s/%s", s_to, k_kinds[i]);
        mkdir(path, 0755);
    }
    s_done = malloc(MOST * sizeof(unsigned));
    if (!s_done) return 0;
    for (i = 0; i < LEVEL_COUNT && !s_failed; i++) {
        const U8 *e = header + i * LEVEL_BYTES;
        U8 *block = art_read_source(g_ownRelease, get16(e), get16(e + 2));
        sprites(block);
        sounds(block);
        free(block);
        for (k = 1; k <= e[0x0E] && !s_failed; k++) {
            int w, h;
            unsigned mark;
            U8 *sheet = own_tiles_sheet((const char *)e + 0x56, k, &w, &h, &mark);
            for (half = 0; half < 2; half++) {
                const U8 *at = e + (half ? LEVEL_MAP_SECTOR : LEVEL_TILE_SECTOR) + (k - 1) * 2, *n = e + (half ? LEVEL_MAP_SECTORS : LEVEL_TILE_SECTORS) + (k - 1) * 2;
                block = art_read_source(g_ownRelease, get16(at), get16(n));
                sprites(block);
                sounds(block);
                free(block);
            }
            if (sheet) {
                snprintf(path, sizeof(path), "%s/tiles/%.4s-%d %08X.png", s_to, (const char *)e + 0x56, k, mark);
                write_png(path, sheet, w, h);
            }
            free(sheet);
        }
        port_log("own files: wrote %.4s", (const char *)e + 0x56);
    }
    free(s_done);
    return !s_failed;
}
