/* As pc/feel_pc.c with the settings that it starts with. */
#include "feel.h"
#include "events.h"

extern "C" {
int feel_wanted() { return 1; }
int feel_double_jump() { return 1; }
int feel_weight() { return 1; }
void *feel_dust() { return 0; }             /* it is in another level, and there is no memory to spare for it */
void evil_modern_feel_event(const EvilEvent *e) {
    if (e->what == EVIL_STAGE_START) feel_forget();
    if (e->what == EVIL_JUMP && e->kind != 2) feel_jumped(e->who);
}
}
