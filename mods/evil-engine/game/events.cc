/* events.cc  --  works out what a mod is told, see events.h. */
#include "player.hh"
#include "enemy.hh"
#include "map_air.h"
#include "events.h"
#include "play.h"

enum { ENEMIES = 512 };
static struct { Enemy *who; s16 type, own; } s_enemies[ENEMIES];     /* own: which of the stage's, or -1 */
static struct { s16 x, y; u16 type; u8 beaten; } s_own[ENEMIES];
static s32 s_ownCount;
enum { TREASURES = 32 };
static struct { s16 x, y; u8 present, taken; } s_treasures[TREASURES];
static s32 s_treasureCount;
static s32 s_enemyCount, s_steps;
static u8 s_playing;                    /* a stage has begun, and not ended */
static u8 s_died;                       /* ... and it begins again */
static u8 s_gaveUp, s_scenery;
static u8 s_ending;                     /* the results after the last level */
static s16 s_level, s_stage;            /* when it is left, the game has the next one already */
static Point s_at;                      /* where Klaymen last was in the level */

static u8 Quiet() { return !g_pGameState || g_pGameState->demo; }

static void Tell(EvilWhat what, s32 kind, s32 count, s32 again, Point at, void *who) {
    EvilEvent e = { what, kind, count, again, at.x, at.y, who, evil_watching() };
    evil_pass_on(&e);
}

/* SpawnDef::type of what can be shot or jumped on: skullmonkeys and ynts that walk, fly, jump, eat and poke, Sno-Blos, shooting
 * heads. Hover robots only fall while the world is frozen, so nobody is asked for them. */
static u8 IsEnemy(s32 type) {
    static const u8 k[] = { 0, 3, 4, 10, 24, 26, 27, 41, 42, 43, 44, 47, 48, 53, 54, 55, 60, 84, 86, 87, 88, 96, 99, 106, 107, 108,
                            112, 113, 114, 115, 116, 117, 118 };
    for (u32 i = 0; i < sizeof(k); i++) if (k[i] == type) return 1;
    return 0;
}
static s16 FindOwn(const SpawnDef *d) {
    for (s32 i = 0; i < s_ownCount; i++) if (s_own[i].x == d->x && s_own[i].y == d->y && s_own[i].type == d->type) return i;
    return -1;
}
/* SpawnDef::type of an icon, a Q, and a present, which has them as 23 and 24. */
enum { ICON_1970 = 69, SWIRLY_Q = 70, PRESENT = 81 };
static void CountTreasures(GameState *g) {
    s_treasureCount = 0;
    for (DefNode *n = g->defs; n && s_treasureCount < TREASURES; n = n->next) {
        const SpawnDef *d = n->item;
        u8 present = d->type == PRESENT && (d->group == 23 || d->group == 24);
        if (!present && d->type != ICON_1970 && d->type != SWIRLY_Q) continue;
        s_treasures[s_treasureCount].x = d->x;
        s_treasures[s_treasureCount].y = d->y;
        s_treasures[s_treasureCount].present = present;
        s_treasures[s_treasureCount++].taken = 0;
    }
}
extern "C" void evil_treasure_taken(const void *spawn) {
    const SpawnDef *d = (const SpawnDef *)spawn;
    s32 i, best = -1, nearest = 0;
    for (i = 0; i < s_treasureCount; i++) if (!s_treasures[i].present && s_treasures[i].x == d->x && s_treasures[i].y == d->y) {
        s_treasures[i].taken = 1;
        return;
    }
    /* What was in a present is new, and lies where that was opened. */
    for (i = 0; i < s_treasureCount; i++) if (s_treasures[i].present && !s_treasures[i].taken) {
        s32 dx = s_treasures[i].x - d->x, dy = s_treasures[i].y - d->y, away = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (best < 0 || away < nearest) best = i, nearest = away;
    }
    if (best >= 0) s_treasures[best].taken = 1;
}
extern "C" int evil_treasures(int *taken) {
    if (taken) for (s32 i = *taken = 0; i < s_treasureCount; i++) *taken += s_treasures[i].taken;
    return s_treasureCount;
}
static void CountOwn(GameState *g) {
    CountTreasures(g);
    s_ownCount = 0;
    for (DefNode *n = g->defs; n && s_ownCount < ENEMIES; n = n->next) {
        const SpawnDef *d = n->item;
        if (!IsEnemy(d->type) || FindOwn(d) >= 0) continue;
        s_own[s_ownCount].x = d->x;
        s_own[s_ownCount].y = d->y;
        s_own[s_ownCount].type = d->type;
        s_own[s_ownCount++].beaten = 0;
    }
}
extern "C" int evil_enemies(int *beaten) {
    if (beaten) for (s32 i = *beaten = 0; i < s_ownCount; i++) *beaten += s_own[i].beaten;
    return s_ownCount;
}

static void LookWhere() {
    Entity *p = g_pGameState->player;
    /* While he dies he is held in the middle of the picture. */
    if (!p || p->xform == (CoordFn)&Placed::FixedX) return;
    s_at.x = p->WorldX();
    s_at.y = p->WorldY();
}

extern "C" { int (*evil_air_of)(int level, int stage, EvilAirMap *out); }

extern "C" void evil_happened(int what, int kind, int count) {
    if (Quiet() || !s_playing) return;
    if (what == EVIL_DIED) {
        s_died = 1;
        s_enemyCount = 0;               /* the stage is about to be made again */
    }
    if (what == EVIL_STEP) {
        LookWhere();
        count = ++s_steps;
    }
    /* These lead to other levels, the first by the original's list of them. */
    if (what == EVIL_CODE && (kind == 0 || kind == 12 || kind == 13)) s_gaveUp = 1;
    Tell((EvilWhat)what, kind, count, 0, s_at, g_pGameState->player);
}

extern "C" void evil_game(int what, int kind, int count) {
    if (what == EVIL_GAME_FINISHED) {
        if (Quiet()) return;
        s_ending = 1;
    }
    Tell((EvilWhat)what, kind, count, 0, s_at, 0);
}
extern "C" void evil_only_shown() { s_scenery = 1; }
extern "C" void evil_gave_up() { s_gaveUp = 1; }
static u8 Finished(GameState *g) { return g->nextLevel && !g->quit && !s_gaveUp; }

extern "C" int evil_finished() { return s_playing && g_pGameState && Finished(g_pGameState); }

extern "C" int evil_holds() {
    GameState *g = g_pGameState;
    if ((!s_playing && !s_ending) || Quiet() || evil_watching() || g->paused || g->levelOver || !Finished(g)) return 0;
    return evil_hold(g->pad->pressed);
}

extern "C" void evil_stage(int left) {
    GameState *g = g_pGameState;
    if (left) {
        if (s_playing && !Quiet()) Tell(EVIL_STAGE_LEFT, s_level, s_stage, !Finished(g), s_at, g->player);
        s_playing = s_died = s_gaveUp = s_ending = s_scenery = 0;
        s_enemyCount = 0;
        return;
    }
    if (s_scenery || g->level.Flags() & (LEVEL_MENU | LEVEL_RESULTS)) return;
    u8 again = s_died;
    s_playing = 1;
    s_level = g->level.Level();
    s_stage = g->level.Stage();
    s_died = 0;
    if (!again) {
        s_steps = 0;
        CountOwn(g);
    }
    if (Quiet()) return;
    LookWhere();
    Tell(EVIL_STAGE_START, s_level, s_stage, again, s_at, g->player);
}

extern "C" void evil_enemy_made(void *enemy, const void *spawn) {
    const SpawnDef *d = (const SpawnDef *)spawn;
    if (s_enemyCount == ENEMIES) return;
    s_enemies[s_enemyCount].who = (Enemy *)enemy;
    s_enemies[s_enemyCount].own = d ? FindOwn(d) : -1;
    s_enemies[s_enemyCount++].type = d ? d->type : -1;
}

enum { HOLE_MONKEY = 41, REGROWING = 27 };
static void Beaten(Enemy *e, s16 type, s16 own) {
    if (own >= 0) s_own[own].beaten = 1;
    if (Quiet() || !s_playing) return;
    Point at;
    at.x = e->WorldX();
    at.y = e->WorldY();
    Tell(EVIL_ENEMY_BEATEN, type, 0, 0, at, e);
}
extern "C" void evil_enemy_burst(void *enemy) {
    for (s32 i = 0; i < s_enemyCount; i++) if (s_enemies[i].who == enemy) Beaten(s_enemies[i].who, s_enemies[i].type, s_enemies[i].own);
}

/* It is about to be deleted: beaten, or only too far away? */
extern "C" void evil_gone(void *entity) {
    for (s32 i = 0; i < s_enemyCount; i++) {
        if (s_enemies[i].who != entity) continue;
        Enemy *e = s_enemies[i].who;
        s16 type = s_enemies[i].type, own = s_enemies[i].own;
        s_enemies[i] = s_enemies[--s_enemyCount];
        /* One that jumps out of a hole is also gone in that way when it was only left behind; the other has been told. */
        if (!e->hit || type == REGROWING || (type == HOLE_MONKEY && ((HoleMonkey *)e)->fell)) return;
        Beaten(e, type, own);
        return;
    }
}
