/* What a death does in evil mode. See include/evil_mode.h. */
#include "player.hh"
#include "events.h"
#include "evil_mode.h"
#include "play.h"
#include "port_saves.h"
#include "title.h"

extern "C" int evil_mode_death() {
    if (evil_watching()) return 1;          /* the replay ends here, and has said where to go */
    g_pPlayerState->LoseLife();             /* for those who count */
    evil_gave_up();
    port_saves_forget();                    /* no way back to a world that was reached before */
    port_title_from_start();
    evil_mode_say();
    return 1;
}
