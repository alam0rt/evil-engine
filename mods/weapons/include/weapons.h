/* =============================================================================
 * weapons.h  --  one of the four special weapons is chosen, and one button uses it
 * =============================================================================
 * The original has a button for each: L1, L2, R1 and R2. Here L1 and R1 choose, and
 * the button of the four on the right that does nothing else (Triangle, unless the
 * player has another layout) uses the chosen one. Pressed in the air, it is used on
 * landing.
 *
 * Everything goes through the buttons of the pad, so replays need to know nothing of
 * it. What is chosen is in a byte of PlayerState that the original leaves empty.
 * ========================================================================== */
#ifndef WEAPONS_H
#define WEAPONS_H
#ifdef __cplusplus
extern "C" {
#endif

int  weapons_wanted(void);          /* the setting                                    */
int  weapons_on(void);              /* and not a recorded demo                        */
int  weapons_playing(void);         /* on, and Klaymen is on foot now                 */
void weapons_forget(void);          /* a stage begins                                 */
void weapons_hurt(void);            /* what was to be used on landing is not          */

/* ---- for patches.py. p is the Player, hud the Hud. ---- */
void weapons_tick(void *p);         /* once a step, before the input                  */
unsigned weapons_pressed(void *p, unsigned pressed);    /* the original's button for what is to be used now */
int  weapons_air(void *p);          /* he cannot now; 1 = no buzzer                   */
unsigned weapons_pad(unsigned pads);                    /* what the keys below add to the pad */
int  weapons_counter(void *hud, int counter);           /* 1 = shown here instead     */
void weapons_hud(void *hud);        /* once a step                                    */
void weapons_hud_home(void *hud);   /* the pause menu shows all where they belong     */
void weapons_fly(short *x, short *y, int toX, int toY); /* where a pickup flies to    */

/* ---- keys and the wheel, on their way into the pad ---- */
enum { WEAPONS_USE = 1, WEAPONS_BACK, WEAPONS_ON, WEAPONS_FIRST };  /* and three more: that weapon */
void weapons_key(int what);
/* Where the chosen one is while all four are shown, in the picture; 0 = they are not. */
int  weapons_shown(int *x, int *y);
unsigned weapons_use_button(void);

#ifdef __cplusplus
}
#endif
#endif
