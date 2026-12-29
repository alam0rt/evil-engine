/*
 * What one hears on the way down in FREE FALL, and the light in its air. See include/atmosphere.h.
 * Every sound is one of the disc's; pc/atmosphere_stage.c and tools/psx_disc.py put them into the map.
 *
 * The light is that of Soar Head's mist (mods/vapour): caustics. Here they are in all of the air, and their colour
 * goes by the height. On the PlayStation too.
 *
 * @symbol _vt.10EntityBase EntityBase_vtable
 * @symbol _vt.7FallBed EntityBase_vtable
 */
#include "game.hh"
#include "sound.hh"
#include "player.hh"
#include "asset_names.hh"
#include "atmosphere.h"
#if __has_include("vapour.h")               /* a build may be without that mod */
#include "vapour.h"
#define HAS_VAPOUR
#endif

/* 0 at a, 256 at b, in a straight line. */
static s32 Along(s32 v, s32 a, s32 b) { return v <= a ? 0 : v >= b ? 256 : (v - a) * 256 / (b - a); }

/* ---- the light ---------------------------------------------------------------- */

#ifdef HAS_VAPOUR
struct Glow { s16 y; u8 r, g, b; };
static const Glow glows[] = {
    { 0, 20, 11, 36 }, { 2000, 9, 20, 38 }, { 3700, 7, 16, 28 },      /* dust between the stars */
    { AIR_BURNS, 52, 18, 6 }, { 6800, 20, 8, 6 },                    /* he burns */
    { 7000, 0, 0, 0 },                                                  /* unseen, it goes in front of the clouds here */
    { CLOUDS - 500, 26, 31, 44 }, { CLOUDS + 300, 36, 28, 30 },         /* the clouds, and the evening below them */
    { STRUCTURE_ENDS - 600, 16, 16, 15 }, { AIR_CALM + 400, 0, 0, 0 }
};
enum { GLOWS = sizeof(glows) / sizeof(glows[0]), BEHIND_MOONS = 85, BEFORE_CLOUDS = 270 };

/* It is very far away: it hardly moves, however fast he falls, and he does not stir it. */
enum { PACE = 15 };
static VapourPlace air;

static void Light(s32 y) {
    s32 i = 1;
    while (i < GLOWS - 1 && y > glows[i].y) i++;
    const Glow *a = &glows[i - 1], *b = &glows[i];
    s32 part = Along(y, a->y, b->y);
    air.r = a->r + (b->r - a->r) * part / 256;
    air.g = a->g + (b->g - a->g) * part / 256;
    air.b = a->b + (b->b - a->b) * part / 256;
    air.depth = y < 7000 ? BEHIND_MOONS : BEFORE_CLOUDS;
}
extern "C" const VapourPlace *vapour_guest(int level, int stage) {
    if (own_stage_here() != FALL_LEVEL) return 0;
    air.level = level;
    air.stage = stage;
    air.pace = PACE;
    air.stir = -1;
    Light(0);
    return &air;
}
#else
static void Light(s32) { }
#endif

/* ---- the sounds ------------------------------------------------------------------ */

/* Sounds without an end: from where to where, in pixels, each fading in and out; how loud, to 256. Those that
 * are `rushing` go by how fast he falls. */
struct Bed { u32 id; s16 from, full, less, end, loud; u8 rushing; };
static const Bed beds[] = {
    { FX_AMBIENT_GLOBE, -400, 0, 3000, 4600, 256, 0 },
    { FX_AMBIENT_TORCH, AIR_BEGINS, AIR_BURNS, 6400, AIR_THICK, 40, 0 },
    { FX_AMBIENT_THERMAL, 3600, AIR_BURNS, AIR_CALM, AIR_CALM + 500, 110, 1 },
    { FX_AMBIENT_RAINSTORM, 7300, 8200, 9300, 10200, 256, 0 },
    { FX_AMBIENT_WIND, 8900, 9800, 11200, 12700, 200, 0 },
    { FX_AMBIENT_GLOBE, AIR_CALM - 400, 12200, 30000, 30001, 256, 0 }
};
enum { BEDS = sizeof(beds) / sizeof(beds[0]) };

extern "C" void fall_loud(int voice, int loud, int pan) {
    if ((u32)voice >= 24) return;
    Volume v;
    v.Set(sounds[voiceSounds[voice]].volume * loud >> 8, pan);
    SpuSetVoiceVolume(voice, v.left, v.right);
}
/* Is this voice still playing that? Another sound may have it by now. */
extern "C" int fall_plays(int voice, unsigned id) {
    return (u32)voice < 24 && sounds[voiceSounds[voice]].id == id && SpuGetKeyStatus(1 << voice) == 1;      /* 2: it has come to its end */
}

struct FallBed : EntityBase {
    s8 voices[BEDS];
    s16 lastY, rush;
    FallBed() : EntityBase(1) {
        for (s32 i = 0; i < BEDS; i++) voices[i] = -1;
        lastY = rush = 0;
        mask = 0;
        SetTick((TickFn)&FallBed::Tick);
    }
    void Tick();
};
void FallBed::Tick() {
    Player *who = (Player *)g_pGameState->player;
    if (!who) return;
    s32 y = who->WorldY(), speed = y - lastY;
    lastY = y;
    if (speed < 0 || speed > 20) speed = 0;
    rush += (speed * 32 - rush) / 8;
    Light(y);
    /* Stone, as at the Gate. */
    if (y > CLOUDS && who->gameMode != 3) SetGameMode(who->gameMode = 3);
    for (s32 i = 0; i < BEDS; i++) {
        const Bed *b = &beds[i];
        s32 loud = Along(y, b->from, b->full) * (256 - Along(y, b->less, b->end)) >> 8;
        loud = loud * b->loud >> 8;
        if (b->rushing) loud = loud * (rush > 256 ? 256 : rush) >> 8;
        if (who->dying) loud >>= 1;
        if (!fall_plays(voices[i], b->id)) voices[i] = loud > 3 ? PlaySoundEffect(b->id, 0xA0, 0) : -1;
        if (voices[i] < 0) continue;
        if (loud <= 3) {
            StopSPUVoice(voices[i]);
            voices[i] = -1;
        } else fall_loud(voices[i], loud, 0xA0);
    }
}
extern "C" void fall_air() { g_pGameState->AddTicking(new FallBed); }
