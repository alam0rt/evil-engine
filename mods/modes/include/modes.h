/* =============================================================================
 * modes.h  --  what the modes of this mod are in the game
 * =============================================================================
 * Which one a map has is in its file: level-editor's play_mode.h. A mode makes its own player in the place of
 * Klaymen or Finn. It keeps the flags of its level: a map from above has LEVEL_GLIDE, and its player is a Glide,
 * so whatever looks at the flags and then at the player finds what it expects.
 * ========================================================================== */
#ifndef MODES_H
#define MODES_H
#include "play_mode.h"
#ifdef __cplusplus
extern "C" {
#endif

void *mode_player(void *gameState);                 /* the Entity, or 0 = the map has no mode of ours */
int  mode_thing(void *spawnDef);                    /* 1 = a thing of a mode: its player makes it, not the original's list */

/* ---- the shooter ---------------------------------------------------------- */
#define PLAY_SHOOTER "shooter"
enum { SHIP_AIMS = PLAY_THING + 1, SHIP_FAN, SHIP_RING, SHIP_DIVES, SHIP_SPIRAL, SHIP_BOMBER, SHIP_MINE, SHIP_BOSS, SHIP_LAST = SHIP_BOSS };
enum { GIFT_SHOTS = PLAY_TREAT + 1, GIFT_FAST, GIFT_BIRDS, GIFT_MEND, GIFT_BLAST, GIFT_LAST = GIFT_BLAST };
/* A thing of a mode, as the game has it: above all that the original can make. */
enum { MODE_THINGS = 200 };
void *shooter_model(unsigned sprite, int still);        /* an Entity to draw with, that does not show itself */
void shooter_sky_begin(void);
void shooter_sky_show(void);
/* PORT_SHOOTER_PILOT, for tests: which buttons to hold. held: those of the player. */
int  shooter_pilot(int held);
/* What the pilot sees: tiles beside the ship that are free, up to 8. wider, higher: what is seen
 * beyond the picture of 320 x 240 on each side, for the bar in its corner. giftX: 999 = there is none. boss: his hits left. */
typedef struct ShooterView { int steps, x, y, scroll, left, right, up, dx, dy, shields, bullets, foes, beaten, wider, higher, giftX, giftY, boss, bossX, shots, rising; } ShooterView;
extern ShooterView g_shooter;

#ifdef __cplusplus
}
#endif
#endif
