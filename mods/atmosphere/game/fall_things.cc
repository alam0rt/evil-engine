/*
 * What makes FREE FALL a game: how he falls and steers, and what comes at him. See include/atmosphere.h.
 * What stands still (mines, flying skulls, moons) are things and tiles of the map like in any level. Here is
 * what has to come at the right moment. All of it starts at places of the map and never by chance.
 *
 * Also for the PlayStation: whole numbers only, and C++ as of 1996.
 *
 * @symbol _vt.9FallComet D_80010BA8
 * @symbol _vt.10FallBomber D_80010BA8
 * @symbol _vt.8FallBolt D_80010BA8
 */
#include "game.hh"
#include "cues.hh"
#include "audio.hh"
#include "pad.hh"
#include "player.hh"
#include "asset_names.hh"
#include "atmosphere.h"
#include "lights.hh"

/* 0 at a, 256 at b, in a straight line. */
static s32 Part(s32 v, s32 a, s32 b) { return v <= a ? 0 : v >= b ? 256 : (v - a) * 256 / (b - a); }

/* ---- how he falls ---------------------------------------------------------- */

static s32 wind;                            /* pixels, 16.16, in this step */
static u32 steered;                         /* the step in which he was in the air last */
static s32 aside, blown;                   /* how fast to the side, and how much of it is wind */

extern "C" int fall_speed(int speed, int y, int held) {
    if (own_stage_here() != FALL_LEVEL || y >= AIR_CALM) return speed;
    if (speed < 0) return y < AIR_BEGINS ? speed - 0x2400 : speed;      /* on a moon one jumps high */
    s32 cap;
    if (y < AIR_BEGINS) {
        cap = 0x38000 + Part(y, 700, AIR_BEGINS) * 0x240;
        speed -= 0x2C00;
    } else if (y < AIR_THICK) cap = 0x5C000 + Part(y, AIR_BEGINS, AIR_BURNS) * 0x340;
    else cap = 0x90000 - Part(y, AIR_THICK, CLOUDS) * 0x280;            /* the thicker the air, the slower */
    /* Up: arms and legs out. That needs air. Down: head first. */
    if (held & PADLup) cap -= (cap >> 8) * (Part(y, AIR_BEGINS - 800, AIR_THICK) * 90 / 256);
    else if (held & PADLdown) cap += 0x18000;
    if (cap > 0xA8000) cap = 0xA8000;       /* the camera can do 10 pixels; these are of his own, 3/4 of that */
    /* The original stops at 8. */
    if (speed >= 0x80000 && cap > 0x80000) return cap;
    if (speed > cap) return speed - 0xB000 > cap ? speed - 0xB000 : cap;      /* its weight is in there again */
    return speed;
}

extern "C" int fall_steer(int speed, int y, int held) {
    GameState *g = g_pGameState;
    if (own_stage_here() != FALL_LEVEL || y >= AIR_CALM) return speed;
    if (g->frame - steered > 1) { aside = speed; blown = 0; }          /* he has just left the ground */
    steered = g->frame;
    s32 air = Part(y, AIR_BEGINS, AIR_BURNS), most = 0x28000 + air * 0x240, grip = 0x2800 + air * 0x58, to = 0;
    if ((held & runButton) && most < 0x38000) most = 0x38000;
    if (held & PADLright) to = most;
    else if (held & PADLleft) to = -most;
    else grip = 0xC00 + air * 0x40;         /* nothing slows him in space */
    /* A wall, or something that threw him. */
    if (speed == 0 && (aside > 0x8000 || aside < -0x8000) && (g->player->x < 32 || Unscale(g->levelRight, g->player->scaleX) - g->player->x < 32)) aside = 0;
    aside -= blown;
    if (aside < to) { aside += grip; if (aside > to) aside = to; }
    else if (aside > to) { aside -= grip; if (aside < to) aside = to; }
    blown = wind;
    aside += blown;
    return aside;
}

/* ---- what comes at him ----------------------------------------------------- */

static u8 Near(s32 dx, s32 dy, s32 wide, s32 high) { return dx < wide && dx > -wide && dy < high && dy > -high; }
/* He is drawn upwards from his feet; this is his middle. */
static void Hurt(Entity *by, s16 x, s16 y, s32 wide, s32 high) {
    Entity *who = g_pGameState->player;
    if (who && Near(who->WorldX() - x, who->WorldY() - 22 - y, wide + 9, high + 16)) who->Send(EV_HURT, 1, by);
}

/* Crosses the whole map, a little upwards, with a tail of light. */
struct FallComet : Entity {
    s32 way, voice; s16 left;
    FallComet(s16 y, s32 to) : Entity(SPR_PROJECTILE_FIRE_SHOT_1, 945, to > 0 ? -60 : FALL_WIDTH * 16 + 60, y, 0) {
        way = to;
        left = (FALL_WIDTH * 16 + 120) / 6;
        mask = 0;
        drawAlways = 1;
        ctx->SetBlend(1);
        ctx->SetSeeThrough(1);
        ctx->SetColour(110, 128, 150);
        SetFlipX(to > 0);                   /* on the disc it flies to the left */
        SetBaseScale(0x18000);
        SetLoops(1);
        SetTick((TickFn)&FallComet::Tick);
        SetEvent((EventFn)&Placed::Ignore);
        voice = PlaySoundEffect(FX_OBJECT_FIREBALL, x - g_pGameState->camX, 0);
        PlaySoundEffect(FX_OBJECT_FIREBALL_SCREAM, to > 0 ? 0x20 : 0x120, 0);
    }
    void Tick() {
        x += way * 6;
        if (left & 1) y--;
        Update();
        if (fall_plays(voice, FX_OBJECT_FIREBALL)) fall_loud(voice, 256, x - g_pGameState->camX);
        if (!(left & 3) && HasRoom())
            AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_GLOW, x - way * 14, y, ONE, 0xA000, 0x2000, 22, 1, 930), 60, 100, 160);
        Hurt(this, x, y, 15, 9);
        if (--left <= 0) g_pGameState->Send(EV_REMOVE, 0, this);
    }
};

/* A skullmonkey on his bomb, straight across. One can bounce off him. */
struct FallBomber : Entity {
    s32 way, voice; s16 home, left; u8 gone;
    FallBomber(s16 y, s32 to) : Entity(SPR_SKULL_DRIVEY_RUN_BOMBER, 944, to > 0 ? -50 : FALL_WIDTH * 16 + 50, y, 0) {
        way = to;
        home = y;
        voice = PlaySoundEffect(FX_SKULL_BOMBER_FLY, x - g_pGameState->camX, 0);
        left = (FALL_WIDTH * 16 + 100) / 4;
        gone = 0;
        mask = 0;
        drawAlways = 1;
        SetFlipX(to > 0);
        SetBaseScale(0xC000);
        ctx->SetColour(128, 120, 116);
        SetLoops(1);
        SetTick((TickFn)&FallBomber::Tick);
        SetEvent((EventFn)&FallBomber::OnEvent);
    }
    ~FallBomber() { Quiet(); }
    void Quiet() {
        if (fall_plays(voice, FX_SKULL_BOMBER_FLY)) StopSPUVoice(voice);
        voice = -1;
    }
    s32 OnEvent(u16 ev, s32, Entity *) {
        if (ev == EV_STOMPED) gone = 1;
        return 0;
    }
    void Tick() {
        GameState *g = g_pGameState;
        x += way * 4;
        y = home + csin((left * 48) & 4095) * 14 / 4096;
        Update();
        Entity *who = g->player;
        /* Louder the nearer he is to it. */
        if (fall_plays(voice, FX_SKULL_BOMBER_FLY)) {
            s32 far = y - g->camY - 120;
            if (far < 0) far = -far;
            fall_loud(voice, 220 - Part(far, 60, 420) * 200 / 256, x - g->camX);
        }
        /* As with other skulls: harm 0, so his feet on its back are a stomp. */
        if (who && Near(who->WorldX() - x, who->WorldY() - 14 - y, 30, 26)) who->Send(EV_HURT, 0, this);
        if (gone) {
            Quiet();
            PlaySoundEffect(FX_EXPLODE_NORMAL, x - g->camX, 0);
            PlaySoundEffect(FX_SKULL_SCREAM_01, x - g->camX, 0);
            Point at;
            at.x = x;
            at.y = y;
            Particle *burst = new Particle(SPR_FX_EXPLODE_NORMAL, at, 0, 0xC000, 0x3D4, 0);
            burst->SetXform(0);
            burst->SetYform(0);
            burst->ctx->SetBlend(1);
            g->Add(burst);
        }
        if (gone || --left <= 0) g->Send(EV_REMOVE, 0, this);
    }
};

/* Lightning: a glow marks the column he is in, and stays there. Then it strikes. */
enum { BOLT_WARNS = 38, BOLT_STRIKES = 9, BOLT_ROLLS = 70 };
struct FallBolt : Entity {
    s16 age, column; s32 voice;
    FallBolt(s16 px) : Entity(SPR_FX_UNIVERSE_ENEMA_GLOW, 943, px, 0, 0) {
        age = 0;
        column = px;
        voice = -1;
        mask = 0;
        drawAlways = 1;
        ctx->SetBlend(1);
        ctx->SetSeeThrough(1);
        SetLoops(1);
        SetTick((TickFn)&FallBolt::Tick);
        SetEvent((EventFn)&Placed::Ignore);
    }
    /* So wide and high on the screen, from its middle. */
    void Stretch(s32 wide, s32 high) {
        s32 w = ctx->width ? ctx->width : 1, h = ctx->height ? ctx->height : 1;
        SetBaseScaleX((wide << 16) / w);
        SetBaseScaleY((high << 16) / h);
        x = column - (box.l + w / 2) * wide / w;
        y = g_pGameState->camY + 120 - (box.t + h / 2) * high / h;
    }
    ~FallBolt() { if (fall_plays(voice, FX_AMBIENT_LIGHTNING)) StopSPUVoice(voice); }
    void Tick() {
        GameState *g = g_pGameState;
        age++;
        /* The thunder rolls on for a while. The sound itself has no end. */
        if (age >= BOLT_WARNS + BOLT_STRIKES) {
            s32 rest = BOLT_ROLLS - (age - BOLT_WARNS - BOLT_STRIKES);
            ctx->visible = 0;
            if (fall_plays(voice, FX_AMBIENT_LIGHTNING)) fall_loud(voice, rest * 256 / BOLT_ROLLS, column - g->camX);
            if (rest <= 0) g->Send(EV_REMOVE, 0, this);
            return;
        }
        Update();
        if (age <= BOLT_WARNS) {
            if (age % 12 == 1) PlaySoundEffect(FX_OBJECT_MONKEY_SPARK, column - g->camX, 0);
            s32 up = age * 256 / BOLT_WARNS, light = (age & 4 ? 70 : 26) + up / 4;
            ctx->SetColour(light, light, light + 40);
            Stretch(18 + up * 14 / 256, 420);
        } else {
            if (age == BOLT_WARNS + 1) {
                g->shake = 10;
                ctx->SetColour(255, 255, 255);
                PlaySoundEffect(FX_KLAY_DIE_EXPLODE, 0xA0, 0);
                voice = PlaySoundEffect(FX_AMBIENT_LIGHTNING, column - g->camX, 0);
                if (HasRoom()) {
                    AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_GLOW, column, g->camY + 60, ONE, 0x40000, 0x10000, 16, 1, 930), 120, 120, 200);
                    AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_GLOW, column, g->camY + 190, ONE, 0x40000, 0x10000, 16, 1, 930), 120, 120, 200);
                }
            }
            Stretch(age & 2 ? 70 : 44, 700);
            if (g->player) Hurt(this, column, g->player->WorldY() - 22, 12, 100);
        }
    }
};

/* ---- when ------------------------------------------------------------------- */

struct FallCue { s16 x, y; s16 what; u8 done; };
static FallCue cues[FALL_CUES];
static s32 cueCount;
static u8 fresh;
static s32 lastY, pace;                     /* how fast he falls on the screen, in 16ths of a pixel */

/* How far above it he is when it sets out. What crosses the map is in its middle when he has still 100
 * pixels to go, or 160 to a bomber, which is slower: it passes in front of him if he keeps his line, and meets him if he dives. */
static s32 Ahead(s32 what) {
    if (what == FALL_LIGHTNING) return 0;
    if (what == FALL_COMET_RIGHT || what == FALL_COMET_LEFT) return 100 + (pace * 63 >> 4);
    return 160 + (pace * 92 >> 4);
}

extern "C" void fall_cues() {
    cueCount = 0;
    fresh = 1;
    wind = aside = blown = 0;
    steered = 0;
    for (DefNode *n = g_pGameState->defs; n && cueCount < FALL_CUES; n = n->next) {
        SpawnDef *d = n->item;
        if (d->group < FALL_COMET_RIGHT || d->group >= FALL_LAST) continue;
        FallCue *c = &cues[cueCount++];
        c->x = d->x;
        c->y = d->y;
        c->what = d->group;
        c->done = 0;
    }
}

extern "C" void fall_step(int y) {
    GameState *g = g_pGameState;
    s32 blows = 0, now = (y - lastY) * 16;
    lastY = y;
    if (now < 40) now = 40;
    if (now > 160) now = 160;
    if (fresh) pace = 70;
    else pace += (now - pace) / 8;
    for (s32 i = 0; i < cueCount; i++) {
        FallCue *c = &cues[i];
        if (c->what == FALL_WIND_RIGHT || c->what == FALL_WIND_LEFT) {
            /* Rises and falls over its height. */
            if (y > c->y && y < c->y + FALL_GUST) {
                s32 in = Part(y, c->y, c->y + 160) * (256 - Part(y, c->y + FALL_GUST - 160, c->y + FALL_GUST)) >> 8;
                blows = (c->what == FALL_WIND_RIGHT ? 0x140 : -0x140) * in;
            }
            continue;
        }
        if (c->done || y < c->y - Ahead(c->what)) continue;
        c->done = 1;
        if (fresh && y > c->y - 100) continue;          /* he began below it: a checkpoint */
        switch (c->what) {
        case FALL_COMET_RIGHT: if (fall_has_fire) g->Add(new FallComet(c->y, 1)); break;
        case FALL_COMET_LEFT: if (fall_has_fire) g->Add(new FallComet(c->y, -1)); break;
        case FALL_BOMBER_RIGHT: if (fall_has_bombers) g->Add(new FallBomber(c->y, 1)); break;
        case FALL_BOMBER_LEFT: if (fall_has_bombers) g->Add(new FallBomber(c->y, -1)); break;
        case FALL_LIGHTNING: g->Add(new FallBolt(g->player->WorldX())); break;
        }
    }
    wind = blows;
    fresh = 0;
}
