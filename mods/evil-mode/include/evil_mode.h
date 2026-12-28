/* evil_mode.h  --  no checkpoints, and a death takes him to the first level. */
#ifndef MOD_EVIL_MODE_H
#define MOD_EVIL_MODE_H
#ifdef __cplusplus
extern "C" {
#endif

int evil_mode_on(void);                 /* the setting */
/* The level is over because he has died. 1 = it was dealt with. */
int evil_mode_death(void);
void evil_mode_say(void);               /* that it has happened */

#ifdef __cplusplus
}
#endif
#endif
