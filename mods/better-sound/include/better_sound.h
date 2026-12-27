/* better_sound.h  --  effects that are heard from where they are. What the game does is not changed: a sound begins
 * and ends as before, only how loud each side is, and how dull, comes from here. See ../patches.py. */
#ifndef BETTER_SOUND_H
#define BETTER_SOUND_H
#ifdef __cplusplus
extern "C" {
#endif

enum { SOUND_MIDDLE = 120 };            /* for what has no place of its own: the menus, the pause */

/* How far down on the screen the next sound is, until the next call. */
void better_sound_height(int y);
/* 1 = it has set both sides. at: 0 to 320 is the picture from left to right; loudness: 0 to 4. */
int  better_sound_place(short *left, short *right, int volume, int at, int stereo, int loudness);
/* This voice has just got its volume. */
void better_sound_voice(int voice);

#ifdef __cplusplus
}
#endif
#endif
