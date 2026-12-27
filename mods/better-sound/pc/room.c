/* room.c  --  see room.h
 *
 * Eight delays that feed each other, each a little duller every time round (a feedback
 * delay network). Two short all-pass delays before them blur the first echoes. */
#include <math.h>
#include <string.h>

#include "room.h"

enum { LINES = 8, LONGEST = 4096, RATE = 44100 };

/* level: as in EVIL_STAGE_START. parts: 1 = the first, 2 = the second, 4 = the third ...; the others are outdoors.
 * seconds: until an echo is 60 dB down. size: of the delays. bright: how much of the high tones a wall gives back. */
typedef struct Room { int level, parts; float seconds, size, bright, loud; } Room;
enum { ALL = 63 };
static const Room k_rooms[] = {
    { 3,  1 | 2 | 8, 1.5f, 1.0f, 0.55f, 0.20f },    /* Monkey Shrines: stone    */
    { 4,  ALL,       1.5f, 1.0f, 0.55f, 0.22f },    /* Shriney Guard            */
    { 5,  ALL,       1.9f, 1.1f, 0.60f, 0.26f },    /* the canals: tiles, water */
    { 6,  ALL,       1.0f, 0.7f, 0.75f, 0.20f },    /* Hard Boiler: iron        */
    { 8,  ALL,       0.7f, 0.6f, 0.65f, 0.16f },    /* the hot dog factory      */
    { 12, ALL,       2.0f, 1.2f, 0.45f, 0.26f },    /* Ynt Mines                */
    { 14, 4,         1.7f, 1.1f, 0.50f, 0.24f },    /* Ynt Eggs: only the cave  */
    { 19, ALL,       2.1f, 1.1f, 0.80f, 0.24f },    /* Shards: crystal          */
    { 20, ALL,       0.6f, 1.2f, 0.45f, 0.10f },    /* the castle: open sky, stone walls */
    { 21, ALL,       1.7f, 1.2f, 0.50f, 0.20f },    /* Monkey Mage              */
    { 24, ALL,       1.4f, 1.0f, 0.60f, 0.20f },    /* Klogg                    */
    { 25, ALL,       1.4f, 1.0f, 0.65f, 0.20f },    /* Evil Engine #9           */
};
static const int k_length[LINES] = { 1109, 1307, 1523, 1741, 1973, 2239, 2521, 2819 };   /* primes, so that echoes do not meet */
static const int k_blur[2] = { 223, 557 };

static const Room *volatile s_next;
static const Room *s_room;
static float s_line[LINES][LONGEST], s_dull[LINES], s_smear[2][1024], s_give[LINES];
static int   s_length[LINES], s_at;
static float s_in;                          /* 0 to 1: opens and closes slowly */

void room_enter(int level, int part) {
    const Room *found = 0;
    unsigned i;
    for (i = 0; i < sizeof(k_rooms) / sizeof(k_rooms[0]); i++) {
        if (k_rooms[i].level == level && k_rooms[i].parts >> (part - 1) & 1) found = &k_rooms[i];
    }
    s_next = found;
}

static void build(const Room *r) {
    int i;
    s_room = r;
    s_in = 0;
    memset(s_line, 0, sizeof(s_line));
    memset(s_dull, 0, sizeof(s_dull));
    memset(s_smear, 0, sizeof(s_smear));
    for (i = 0; r && i < LINES; i++) {
        s_length[i] = (int)(k_length[i] * r->size);
        s_give[i] = powf(10.0f, -3.0f * s_length[i] / (r->seconds * RATE));
    }
}

void room_sound(short *lr, int frames, int wanted) {
    const Room *next = s_next;
    int f, i;
    if (next != s_room && s_in < 0.001f) build(next);
    if (!s_room || (!wanted && s_in < 0.001f)) return;
    for (f = 0; f < frames; f++, lr += 2) {
        float x = (lr[0] + lr[1]) * 0.5f, out[LINES], sum = 0, l = 0, r = 0;
        s_in += ((wanted && next == s_room) - s_in) * 0.0004f;
        for (i = 0; i < 2; i++) {
            float *was = &s_smear[i][(s_at - k_blur[i]) & 1023], old = *was, in = x - 0.6f * old;
            s_smear[i][s_at & 1023] = in;
            x = old + 0.6f * in;
        }
        for (i = 0; i < LINES; i++) {
            float v = s_line[i][(s_at - s_length[i]) & (LONGEST - 1)];
            s_dull[i] += (v - s_dull[i]) * s_room->bright;
            sum += out[i] = s_dull[i] * s_give[i];
            if (i & 1) r += i & 2 ? -v : v;
            else       l += i & 2 ? -v : v;
        }
        /* 1e-9: numbers that fade to almost nothing are slow to reckon with */
        for (i = 0; i < LINES; i++) s_line[i][s_at & (LONGEST - 1)] = x * 0.5f + out[i] - sum * (2.0f / LINES) + 1e-9f;
        s_at++;
        l = lr[0] + l * s_room->loud * s_in;
        r = lr[1] + r * s_room->loud * s_in;
        lr[0] = (short)(l < -32768 ? -32768 : l > 32767 ? 32767 : l);
        lr[1] = (short)(r < -32768 ? -32768 : r > 32767 ? 32767 : r);
    }
}
