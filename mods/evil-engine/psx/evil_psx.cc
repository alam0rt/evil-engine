/* What the mods have from evil-engine on a PlayStation. There are no settings: what is built in is on, and
 * there is no more memory than the console has. Tell your mod's part of what happens by defining
 *     extern "C" void evil_<mod>_event(const EvilEvent *e)
 * in its psx/; tools/psx_build.py lists those in g_evilEvents. */
#include "types.hh"
#include "events.h"
#include "memory.h"

extern "C" {
extern void (*const g_evilEvents[])(const EvilEvent *e);       /* 0 after the last */
void evil_pass_on(const EvilEvent *e) {
    for (s32 i = 0; g_evilEvents[i]; i++) g_evilEvents[i](e);
}
int evil_hold(unsigned) { return 0; }
int evil_intro_unwanted() { return 0; }
int evil_watching() { return 0; }
int evil_demo_plain(int demo) { return demo; }

int  evil_more_memory() { return 0; }
void evil_lend_memory() {}
void port_more_reset() {}
int  port_more_take(short *, short *, int, int, int) { return 0; }
int  port_more_free(int, int) { return 0; }
int  port_more_take_palette(short *, short *, int) { return 0; }
int  port_more_free_palette(int, int) { return 0; }
int  port_more_has_room(int original, int) { return original; }

/* The picture is never wider than the original's. */
int g_playMargin, g_playMarginY, g_playEdge;
/* In place of functions of mods that are not there (declared as weak). */
int evil_nothing() { return 0; }
char *getenv(const char *) { return 0; }
void port_log(const char *, ...) {}
}
