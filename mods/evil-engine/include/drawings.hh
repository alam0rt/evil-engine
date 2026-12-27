/* drawings.hh -- for mods that put drawings of their own into the game's list. */
#ifndef EVIL_DRAWINGS_HH
#define EVIL_DRAWINGS_HH
/* A new stage has a new list, and what was put into the last one is not there. */
static inline u8 IsDrawn(World *w, Drawable *d) {
    for (DrawNode *n = w->drawing; n; n = n->next) if (n->item == d) return 1;
    return 0;
}
#endif
