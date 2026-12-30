/* modes_pc.c  --  the modes are made known to the editor, and what they need of evil-engine. */
#include <stdlib.h>
#include "evil.h"
#include "modes.h"
#include "port_runtime.h"
#include "view.h"

extern const PlayMode g_playShooter;
__attribute__((constructor)) static void known(void) { play_mode_add(&g_playShooter); }

static int more_memory(void) { return own_play()[0] ? EVIL_MORE_EFFECTS : 0; }
/* PORT_TRACE_SHOOTER=1: how it goes, once a second. */
static void frame(void) {
    static int seen;
    g_shooter.wider = g_viewMargin;
    g_shooter.higher = g_viewMarginY;
    if (!getenv("PORT_TRACE_SHOOTER") || !own_play()[0] || g_shooter.steps == seen) return;
    seen = g_shooter.steps;
    if (seen % 50 == 1) port_log("shooter: step %d at %d,%d picture %d shields %d foes %d bullets %d beaten %d shots %d boss %d", seen, g_shooter.x, g_shooter.y, g_shooter.scroll, g_shooter.shields, g_shooter.foes, g_shooter.bullets, g_shooter.beaten, g_shooter.shots, g_shooter.boss);
}
const EvilMod evil_modes = { .name = "modes", .more_memory = more_memory, .frame = frame };
