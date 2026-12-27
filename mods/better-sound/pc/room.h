/* room.h  --  the echo of the place where Klaymen is */
#ifndef ROOM_H
#define ROOM_H
void room_enter(int level, int part);               /* as in EVIL_STAGE_START; -1, 1 = nowhere */
void room_sound(short *lr, int frames, int wanted); /* on the sound thread */
#endif
