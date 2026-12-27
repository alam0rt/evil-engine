/*
 * What the port adds to the game's main().
 *
 * main() itself is the game's own, in src/cxx/main.cc. port/cxx/patches.py cuts it in two, so that the
 * port's loop (spec/port_boot.c) can do its part between two steps, and calls what is here.
 */
#include "player.hh"
#include "asset_names.hh"
#include "port_runtime.h"
#include "port_hal.h"

extern "C" {
void ConstructStaticGameState();            /* decomp/boot/static_game_state.c */
char *getenv(const char *name);
long strtol(const char *text, char **end, int base);
}

/* On a PlayStation these are static objects in the program. Here they are at the same places of the
 * console's memory, so that a trace of it has them, and pointers to them are the same as there. */
#define PSX_PLAYER_STATE 0x8009B1D8u
#define PSX_PAD_1        0x8009B14Cu
#define PSX_PAD_2        0x8009B160u

/* Before the game touches any of them. */
extern "C" void port_boot_globals() {
    ConstructStaticGameState();
    g_pPlayerState = (PlayerState *)port_psx2host(PSX_PLAYER_STATE);
    pad1 = (Pad *)port_psx2host(PSX_PAD_1);
    pad2 = (Pad *)port_psx2host(PSX_PAD_2);
}

/* PORT_LEVEL and PORT_STAGE, for tests: where a new game begins. */
extern "C" void port_boot_level() {
    const char *level = getenv("PORT_LEVEL"), *stage = getenv("PORT_STAGE");
    if (level && *level) g_pPlayerState->level = strtol(level, 0, 0);
    if (stage && *stage) {
        g_pPlayerState->stage = strtol(stage, 0, 0);
        if (!g_pPlayerState->stage) g_pPlayerState->stage = 1;      /* they count from 1 */
    }
}

/* PORT_DEMO=1: the level's own demo, as GameState::StartLevel begins one. GameState::Start calls this
 * BETWEEN loading the level and MakePlayer, where the PlayStation does it: the sign takes its memory before
 * Klaymen, and MakePlayer draws from rand(), after srand(1). So a run is the same every time, and can be
 * compared with one from a PlayStation. For levels that have a recording (asset 700): BOIL, BRG1, CAVE,
 * FOOD, GLID, MENU, SCIE, TMPL, WEED; with PORT_LEVEL. */
extern "C" void port_demo_prestart(void *game) {
    GameState *gs = (GameState *)game;
    u8 *demo;
    if (!getenv("PORT_DEMO")) return;
    demo = gs->level.Demo();
    if (!demo) {
        port_log("demo: no asset-700 replay data in this level; PORT_DEMO ignored");
        return;
    }
    srand(1);
    pad1->SetRecording(demo);
    pad1->Play(1);
    /* StartLevel is called after Pad::Update of its step, and this before the first one: the first
     * buttons are held for one step more, or all that follows is one step early. */
    pad1->timer++;
    gs->demo = 1;                           /* Start has just cleared it */
    Entity *sign = new Entity(SPR_OPTION_DEMO_TEXT, 30000, 160, 32, 0);
    sign->SetXform(&Placed::FixedX);
    sign->SetYform(&Placed::FixedY);
    sign->ctx->SetBlend(1);
    gs->Add(sign);
    port_log("demo: playback on (%u RLE entries), banner spawned", *(u16 *)demo);
}

/* In each step, after everything has moved. */
extern "C" void port_trace_step(void *game) {
    GameState *gs = (GameState *)game;
    /* PORT_TRACE_GS=1: when something that ends a level or stops the world changes. */
    if (getenv("PORT_TRACE_GS")) {
        static u8 before[8];
        u8 now[8] = { gs->levelOver, gs->quit, gs->nextLevel, gs->paused, gs->unpauseAtZero, gs->freezeWorld, gs->worldFrozen, gs->resumeSmall };
        u8 same = 1;
        for (s32 i = 0; i < 8; i++) {
            if (now[i] != before[i]) same = 0;
            before[i] = now[i];
        }
        if (!same) port_log("gs: over=%d quit=%d next=%d paused=%d unpause=%d freeze=%d/%d small=%d",
                            now[0], now[1], now[2], now[3], now[4], now[5], now[6], now[7]);
    }
    /* PORT_TRACE_PLAYER=1: Klaymen in each step. */
    if (getenv("PORT_TRACE_PLAYER")) {
        static u32 step;
        Player *p = (Player *)gs->player;
        step++;
        if (p && gs->level.Flags() & (LEVEL_GLIDE | LEVEL_SOAR | LEVEL_RUNN | LEVEL_MENU | LEVEL_FINN)) {     /* not a Player */
            Entity *e = p;
            /* On Drivey the picture follows something else, that nobody sees. He has the same size as Klaymen. */
            if (gs->level.Flags() & LEVEL_SOAR) for (TickNode *l = gs->ticking; l; l = l->next) if (l->item->allocSize == 0x3E8) e = (Entity *)l->item;
            port_log("plr f=%u x=%d y=%d tick=%p render=%p", step, e->x, e->y, (void *)e->tick.fn, (void *)e->render.fn);
        } else if (p) {
            Pad *in = p->pInput;
            port_log("plr f=%u x=%d y=%d face=%d/%d vx=%d spd=%d push=%d held=%04x prs=%04x tick=%p render=%p",
                     step, p->x, p->y, p->flipX, p->flipY, p->stepX, p->maxVel, p->push,
                     in ? in->held : 0, in ? in->pressed : 0, (void *)p->tick.fn, (void *)p->render.fn);
        }
    }
}
