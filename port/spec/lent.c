/* Memory that the port and the mods lend the game: see include/game_ptr.h. */
#include <stdlib.h>
#include <string.h>

#include "game_ptr.h"
#include "port_runtime.h"

#if __SIZEOF_POINTER__ == 4

/* Every address fits in the game's 4 bytes. */
void *port_lend(size_t size) { return calloc(size, 1); }
void port_lend_back(void *p) { free(p); }

#else
#include <SDL2/SDL.h>

/* One block, of which the system only gives what is used. Pieces lie in it one behind the other; each begins
 * with its size, and the lowest bit says that it is taken. The first that is large enough is used. */
enum { HEAD = 16 };
#define SIZE_OF(at) (*(size_t *)(void *)(g_lentMemory + (at)))

unsigned char *g_lentMemory = NO_MEMORY;
static size_t s_end;                    /* no piece is behind this */
static SDL_SpinLock s_lock;             /* pictures are also read on another thread */

void *port_lend(size_t size) {
    size_t need = (size + HEAD + 15) & ~(size_t)15, at;
    void *p = 0;
    if (size > LENT_MOST) return 0;
    SDL_AtomicLock(&s_lock);
    if (g_lentMemory == NO_MEMORY && !(g_lentMemory = malloc(LENT_MOST))) port_panic("lent memory: the system does not give %u bytes", LENT_MOST);
    for (at = 0; at < s_end; at += SIZE_OF(at) & ~(size_t)1) {
        size_t next;
        if (SIZE_OF(at) & 1) continue;
        while ((next = at + SIZE_OF(at)) < s_end && !(SIZE_OF(next) & 1)) SIZE_OF(at) += SIZE_OF(next);
        if (next == s_end) {            /* the last one: there is nothing here any more */
            s_end = at;
            break;
        }
        if (SIZE_OF(at) < need) continue;
        if (SIZE_OF(at) > need) SIZE_OF(at + need) = SIZE_OF(at) - need;
        SIZE_OF(at) = need | 1;
        p = g_lentMemory + at + HEAD;
        break;
    }
    if (!p && need <= LENT_MOST - s_end) {
        SIZE_OF(s_end) = need | 1;
        p = g_lentMemory + s_end + HEAD;
        s_end += need;
    }
    SDL_AtomicUnlock(&s_lock);
    if (p) memset(p, 0, need - HEAD);
    else port_log("lent memory: full, %u bytes are not to be had", (unsigned)size);
    return p;
}

void port_lend_back(void *p) {
    if (!p) return;
    SDL_AtomicLock(&s_lock);
    SIZE_OF((unsigned char *)p - g_lentMemory - HEAD) &= ~(size_t)1;
    SDL_AtomicUnlock(&s_lock);
}

void port_bad_pointer(const volatile void *p) {
    port_panic("the game cannot keep a pointer to %p: it is neither in its memory (%p) nor the program (%p) nor lent (%p)",
               (const void *)p, (void *)g_gameMemory, (const void *)__executable_start, (void *)g_lentMemory);
}
void port_bad_number(GameWord v) { port_panic("the game follows a pointer to %08x, where nothing is", v); }
#endif
