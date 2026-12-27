/* heap_marks.h  --  what of the game's heap is taken, for a build with gcc's sanitizers */
#ifndef HEAP_MARKS_H
#define HEAP_MARKS_H

#ifdef PORT_SANITIZED
enum { HEAP_GUARD = 16 };       /* so many bytes behind each block belong to nobody; addresses are others for it */
extern "C" {
void port_heap_taken(void *at, unsigned size, unsigned whole);
void port_heap_freed(void *at, unsigned whole);
/* New memory for the heap is about to be given to it, as if it was a block. */
static inline void port_heap_lent(void *at, unsigned whole) { port_heap_taken(at, whole - HEAP_GUARD, whole); }
void port_heap_open(void *at, unsigned whole);      /* the heap itself writes there */
void port_heap_check(void *at, unsigned whole);     /* a block is given back: is it one? */
}
#else
#define port_heap_lent(at, whole) ((void)0)
enum { HEAP_GUARD = 0 };
extern "C" void port_trace_taken(void *at, unsigned whole);
static inline void port_heap_taken(void *at, unsigned size, unsigned whole) { (void)size; port_trace_taken(at, whole); }
#define port_heap_freed(at, whole) ((void)0)
#define port_heap_open(at, whole) ((void)0)
#define port_heap_check(at, whole) ((void)0)
#endif

#endif
