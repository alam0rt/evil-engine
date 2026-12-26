/* =============================================================================
 * game_boot.c  --  what the port adds to the game's main()
 * =============================================================================
 * main() itself is the game's own, in src/cxx/main.cc. port/cxx/patches.py cuts it in two, so that the
 * port's loop (spec/port_boot.c) can do its part between two steps, and calls what is here.
 * ========================================================================== */
#include <string.h>
#include "common.h"
#include "globals.h"
#include "port_runtime.h"
#include "port_hal.h"

/* On a PlayStation these point to static objects in the program. Here they point to the same places of the
 * console's memory, so that a trace of it has them, and pointers to them are the same as there. */
#define PSX_PLAYER_STATE  0x8009B1D8u
#define PSX_INPUT_STATE_A 0x8009B14Cu
#define PSX_INPUT_STATE_B 0x8009B160u
extern u8   *PLAYER_STATE_DATA asm("D_800A597C");
extern void *g_pInputStateA asm("D_800A5964");
extern void *g_pInputStateB asm("D_800A5968");

extern void ConstructStaticGameState(void);
extern u8  *LevelData_Demo(void *ctx);
extern void Pad_SetRecording(void *input, void *dataBase);
extern void Pad_Play(void *input, u8 enable);
extern void srand(unsigned int seed);
extern u8  *AllocateFromHeap(void *heap, u32 size, u32 count, u8 flag);
extern Entity *Entity_ctor_u32_s16_s16_s16_u8(Entity *entity, u32 spriteId, s32 z, s16 x,
                                s16 y, s32 flags);
extern long GetTPage(int tp, int abr, int x, int y);
extern void World_Add(void *gs, void *ent);
extern void Placed_FixedX();
extern void Placed_FixedY();
extern char *getenv(const char *name);
extern long strtol(const char *s, char **end, int base);

/* Before the game touches any of them. */
void port_boot_globals(void) {
    ConstructStaticGameState();
    PLAYER_STATE_DATA = port_psx2host(PSX_PLAYER_STATE);
    g_pInputStateA = port_psx2host(PSX_INPUT_STATE_A);
    g_pInputStateB = port_psx2host(PSX_INPUT_STATE_B);
}

/* PORT_LEVEL and PORT_STAGE, for tests: where a new game begins. */
void port_boot_level(void) {
    const char *lv = getenv("PORT_LEVEL");
    const char *st = getenv("PORT_STAGE");
    if (lv && *lv) PLAYER_STATE_DATA[0] = (u8)strtol(lv, NULL, 0);
    if (st && *st) {
        u8 stage = (u8)strtol(st, NULL, 0);
        PLAYER_STATE_DATA[1] = stage ? stage : 1;       /* stages count from 1 */
    }
}

/* PORT_DEMO=1: replicate GameState_StartLevel's attract-demo branch
 * (gs->demo_return_flag path, asm @0x8007DB44..0x8007DC58) for the port's
 * boot-time level load, which bypasses GameState_StartLevel. Called by
 * GameState_Start BETWEEN the level load and GameState_MakePlayer -- the
 * exact PS1 slot. Position is load-bearing twice over: the banner's 0x100
 * heap allocation precedes the player's on PS1 (running it after boot-init
 * left every later heap object 0x390 below its PS1 address), and
 * GameState_MakePlayer draws rand() (entity baseRGB), so srand(1) must
 * precede it for RNG-stream parity. With bios.c's PSX-LCG rand this makes a
 * demo run deterministic and directly diffable against a PS1 reference trace
 * (make port-trace / diffdb --offset). Requires a level that carries asset
 * 700 (replay data): BOIL, BRG1, CAVE, FOOD, GLID, MENU, SCIE, TMPL, WEED --
 * combine with PORT_LEVEL. */
void port_demo_prestart(void *arg0) {
    u8 *gs = (u8 *)arg0;
    void *ctx = (void *)(gs + 0x84);
    u8 *demoData;

    if (!getenv("PORT_DEMO")) {
        return;
    }
    demoData = LevelData_Demo(ctx);
    if (demoData == NULL) {
        port_log("demo: no asset-700 replay data in this level; PORT_DEMO ignored");
        return;
    }

    srand(1);
    Pad_SetRecording(g_pInputStateA, demoData);
    Pad_Play(g_pInputStateA, 1);

    /* Frame-phase alignment: on PS1, GameState_StartLevel enables playback
     * MID-frame -- after that frame's Pad_Update already ran -- so the
     * first consuming Pad_Update is one frame later than the port's
     * (boot-init runs before frame 1). Extend the first RLE entry by one
     * frame so every input flip lands on the same frame as the PS1 trace
     * (measured: without this, the demo's first directional input -- the
     * walk after the spawn landing -- fired one frame early, a constant
     * 1-frame/3px lead for the whole run). */
    ((InputState *)g_pInputStateA)->playback_timer += 1;

    /* demo_return_flag: set before GameState_StartLevel on PS1 (attract
     * sequence); GameState_Start just cleared it, so restore for parity. */
    gs[0x152] = 1;

    /* the "demo" overlay banner (sprite 0x28C080DF, z 0x7530, at 160/32) */
    {
        u8 *e = AllocateFromHeap(g_pScreen, 0x100, 1, 0);
        u8 *prim;
        Entity_ctor_u32_s16_s16_s16_u8((Entity *)e, 0x28C080DF, 0x7530, 0xA0, 0x20, 0);
        *(u32 *)(e + 0x24) = 0xFFFF0000u;
        *(void **)(e + 0x28) = (void *)Placed_FixedX;
        *(u32 *)(e + 0x2C) = 0xFFFF0000u;
        *(void **)(e + 0x30) = (void *)Placed_FixedY;
        prim = *(u8 **)(e + 0x34);
        *(s16 *)(prim + 0x24) =
            (s16)GetTPage(prim[0x32], 1,
                          *(s16 *)(prim + 0x10) & ~0x3F,
                          *(s16 *)(prim + 0x12) & ~0xFF);
        World_Add(arg0, e);
    }
    port_log("demo: playback on (%u RLE entries), banner spawned",
             *(u16 *)demoData);
}

/* In each step, after everything has moved. */
void port_trace_step(void *gs) {
    /* PORT_TRACE_GS=1: log GameState transition-flag changes (debug). */
    if (getenv("PORT_TRACE_GS")) {
        static u8 prev[8];
        u8 cur[8];
        cur[0] = *((u8 *)gs + 0x146); cur[1] = *((u8 *)gs + 0x147);
        cur[2] = *((u8 *)gs + 0x148); cur[3] = *((u8 *)gs + 0x150);
        cur[4] = *((u8 *)gs + 0x151); cur[5] = *((u8 *)gs + 0x149);
        cur[6] = *((u8 *)gs + 0x14A); cur[7] = *((u8 *)gs + 0x14B);
        if (memcmp(prev, cur, 8) != 0) {
            port_log("gs: adv=%d next=%d direct=%d menu=%d fade=%d chk=%d/%d/%d",
                     cur[0], cur[1], cur[2], cur[3], cur[4], cur[5], cur[6], cur[7]);
            memcpy(prev, cur, 8);
        }
    }
    /* PORT_TRACE_PLAYER=1: per-frame player-entity dump (debug). */
    if (getenv("PORT_TRACE_PLAYER")) {
        static unsigned dbg_frame;
        u8 *pl = *(u8 **)((u8 *)gs + 0x2C);
        dbg_frame++;
        if (pl != NULL) {
            u8 *in = *(u8 **)(pl + 0x100);
            port_log("plr f=%u x=%d y=%d face=%d/%d vx=%d spd=%d conv=%d held=%04x prs=%04x tick=%p phys=%p",
                     dbg_frame, *(s16 *)(pl + 0x68), *(s16 *)(pl + 0x6A),
                     pl[0x74], pl[0x75], *(s32 *)(pl + 0xB4), *(s32 *)(pl + 0x124),
                     *(s16 *)(pl + 0x160),
                     in ? *(u16 *)(in + 0) : 0, in ? *(u16 *)(in + 2) : 0,
                     *(void **)(pl + 0x04), *(void **)(pl + 0x20));
        }
    }
}
