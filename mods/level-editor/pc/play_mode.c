/* play_mode.c  --  the modes that there are, see play_mode.h. */
#include <string.h>

#include "editor.h"
#include "maps.h"
#include "own_stage.h"
#include "play_mode.h"
#include "stage.h"

static const PlayMode *s_modes[PLAY_MODES];
static int s_count;
void play_mode_add(const PlayMode *m) { if (s_count < PLAY_MODES) s_modes[s_count++] = m; }
int play_mode_count(void) { return s_count; }
const PlayMode *play_mode_at(int i) { return i >= 0 && i < s_count ? s_modes[i] : NULL; }
const PlayMode *play_mode_named(const char *word) {
    int i;
    for (i = 0; i < s_count; i++) if (!strcmp(s_modes[i]->word, word)) return s_modes[i];
    return NULL;
}
const PlayMode *play_mode_of(const Stage *s) { return s && s->map.on && s->map.play[0] ? play_mode_named(s->map.play) : NULL; }
int play_kind_mine(const Stage *s, int layer, int type) {
    const PlayMode *m = play_mode_of(s);
    int i;
    for (i = 0; m && i < m->kindCount; i++) if (m->kinds[i].layer == layer && m->kinds[i].type == type) return 1;
    return 0;
}
const char *own_play(void) {
    const Stage *s = own_stage_here() == MAP_LEVEL ? map_used() : NULL;
    return s ? s->map.play : "";
}

/* The things of the disc, then those of the modes. */
int kind_count(void) {
    int i, n = g_objectKindCount;
    for (i = 0; i < s_count; i++) n += s_modes[i]->kindCount;
    return n;
}
const ObjectKind *kind_at(int n) {
    int i;
    if (n < g_objectKindCount) return &g_objectKinds[n];
    n -= g_objectKindCount;
    for (i = 0; i < s_count; n -= s_modes[i++]->kindCount) if (n < s_modes[i]->kindCount) return &s_modes[i]->kinds[n];
    return &g_objectKinds[0];
}
