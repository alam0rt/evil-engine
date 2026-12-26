/* panel.h -- to try what the air of a place could be like, in any level: PORT_VAPOUR_EVERYWHERE=1.
 * Without it none of this is there. */
#ifndef VAPOUR_PANEL_H
#define VAPOUR_PANEL_H
#include "vapour.h"

const VapourPlace *panel_place(int level, int stage);   /* 0 = it was not asked for */
int  panel_asked(void);
int  panel_key(int sym);
void panel_draw(void);
void panel_time(float air, float grains);               /* milliseconds, of one step */

#endif
