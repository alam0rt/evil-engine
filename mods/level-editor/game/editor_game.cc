/*
 * Between the game and the level editor.
 */
#include "events.h"
#include "game.hh"
#include "maps.h"
#include "play.h"
#include "stage.h"

extern "C" char *getenv(const char *);
extern "C" char *strstr(const char *, const char *);
extern "C" int sprintf(char *, const char *, ...);
#include "port_saves.h"
extern "C" void port_log(const char *format, ...);

/* Where the game is now. */
extern "C" int port_editor_where(char *id, int *stage, int *x, int *y) {
    GameState *g = g_pGameState;
    char *now = g ? g->level.Id() : 0;
    if (!now) return 0;
    memcpy(id, now, 5);
    *stage = g->level.Stage();
    *x = g->camX + 160;
    *y = g->camY + 120;
    return 1;
}

/* Starts a stage, as from the menu. */
extern "C" void port_editor_start(int number, int stage) {
    GameState *g = g_pGameState;
    if (g->demo) {
        g->demo = 0;
        g->pad->Play(0);
    }
    evil_happened(EVIL_CODE, -1, 0);
    if (g->paused) g->Unpause();
    if (!g_pPlayerState->lives) g_pPlayerState->lives = 5;
    if (g->level.Level() != number || !g->level.Id()) {
        /* As when the level before it was finished, without its film and loading picture. */
        g->level.SeekLevel(number, 0, 0);
        g->StartLevel(99);
        if (stage == 1) return;
    }
    g->StartLevel(stage);
}

/* As the first level of a custom game, with nothing in his pockets. */
extern "C" void port_map_start() {
    evil_play_next(EVIL_PLAY_CUSTOM, 0);
    g_pPlayerState->Reset();
    port_saves_start(-1);
    port_editor_start(MAP_LEVEL, 1);
}

extern "C" int port_editor_slope(int kind, int x) { return kind > 0 && kind < 0x3C ? g_pGameState->SlopeHeight(kind, x) : 0; }

/* PORT_LIST_OBJECTS: make one of each kind of object in the stage, and say which picture it
 * has. tools/gen_object_catalog.py makes the editor's list from that. */
extern "C" { u32 g_lastSprite; }             /* patches.py: the first sprite looked up since */
extern "C" void port_list_objects() {
    GameState *g = g_pGameState;
    struct Made { s32 kind, group; };
    static Made made[1000];
    s32 madeCount = 0;
    s32 count = 0;
    for (DefNode *n = g->defs; n; n = n->next) count++;
    SpawnDef **defs = (SpawnDef **)AllocateFromHeap(g_pScreen, 4, count, 0);
    s32 i = 0;
    for (DefNode *n = g->defs; n; n = n->next) defs[i++] = n->item;
    for (i = 0; i < count; i++) {
        SpawnDef *d = defs[i];
        s32 kind = d->type;
        s32 group = kind == 95 ? d->group : 0, k;       /* 95: the group chooses the picture */
        if (kind >= g->makerCount || !g->makers[kind]) continue;
        char number[8];
        sprintf(number, ",%d,", kind);
        if (strstr(getenv("PORT_LIST_OBJECTS"), number)) continue;     /* it crashes on its own */
        for (k = 0; k < madeCount; k++) if (made[k].kind == kind && made[k].group == group) break;
        if (k < madeCount || madeCount == 1000) continue;
        made[madeCount].kind = kind;
        made[madeCount++].group = group;
        MakeFn make = g->makers[kind];
        g_lastSprite = 0;
        s32 l = d->area.l - d->x, t = d->area.t - d->y, r = d->area.r - d->x, b = d->area.b - d->y;
        port_log("object? %d", kind);
        (g->*make)(d);
        port_log("object %d %d %08x %d %d %d %d %d %d", kind, d->group, g_lastSprite, l, t, r, b, d->channel, d->layer);
    }
}
