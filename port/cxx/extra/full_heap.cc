/*
 * When the game's memory is full. The original never checks: AllocateFromHeap gives 0 and the next
 * object is written there. Its own levels stay below that, but not one with some hundred things more.
 *
 * The first time that something does not fit, the heap gets a spare piece from what the port keeps
 * free above the console's memory (port_heap.c), so that what is being made can be finished. From
 * then on no more things of the level are made, nor small effects, until as much is free again.
 * Things that are left out are tried again in every second step, as the level does anyway.
 * Until then nothing is different from the original.
 */
#include "screen.hh"
#include "heap.hh"
#include "port_hal.h"

extern "C" {
void *port_psx2host(unsigned psx_addr);
void port_log(const char *format, ...);
int g_heapSpare;                            /* in the heap's units of 16 bytes; 0 = it was never full */
}

/* evil-engine lends 0x80800000 to 0x80880000 (mods/evil-engine/game/lend.cc). */
enum { SPARE_AT = 0x80880000, SPARE_SIZE = 512 * 1024, FOR_ONE_THING = 0x400 };

/* `units` do not fit. 1 = now they may. */
extern "C" int port_heap_full(int units) {
    if (g_heapSpare) return 0;
    s32 size = SPARE_SIZE - 32, most = (0xFFF0 - SCREEN->unitsLeft) * 16;       /* it counts in 16 bits */
    if (size > most) size = most;
    if (units * 16 > size) return 0;
    s32 before = SCREEN->unitsLeft;
    port_heap_lent(port_psx2host(SPARE_AT), (size + 19 + HEAP_GUARD) & ~15);
    FreeFromHeap(g_pScreen, (u8 *)port_psx2host(SPARE_AT) + 4, size, 1);
    g_heapSpare = SCREEN->unitsLeft - before;
    if (g_heapSpare) port_log("heap: full, some things of this level are left out");
    return g_heapSpare != 0;
}
extern "C" int port_heap_crowded() { return g_heapSpare && SCREEN->unitsLeft < g_heapSpare + FOR_ONE_THING; }
