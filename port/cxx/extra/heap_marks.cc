/*
 * In a build with gcc's sanitizers: the game's heap is one block to ASan, so it would see neither the use of
 * something that was deleted nor a write behind the end of an object. Here it is told what is taken.
 */
#ifdef PORT_SANITIZED
#include <sanitizer/asan_interface.h>
#include <sanitizer/common_interface_defs.h>
#include "heap_marks.h"

extern "C" {
void port_log(const char *format, ...);
char *getenv(const char *);
unsigned long strtoul(const char *, char **, int);

/* PORT_HEAP_WATCH=801a75b0: who takes and who frees the block with this address. A report of ASan names the address, and
 * it is the same in the next run. */
static void watch(const char *what, void *at, unsigned size) {
    static unsigned long wanted = 1;
    if (wanted == 1) wanted = getenv("PORT_HEAP_WATCH") ? strtoul(getenv("PORT_HEAP_WATCH"), 0, 16) : 0;
    if (!wanted || wanted - (unsigned long)at >= size) return;
    port_log("heap: %u bytes at %p %s", size, at, what);
    __sanitizer_print_stack_trace();
}

void port_heap_taken(void *at, unsigned size, unsigned whole) {
    watch("taken", at, whole);
    ASAN_POISON_MEMORY_REGION(at, whole);
    ASAN_UNPOISON_MEMORY_REGION(at, size);
}
void port_heap_open(void *at, unsigned whole) { ASAN_UNPOISON_MEMORY_REGION(at, whole); }
void port_heap_freed(void *at, unsigned whole) {
    watch("freed", at, whole);
    ASAN_POISON_MEMORY_REGION(at, whole);
}

/* Something freed twice cannot be read any more, which ASan reports by itself. Given back with another size than it
 * was taken with, its last byte is not in the guard. */
void port_heap_check(void *at, unsigned whole) {
    if (!__asan_address_is_poisoned(at) && !__asan_address_is_poisoned((char *)at + whole - 1)) {
        port_log("heap: runtime error: a block is given back with another size than it has: %u", whole);
        __sanitizer_print_stack_trace();
    }
}
}
#endif
