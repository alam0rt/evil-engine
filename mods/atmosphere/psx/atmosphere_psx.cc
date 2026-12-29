/* FREE FALL on a PlayStation. The map is on the disc there (tools/psx_disc.py), as a part of some level, and is known
 * by its size: no other has it. Its sprites are in its own file, so all of them are there. */
#include "game.hh"
#include "atmosphere.h"
#include "events.h"

extern "C" {
int fall_has_fire = 1, fall_has_birds = 1, fall_has_projector = 1, fall_has_skulls = 1, fall_has_bombers = 1, fall_has_mines = 1, fall_has_bolt = 1;

int own_stage_here() {
    GameState *g = g_pGameState;
    if (!g || !g->level.tileHeader) return 0;
    Point size = g->level.MapSize();
    return size.x == FALL_WIDTH && size.y == FALL_HEIGHT ? FALL_LEVEL : 0;
}
void evil_atmosphere_event(const EvilEvent *e) { if (e->what == EVIL_STAGE_START && own_stage_here()) fall_begun(); }
int fall_pilot(int, int, int) { return -1; }
}
