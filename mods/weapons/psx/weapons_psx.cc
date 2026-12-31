#include "events.h"
#include "weapons.h"

extern "C" int weapons_wanted() { return 1; }

extern "C" void evil_weapons_event(const EvilEvent *e) {
    if (e->what == EVIL_STAGE_START) weapons_forget();
    if (e->what == EVIL_HURT) weapons_hurt();
}
