/* better_sound.c  --  see ../include/better_sound.h */
#include <math.h>
#include <stdlib.h>

#include "better_sound.h"
#include "evil.h"
#include "port_hal.h"
#include "room.h"
#include "view.h"

enum { FADE = 160, NONE_TO_FULL = 100 };        /* so many pixels beyond the picture nothing is heard, as in the original */

static int s_clear = 1, s_place = 1, s_ears, s_rooms = 1;
static int s_height = SOUND_MIDDLE, s_dull, s_side;

/* PORT_SOUND: 0 to 15, 1 = clear, 2 = place, 4 = headphones, 8 = rooms, for tests; they are off there otherwise. */
static int wanted(int bit, int setting) {
    static int forced = -2;
    if (forced == -2) {
        const char *env = getenv("PORT_SOUND");
        forced = env ? atoi(env) : -1;
    }
    return !evil_classic() && (forced >= 0 ? (forced & bit) != 0 : !evil_test_plain() && setting);
}

void better_sound_height(int y) { s_height = y; }

int better_sound_place(short *left, short *right, int volume, int at, int stereo, int loudness) {
    float x = at < 0 ? -at : at > VIEW_W ? at - VIEW_W : 0;
    float y = s_height < -g_viewMarginY ? -g_viewMarginY - s_height : s_height > VIEW_H + g_viewMarginY ? s_height - VIEW_H - g_viewMarginY : 0;
    float far = sqrtf(x * x + y * y) / FADE, side = (at - VIEW_W / 2) / (VIEW_W / 2.0f), loud, less;
    s_dull = s_side = 0;
    if (!wanted(2, s_place)) return 0;
    if (far > 1) far = 1;
    if (side < -1) side = -1;
    if (side > 1) side = 1;
    s_dull = (int)(far * NONE_TO_FULL);
    if (stereo != 1 && wanted(4, s_ears)) s_side = (int)(side * 100);
    loud = volume * loudness / 4 * (1 - far);
    less = loud * (1 - (wanted(4, s_ears) ? 0.55f : 0.8f) * fabsf(side));    /* the other ear hears it too; with headphones it also hears it later */
    *left  = (short)(stereo != 1 && side > 0 ? less : loud);
    *right = (short)(stereo != 1 && side < 0 ? less : loud);
    return 1;
}
void better_sound_voice(int voice) {
    port_spu_voice_dull(voice, s_dull);
    port_spu_voice_side(voice, s_side);
}

/* In the menus and while the game is paused there is no room, only what still echoes. */
static int s_still = 99, s_inRoom;

static void frame(void) {
    g_spuClear = wanted(1, s_clear);
    g_spuOnce = wanted(2, s_place);
    s_inRoom = wanted(8, s_rooms) && ++s_still < 4;
}
static void event(const EvilEvent *e) {
    if (e->what == EVIL_STEP) s_still = 0;
    if (e->what == EVIL_STAGE_START) room_enter(e->kind, e->count);
    if (e->what == EVIL_STAGE_LEFT) room_enter(-1, 1);
}
static void sound(short *lr, int frames, int music) { if (!music) room_sound(lr, frames, s_inRoom); }

static const PortSetting k_settings[] = {
    { "clear_sound", &s_clear, 0, 1, "sound effects with more of their high tones than the console plays",
      SETTING_SOUND, "CLEAR SOUNDS", "MORE HIGH TONES THAN THE PLAYSTATION PLAYS", .looks = 1, .locked = evil_locked, .play = EVIL_PART },
    { "sound_place", &s_place, 0, 1, "sounds from above, below and beyond the picture are quieter and duller; none is in one ear only",
      SETTING_SOUND, "SOUNDS BY PLACE", "QUIETER AND DULLER FROM OUTSIDE THE PICTURE", .looks = 1, .locked = evil_locked, .play = EVIL_PART },
    { "headphones", &s_ears, 0, 1, "with sound_place: a sound from one side reaches the other ear a little later, as round a head",
      SETTING_SOUND, "HEADPHONES", "WITH SOUNDS BY PLACE: YOU HEAR WHERE THEY COME FROM", .looks = 1 },
    { "rooms", &s_rooms, 0, 1, "sounds echo in the levels that are indoors, each in its own way; the music does not",
      SETTING_SOUND, "ROOMS", "SOUNDS ECHO IN CAVES, HALLS AND CANALS", .looks = 1, .locked = evil_locked, .play = EVIL_PART },
};
const EvilMod evil_better_sound = { .name = "better-sound", .settings = k_settings, .settingCount = 4, .frame = frame, .event = event, .sound = sound };
