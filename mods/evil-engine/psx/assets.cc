/* On a PlayStation there are no layers: everything comes from the disc. */
#include "types.hh"
#include "assets.h"

extern "C" {
void  evil_level_loaded(void *) {}
void  evil_stage_loaded(void *) {}
void *evil_sprite(unsigned id) { return evil_disc_sprite(id); }
}
