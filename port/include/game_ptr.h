/* =============================================================================
 * game_ptr.h  --  the pointers in the game's memory
 * =============================================================================
 * The game keeps pointers in 4 bytes, and its data are laid out for that. In a
 * 32-bit build that is the address itself. In a 64-bit one it is a number, and
 * what a number means does not depend on where the system has put anything:
 *
 *   0x80000000 + n   the console's memory, and what the port keeps free above it
 *   0x56000000 + n   the program: functions, tables, variables
 *   0xC5A30000 + n   what the port and the mods lend the game (port_lend)
 *   0                0
 *
 * A pointer to anything else (the stack, malloc) cannot be kept there, and ends
 * the program at once. In the C++ psx_abi.hh does this by itself, with Ptr<T>.
 * ========================================================================== */
#ifndef GAME_PTR_H
#define GAME_PTR_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef unsigned GameWord;

#define LENT_NUMBER    0xC5A30000u      /* no round one: the game has much data like 0xC000xxxx */
#define LENT_MOST      0x20000000u

/* Memory that the game may have pointers to, with zeros. Like calloc and free; 0 when there is no more. */
void *port_lend(size_t size);
void  port_lend_back(void *p);

#if __SIZEOF_POINTER__ == 4
static inline GameWord port_number(const volatile void *p) { return (GameWord)p; }
static inline void *port_pointer(GameWord v) { return (void *)v; }
#else

#define GAME_NUMBER    0x80000000u
#define GAME_MOST      0x01000000u
#define PROGRAM_NUMBER 0x56000000u      /* where a 32-bit program is, so that a trace leaves out both */
#define PROGRAM_MOST   0x0A000000u

extern unsigned char g_gameMemory[GAME_MOST];
/* NO_MEMORY until the first piece is lent, which is no address of a program. */
#define NO_MEMORY ((unsigned char *)((uintptr_t)1 << 63))
extern unsigned char *g_lentMemory;
extern const char __executable_start[] __attribute__((visibility("hidden")));      /* the linker's */
void port_bad_pointer(const volatile void *p) __attribute__((noreturn, cold));
void port_bad_number(GameWord v) __attribute__((noreturn, cold));

/* `(Shape *)1`, or an address of the console: known when this is compiled, and then an error there. */
void port_constant_pointer(void) __attribute__((error("a constant is kept as a pointer: port_pointer() is for an address of the console, and what is no address has to be a number")));
#define IS_SMALL(p) ((uintptr_t)(p) - 1 < 0xFFFFFFFFu)

static inline GameWord port_number(const volatile void *p) {
    uintptr_t at = (uintptr_t)p, d;
    if (__builtin_constant_p(IS_SMALL(p)) && IS_SMALL(p)) port_constant_pointer();
    if (!p) return 0;
    if ((d = at - (uintptr_t)g_gameMemory) < GAME_MOST) return GAME_NUMBER + (GameWord)d;
    if ((d = at - (uintptr_t)__executable_start) < PROGRAM_MOST) return PROGRAM_NUMBER + (GameWord)d;
    if ((d = at - (uintptr_t)g_lentMemory) < LENT_MOST) return LENT_NUMBER + (GameWord)d;
    port_bad_pointer(p);
}
static inline void *port_pointer(GameWord v) {
    if (v - GAME_NUMBER < GAME_MOST) return g_gameMemory + (v - GAME_NUMBER);
    if (!v) return 0;
    if (v - PROGRAM_NUMBER < PROGRAM_MOST) return (char *)__executable_start + (v - PROGRAM_NUMBER);
    if (v - LENT_NUMBER < LENT_MOST) return g_lentMemory + (v - LENT_NUMBER);
    port_bad_number(v);
}
#endif

#ifdef __cplusplus
}
#endif
#endif
