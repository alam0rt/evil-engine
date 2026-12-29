/* =============================================================================
 * atmosphere.h  --  FREE FALL: from space down to Skullmonkey Gate
 * =============================================================================
 * It is level 30, see own_stage.h. What there is at which height, in pixels from the top;
 * the map and what happens on the way both go by this. The way down has five parts:
 *
 *   the moons   he weighs little, drifts, and lands on small moons
 *   the fire    the shaft: fast, with rows of mines that have one gap each
 *   the clouds  the air is thick: slower, he steers well, lightning looks for him, wind
 *   the towers  those of the Elevated Structure of Terror, down to where the Gate begins
 *   the Gate    a level like any other
 * ========================================================================== */
#ifndef ATMOSPHERE_H
#define ATMOSPHERE_H
#ifndef EVIL_PSX
#include "own_stage.h"
#endif
#ifdef __cplusplus
extern "C" {
#endif

/* 40 wide: two pictures of the console, and on one it is 64 KB for a layer of the whole height. */
enum { FALL_LEVEL = 30, FALL_WIDTH = 40, FALL_HEIGHT = 800 };
enum {
    AIR_BEGINS = 4200,                      /* above it he weighs little, and one hears little      */
    AIR_BURNS  = 5400,                      /* he glows most, and is as fast as he gets             */
    AIR_THICK  = 7400,                      /* no more glow, and all sounds                         */
    CLOUDS     = 8700,                      /* the middle of them                                   */
    STRUCTURE  = 9200, STRUCTURE_ENDS = 12000,      /* between its towers                           */
    AIR_CALM   = 11400                      /* from here on it is a level like any other            */
};

/* What the map has as things of layer 1 and this type: `group` says which. They come by where he
 * is and how fast, and not by what is in the picture, so a run is the same in every window. */
enum { FALL_THING = 240, FALL_COMET_RIGHT = 9001, FALL_COMET_LEFT, FALL_BOMBER_RIGHT, FALL_BOMBER_LEFT,
       FALL_LIGHTNING, FALL_WIND_RIGHT, FALL_WIND_LEFT, FALL_LAST };
enum { FALL_GUST = 640, FALL_CUES = 64 };

/* How it is just now, for the sound: each 0 to 256. */
typedef struct Fall { int steps, space, wind, heat; } Fall;
/* This port calls SQ_SHUTTLE_ELECTRO_LARGE SPR_SWITCH_CLAYBALL_A. */
#define FALL_SHUTTLE SPR_SWITCH_CLAYBALL_A
/* Names of the disc's sounds that the original's code does not have. */
#ifndef FX_AMBIENT_TORCH
#define FX_AMBIENT_TORCH 0xd0cc5442u
#endif
#ifndef FX_AMBIENT_WIND
#define FX_AMBIENT_WIND 0xd0a14440u
#endif
#ifndef FX_AMBIENT_LIGHTNING
#define FX_AMBIENT_LIGHTNING 0x9cc87050u
#endif
#ifndef FX_SKULL_BOMBER_FLY
#define FX_SKULL_BOMBER_FLY 0x74044081u
#endif
#ifndef FX_SKULL_SCREAM_01
#define FX_SKULL_SCREAM_01 0xe0c00650u
#endif
#ifndef FX_EXPLODE_NORMAL
#define FX_EXPLODE_NORMAL 0x29808408u
#endif
#ifndef FX_SHUTTLE_HOLOGRAM_ON
#define FX_SHUTTLE_HOLOGRAM_ON 0x204e44c0u
#endif
#ifndef FX_SHUTTLE_HOLOGRAM_OFF
#define FX_SHUTTLE_HOLOGRAM_OFF 0x086e44c0u
#endif
#ifndef FX_KLAY_GLIDEY_CHUTE_TURN
#define FX_KLAY_GLIDEY_CHUTE_TURN 0x45310a04u
#endif
#ifndef FX_KLAY_FOOTSTEP_LEFT_ECHO
#define FX_KLAY_FOOTSTEP_LEFT_ECHO 0x001822d8u
#endif
#ifndef FX_KLAY_FOOTSTEP_RIGHT_ECHO
#define FX_KLAY_FOOTSTEP_RIGHT_ECHO 0x0462e0bbu
#endif
#ifndef FX_KLAY_FOOTSTEP_QUIET_ECHO
#define FX_KLAY_FOOTSTEP_QUIET_ECHO 0x4cddccd8u
#endif
#ifndef FX_KLAY_RUN_FAST_ECHO
#define FX_KLAY_RUN_FAST_ECHO 0x04a68e56u
#endif
#ifndef FX_KLAY_LAND_ECHO
#define FX_KLAY_LAND_ECHO 0x1828e640u
#endif
#ifndef FX_KLAY_DRIVEY_STOP
#define FX_KLAY_DRIVEY_STOP 0x4148c374u
#endif
extern int fall_has_fire, fall_has_birds, fall_has_projector, fall_has_skulls, fall_has_bombers, fall_has_mines, fall_has_bolt;
extern volatile Fall g_fall;

#ifdef EVIL_PSX
int  own_stage_here(void);                  /* psx/atmosphere_psx.cc */
#endif
/* ---- game/atmosphere.cc ---- */
void fall_begun(void);
/* ---- game/fall_air.cc ---- */
void fall_air(void);                                /* its sounds, and the light in it */
void fall_loud(int voice, int loud, int pan);       /* 256 = as loud as it is */
int  fall_plays(int voice, unsigned id);
/* ---- game/fall_things.cc ---- */
int  fall_speed(int speed, int y, int held);        /* how fast he falls, once gravity had its say */
int  fall_steer(int speed, int y, int held);        /* and to the side */
void fall_cues(void);                               /* which things of the map are ours */
void fall_step(int y);                              /* lets those come that he is near */
/* ---- pc/atmosphere_pc.c: PORT_FALL_PILOT, for tools/check_fall.py; the buttons to hold, or -1 ---- */
int  fall_pilot(int x, int y, int ground);

#ifdef __cplusplus
}
#endif
#endif
