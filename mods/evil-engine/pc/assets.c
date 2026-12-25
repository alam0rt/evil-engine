/* assets.c  --  the layers between the disc and the game, see assets.h. */
#include <stdlib.h>
#include <string.h>

#include "evil.h"
#include "port_runtime.h"

enum { MOST = 32 };
static const EvilLayer *s_layers[MOST];     /* the lowest first */
static int s_here[MOST];                    /* has something for the place that is being loaded */
static int s_count, s_begun, s_log;
static EvilPlace s_at;

/* On the first use, when all mods are known. */
static void begin(void) {
    const EvilMod *const *m;
    int i, n;
    if (s_begun) return;
    s_begun = 1;
    s_log = getenv("PORT_LOG_ASSETS") != 0;
    for (m = g_evilMods; *m; m++) {
        for (n = 0; (*m)->layers && (*m)->layers[n]; n++) {
            const EvilLayer *l = (*m)->layers[n];
            if (s_count == MOST) {
                port_log("assets: too many layers, %s is left out", l->name);
                continue;
            }
            for (i = s_count++; i && s_layers[i - 1]->height > l->height; i--) s_layers[i] = s_layers[i - 1];
            s_layers[i] = l;
        }
    }
}

int evil_place(const EvilPlace *at) {
    int i, any = 0;
    begin();
    s_at = *at;
    for (i = 0; i < s_count; i++) any |= s_here[i] = s_layers[i]->place && s_layers[i]->place(at);
    return any || s_log;
}

void evil_asset(int number, EvilAsset *a) {
    const char *from = a->data ? "disc" : 0;
    int i;
    for (i = 0; i < s_count; i++) if (s_here[i] && s_layers[i]->asset(number, a)) from = s_layers[i]->name;
    if (s_log && from) port_log("asset: %s-%d/%d: %s%s", s_at.id, s_at.stage, number, from, a->data ? "" : " (none)");
}

void *evil_sprite(unsigned id) {
    void *found = evil_disc_sprite(id), *other;
    const char *from = "disc";
    int i;
    begin();
    for (i = 0; i < s_count; i++) {
        if (!s_layers[i]->sprite || !(other = s_layers[i]->sprite(id, found))) continue;
        found = other;
        from = s_layers[i]->name;
    }
    if (s_log) port_log("asset: sprite %08x: %s", id, found ? from : "none");
    return found;
}
