/* ground.h -- where in the level there is no air. All in pixels of the level. */
#ifndef VAPOUR_GROUND_H
#define VAPOUR_GROUND_H

void ground_reset(void);
int ground_step(unsigned time);         /* 1 = it is not as it was; looks at the level now and then: the editor changes it */
int ground_blocked(int x, int y);

#endif
