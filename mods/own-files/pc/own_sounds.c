/* =============================================================================
 * own_sounds.c  --  sounds from WAV files
 * =============================================================================
 * sounds/<number>[ any name].wav. A level and a stage each have a bank of sounds, which goes into the 512 KB of
 * the sound chip in one piece. A bank with a sound of the player's is put together again. How loud a
 * sound is and how fast it is played (11025 or 22050 a second) stay as on the disc.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "evil.h"
#include "formats.h"
#include "own_files.h"

enum {
    MOST_SOUNDS = 70,                       /* that the game keeps, sound.cc */
    /* So much longer may a bank become. The largest two on any disc have 349776 bytes together, and there
     * are 0x80000 - 0x1010, so it fits for both of any level. */
    MORE = 80 * 1024
};
static U32 get32(const U8 *p) { return p[0] | (U32)p[1] << 8 | (U32)p[2] << 16 | (U32)p[3] << 24; }
static void put32(U8 *p, U32 v) { p[0] = (U8)v; p[1] = (U8)(v >> 8); p[2] = (U8)(v >> 16); p[3] = (U8)(v >> 24); }

static const U8 *s_settings;                /* two numbers for each sound; or 0 */
static U8 *s_bank[2];                       /* of the level, of the stage */
static int s_stage;

void own_sounds_place(int stage) {
    s_settings = NULL;
    s_stage = stage;
}

/* As the disc would have it; 0 = not. */
static U8 *read_sound(const char *path, int rate, int loops, size_t *size) {
    char why[WHY];
    size_t n;
    int count, from, now;
    U8 *file = file_read(path, 32 << 20, &n), *packed = NULL;
    short *samples = file ? wav_read(file, n, &count, &from, why) : NULL, *fit = samples;
    if (!samples) own_say(path, file ? why : "cannot be read");
    else if (from != rate) {
        fit = wav_at_rate(samples, count, from, rate, &now);
        count = now;
    }
    if (fit) packed = adpcm_make(fit, count, loops, size);
    if (fit != samples) free(fit);
    free(samples);
    free(file);
    return packed;
}

static int bank(EvilAsset *a) {
    const U8 *old = a->data;
    int count = (int)get32(old), i, found = 0;
    U8 *own[MOST_SOUNDS] = { 0 }, *to;
    size_t size[MOST_SOUNDS], header, all, room;
    if (count < 1 || count > MOST_SOUNDS) return 0;
    header = 4 + (size_t)count * 12;
    room = MORE;
    for (i = 0; i < count; i++) {
        const U8 *e = old + 4 + i * 12, *data = old + get32(e + 8);
        const char *path = own_find("sounds", get32(e));
        U32 was = get32(e + 4);
        int rate = s_settings && s_settings[i * 4 + 2] & 1 ? 22050 : 11025;
        size[i] = was;
        if (!path || was < 16) continue;
        own[i] = read_sound(path, rate, (data[was - 15] & 3) == 3, &size[i]);
        if (own[i] && size[i] > was && size[i] - was > room) {
            char why[WHY];
            snprintf(why, sizeof(why), "is too long: there is room for %.1f seconds here", (double)(was + room) / 16 * 28 / rate);
            own_say(path, why);
            free(own[i]);
            own[i] = NULL;
        }
        if (!own[i]) { size[i] = was; continue; }
        if (size[i] > was) room -= size[i] - was;
        found = 1;
    }
    if (!found) return 0;
    for (i = 0, all = header; i < count; i++) all += (size[i] + 15) & ~(size_t)15;
    if (!(to = port_lend(all))) found = 0;
    else {
        size_t at = header;
        put32(to, (U32)count);
        for (i = 0; i < count; i++) {
            const U8 *e = old + 4 + i * 12;
            put32(to + 4 + i * 12, get32(e));
            put32(to + 8 + i * 12, (U32)size[i]);
            put32(to + 12 + i * 12, (U32)at);
            memcpy(to + at, own[i] ? own[i] : old + get32(e + 8), size[i]);
            at += (size[i] + 15) & ~(size_t)15;
        }
        port_lend_back(s_bank[s_stage != 0]);
        a->data = s_bank[s_stage != 0] = to;
        a->size = (unsigned)all;
    }
    for (i = 0; i < count; i++) free(own[i]);
    return found;
}

/* The settings are asked for first, see evil-engine/game/assets.cc. */
int own_sounds_asset(int number, EvilAsset *a) {
    if (number == EVIL_SOUND_SETTINGS) s_settings = a->data;
    if (number != EVIL_SOUNDS || !a->data) return 0;
    return bank(a);
}
