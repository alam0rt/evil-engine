#include "common.h"

/* The game's one GameState. Here and not in main.cc, where the compiler would run its constructor
 * before main(), without any of the console's memory. */
_Alignas(8) u8 g_GameStateBase[0x1A0];     /* as long as on the PlayStation */

/* 0x801FC400 on the PlayStation: World::LoadHeader writes a number there that nothing reads. */
u32 magicCopy asm("D_801FC400");

extern void GameState_dtor(void *game, s32 flags);
extern void GameState_ctor(void *game);

/* The PC port calls these wrappers explicitly rather than running the PSX
 * init/fini tables. Dtor flag 2 leaves the static object itself allocated. */
void DestroyStaticGameState(void) {
    GameState_dtor(g_GameStateBase, 2);
}

void ConstructStaticGameState(void) {
    GameState_ctor(g_GameStateBase);
}
