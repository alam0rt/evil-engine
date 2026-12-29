/*
 * The fall from space, see include/atmosphere.h. In YNT he is three quarters of his size, and his
 * own x, y and speed are those from before that: WorldX() and WorldY() are where he is. He hardly weighs anything at first,
 * glows where the air begins, drops through the clouds and lands hard.
 *
 * @symbol _vt.5Flyby D_80010BA8
 * @symbol _vt.5Flame D_80010BA8
 * @symbol _vt.10EntityBase EntityBase_vtable
 * @symbol _vt.4Trip EntityBase_vtable
 */
#include "game.hh"
#include "cues.hh"
#include "audio.hh"
#include "gpu.hh"
#include "player.hh"
#include "asset_names.hh"
#include "atmosphere.h"
#include "lights.hh"

extern "C" { volatile Fall g_fall; }

/* 0 at a, 256 at b, in a straight line. */
static s32 Between(s32 v, s32 a, s32 b) { return v <= a ? 0 : v >= b ? 256 : (v - a) * 256 / (b - a); }
static s32 Heat(s32 y) { return y < AIR_BURNS ? Between(y, AIR_BEGINS, AIR_BURNS) : 256 - Between(y, AIR_BURNS, AIR_THICK); }

/* Turn the fire shot from HEAD downwards, anchored at its burning tip. */
struct Flame : Entity {
    Flame() : Entity(SPR_PROJECTILE_FIRE_SHOT_1, 940, 0, 0, 0) {
        mask = 0;
        drawAlways = 1;
        ctx->visible = 0;
        ctx->SetBlend(1);
        ctx->SetSeeThrough(1);
        SetRotation(0xC00);
        ctx->SetColour(128, 128, 128);
        SetLoops(1);
        SetTick((TickFn)&Flame::Tick);
        SetEvent((EventFn)&Placed::Ignore);
    }
    void Tick() {
        Entity *who = g_pGameState->player;
        s32 heat = who ? Heat(who->WorldY()) : 0;
        ctx->visible = heat > 0;
        if (!heat) return;
        SetBaseScale(heat * 256);
        x = who->WorldX();
        y = who->WorldY() - 19;
        Update();
    }
};

/* Positions are relative to the view at a particular camera height. Depth and
 * scale are in 256ths. Keep sprites at or below native size (256)
 * and use faster motion for close passes. */
struct Flyby : Entity {
    enum { Debris = -1, Projection = -2 };
    s16 across, altitude, depth, drift, phase;
    u32 image;
    u8 lit, begun;
    s32 flown;                              /* to the side since then, in 256ths of a pixel */
    Flyby(u32 id, s16 z, s16 px, s16 py, s16 distance, s16 scale, s16 dx, s16 offset)
        : Entity(id, z, 0, 0, 0) {
        image = id;
        lit = begun = 0;
        flown = 0;
        across = px;
        altitude = py;
        depth = distance;
        drift = dx;
        phase = offset;
        mask = 0;
        drawAlways = 1;
        ctx->visible = 0;
        SetBaseScale(scale * 256);
        SetLoops(1);
        SetTick((TickFn)&Flyby::Tick);
        SetEvent((EventFn)&Placed::Ignore);
        if (id == SPR_SKULL_NORM_FLY_2 || id == SPR_SKULL_DRIVEY_RUN_BOMBER) {
            SetFrame(offset % (id == SPR_SKULL_NORM_FLY_2 ? 6 : 16));
            SetFlipX(dx > 0);
            ctx->SetColour(99, 99, 99);
        } else if (id == SPR_SMALL_BIRD_FLY_01) {
            SetFlipX(dx > 0);
            SetFrame(offset & 7);
            ctx->SetColour(128, 128, 128);
        } else if (id == FALL_SHUTTLE || id == SPR_ELECTRO_BEAM_LARGE) {
            ctx->SetBlend(1);
            ctx->SetSeeThrough(1);
            if (distance > 256) ctx->SetColour(110, 72, 108);
            else ctx->SetColour(76, 140, 185);
        } else {
            ctx->SetColour(84, 88, 108);
        }
    }
    void Tick() {
        GameState *g = g_pGameState;
        s32 delta = g->camY - altitude;
        s32 sy = 120 - delta * depth / 256;
        if (sy < -220) {
            g->Send(EV_REMOVE, 0, this);
            return;
        }
        if (phase == Projection && image == FALL_SHUTTLE) {      /* it is switched on, and off again */
            u8 seen = sy < 215 && sy > 10;
            if (seen != lit && g->player) PlaySoundEffect(seen ? FX_SHUTTLE_HOLOGRAM_ON : FX_SHUTTLE_HOLOGRAM_OFF, 0xA0, 0);
            lit = seen;
        }
        ctx->visible = sy < 460;
        if (!ctx->visible) return;
        /* The opening camera leaves about a quarter of the view behind him.
         * Wrap offscreen so steering to either wall still reveals close scenery. */
        s32 travel = g->camX - (FALL_WIDTH * 8 - 80);
        /* To the side it goes by itself, and not with the camera: that goes up and down when he jumps. */
        if (!begun) {
            begun = 1;
            flown = delta * drift;
        }
        flown += drift * (phase < 0 ? 3 : 6);
        if (flown > 640 * 256) flown -= 640 * 256;
        if (flown < -640 * 256) flown += 640 * 256;
        s32 sx = across + flown / 256 - travel * depth / 256;
        while (sx < -160) sx += 640;
        while (sx > 480) sx -= 640;
        x = g->camX + sx;
        y = g->camY + sy;
        if (image == SPR_SKULL_NORM_FLY_2) {
            /* Each flyer follows the same looping dive a few beats later. */
            s32 angle = (g->frame * 24 - phase * 300) & 4095;
            s32 side = drift > 0 ? 1 : -1;
            x += side * csin(angle) * 82 / 4096;
            y += ccos(angle) * 46 / 4096;
            u8 right = (side * ccos(angle)) > 0;
            if (right != FlipX()) SetFlipX(right);
        } else if (image == SPR_SKULL_DRIVEY_RUN_BOMBER) {
            y += csin((g->frame * 32 - phase * 190) & 4095) * 16 / 4096;
        } else if (image == SPR_MINE) {
            s32 angle = (g->frame * 19 + phase * 997) & 4095;
            x += csin(angle) * 12 / 4096;
            y += ccos(angle) * 7 / 4096;
        } else if (phase >= 0) {
            s32 wave = Swing(g->frame + phase * 9, 64);
            y += (wave - 128) / 20;
        } else if (phase == Debris) {
            SetRotation((g->frame * 9 + altitude) & 0xFFC);
        } else if (depth > 256 && g->player) {
            /* Let the player show through a close projection. */
            s32 dx = x - g->player->WorldX();
            s32 level = 52 + Between(dx < 0 ? -dx : dx, 28, 100) * 204 / 256;
            ctx->SetColour(Dim(110, level), Dim(72, level), Dim(108, level));
        }
        Update();
    }
};

/* Scenery only. What he can touch is in the map, and in fall_things.cc. */
struct Flight { s16 height, x, depth, scale, drift, count; };
struct Sign { s16 x, height, depth, scale, drift; };
static void Space(GameState *g) {
    static const Flight flights[3] = {
        { CLOUDS - 320, 130, 104, 136, -129, 5 }, { CLOUDS + 870, 180, 171, 204, 180, 3 }, { AIR_CALM - 500, 200, 104, 136, -129, 5 }
    };
    static const Sign signs[3] = { { 266, 310, 374, 232, -52 }, { 208, 1900, 118, 176, -22 }, { 40, 2810, 360, 222, 57 } };
    static const u32 pieces[3] = { SPR_SHUTTLE_EXPLODE_PIECE_01, SPR_SHUTTLE_EXPLODE_PIECE_04, SPR_SHUTTLE_EXPLODE_PIECE_02 };
    s32 i, k;
    if (fall_has_skulls) for (i = 0; i < 4; i++) g->Add(new Flyby(SPR_SKULL_NORM_FLY_2, 510, 180, CLOUDS - 900, 104, 132, -42, i));
    if (fall_has_birds) for (k = 0; k < 3; k++) {
        const Flight *f = &flights[k];
        for (i = 0; i < f->count; i++) {
            s32 rank = (i + 1) / 2, wing = i & 1 ? -rank : rank;
            s32 px = f->x - (f->drift > 0 ? 1 : -1) * rank * f->scale / 7 + wing * 33 * f->drift / 256;
            g->Add(new Flyby(SPR_SMALL_BIRD_FLY_01, 740, px, f->height + wing * 33, f->depth, f->scale, f->drift, i * 3 + f->count));
        }
    }
    if (fall_has_projector) for (k = 0; k < 3; k++) {
        const Sign *s = &signs[k];
        g->Add(new Flyby(FALL_SHUTTLE, s->depth > 256 ? 1200 : 460, s->x, s->height, s->depth, s->scale, s->drift, Flyby::Projection));
        g->Add(new Flyby(SPR_ELECTRO_BEAM_LARGE, s->depth > 256 ? 1190 : 450, s->x, s->height, s->depth, s->scale, s->drift, Flyby::Projection));
    }
    for (i = 0; i < 5; i++)
        g->Add(new Flyby(pieces[i % 3], 380, (i & 1 ? 290 : 24) + i * 23 % 57 - 28, 480 + i * 790, 140, 156, i & 1 ? -47 : 53, Flyby::Debris));
}

struct Trip : EntityBase {
    s32 speed, lastY, voice; u8 begun, landed, hurry;
    Trip() : EntityBase(1) {
        speed = lastY = 0;
        voice = -1;
        begun = landed = hurry = 0;
        mask = 0;
        SetTick((TickFn)&Trip::Tick);
    }
    void Tick();
};
void Trip::Tick() {
    GameState *g = g_pGameState;
    Player *who = (Player *)g->player;
    if (!who) return;
    s32 x = who->WorldX(), y = who->WorldY(), heat = Heat(y);
    /* From a checkpoint he starts further down, and has not fallen there. */
    if (!begun) {
        begun = 1;
        lastY = y;
        landed = y > AIR_CALM;
    }
    speed = y - lastY;
    g_fall.steps++;
    g_fall.space = 256 - Between(y, AIR_BEGINS, AIR_THICK);
    g_fall.heat = heat;
    g_fall.wind = speed > 2 && speed < 40 ? Between(y, AIR_BEGINS, AIR_THICK) * speed / 7 : 0;
    if (!landed) g->camLow = y < FALL_HEIGHT * 16 - 500;         /* one looks where he is going */
    if (!who->dying) fall_step(y);
    int buttons = fall_pilot(x, y, speed == 0);
    if (buttons >= 0) {
        who->pInput->pressed = buttons & ~who->pInput->held;
        who->pInput->held = buttons;
    }
    /* His scream ends with him. */
    if (who->dying && voice >= 0) {
        if (fall_plays(voice, FX_KLAY_DIE_FALL)) StopSPUVoice(voice);
        voice = -1;
    }
    if (y < AIR_CALM && !landed) {
        if (!who->dying && lastY < AIR_BURNS && y >= AIR_BURNS) voice = PlaySoundEffect(FX_KLAY_DIE_FALL, 0xA0, 0);
        if (heat > 150 && g->shake < 2) g->shake = 4;
    }
    lastY = y;
    if (speed > 4) hurry = 6;
    else if (hurry) hurry--;
    if (!landed && y > AIR_CALM && hurry && speed <= 0) {
        landed = 1;
        PlaySoundEffect(FX_KLAY_HIT_HEAD, 0xA0, 0);
        who->SetState((TickFn)&Player::Stunned);
        g->shake = 29;
        if (HasRoom()) {
            AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_SHOCK, x, y - 4, ONE, 0x8000, 0x38000, 30, 0, 940), 90, 120, 140);
            AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_GLOW, x, y - 8, ONE, 0x60000, 0x10000, 18, 0, 1100), 90, 110, 110);
        }
    }
}

extern "C" void fall_begun() {
    GameState *g = g_pGameState;
    fall_cues();
    Space(g);
    if (fall_has_fire) g->Add(new Flame);
    g->AddTicking(new Trip);
    fall_air();
}
