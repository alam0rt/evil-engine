/* Evil mode: the setting. */
#include <stdlib.h>

#include "disc_assets.h"
#include "evil.h"
#include "evil_mode.h"

static int s_on;

int evil_mode_on(void) {
    static int forced = -1;
    if (forced < 0) forced = getenv("PORT_EVIL") && atoi(getenv("PORT_EVIL"));
    return (forced || s_on) && !evil_classic();
}
void evil_mode_say(void) { evil_tell("EVIL MODE: BACK TO THE START"); }
static const PortSetting k_settings[] = {
    { "evil_mode", &s_on, 0, 1, "no Ma Bird, so no checkpoints, and a death takes Klaymen to the first level",
      SETTING_GAME, "EVIL MODE", "NO MA BIRD. A DEATH TAKES YOU TO THE FIRST LEVEL", .locked = evil_locked, .play = EVIL_BOX + 4 },
};
static const char *rule(void) { return evil_mode_on() ? "evil" : 0; }
const EvilMod evil_evil_mode = { .name = "evil-mode", .settings = k_settings, .settingCount = 1, .rule = rule };
