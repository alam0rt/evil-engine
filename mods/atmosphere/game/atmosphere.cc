/*
 * The fall from space, see include/atmosphere.h. In YNT he is three quarters of his size, and his
 * own x, y and speed are those from before that: WorldX() and WorldY() are where he is. He hardly weighs anything at first and
 * turns over slowly, glows where the air begins, drops through the clouds and lands hard.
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
static u8 Here() { return own_stage_here() == FALL_LEVEL; }

extern "C" int fall_speed(int speed, int y) {
    if (!Here() || y >= AIR_CALM || speed < 0) return speed;
    if (y < AIR_BEGINS) {
        /* Drift at first, then meet the normal fall speed at the edge of the air. */
        s32 cap = 0x30000 + Between(y, 700, AIR_BEGINS) * 0x500;
        speed -= 0x3C00;
        return speed > cap ? cap : speed;
    }
    s32 fast = y < CLOUDS ? Between(y, AIR_BEGINS, AIR_BURNS) : 256 - Between(y, CLOUDS, AIR_CALM);
    return speed >= 0x80000 ? 0x80000 + fast * 0x480 : speed;   /* up to 9.4 pixels: the camera can do 10 */
}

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
    Flyby(u32 id, s16 z, s16 px, s16 py, s16 distance, s16 scale, s16 dx, s16 offset)
        : Entity(id, z, 0, 0, 0) {
        image = id;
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
        ctx->visible = sy < 460;
        if (!ctx->visible) return;
        /* The opening camera leaves about a quarter of the view behind him.
         * Wrap offscreen so steering to either wall still reveals close scenery. */
        s32 travel = g->camX - (FALL_WIDTH * 8 - 80);
        s32 sx = across + delta * drift / 256 - travel * depth / 256;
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

static void Space(GameState *g) {
    /* Leave the first view clear. The formations cross at separate heights,
     * with a quiet stretch after the bombers before re-entry. */
    if (fall_has_mines) {
        g->Add(new Flyby(SPR_MINE, 710, 48, 1350, 190, 192, 37, 1));
        g->Add(new Flyby(SPR_MINE, 430, 235, 2590, 158, 165, 26, 2));
    }
    if (fall_has_skulls) {
        for (int i = 0; i < 4; i++)
            g->Add(new Flyby(SPR_SKULL_NORM_FLY_2, 510, 180, 720, 104, 132, -42, i));
    }
    if (fall_has_bombers) {
        for (int i = 0; i < 2; i++)
            g->Add(new Flyby(SPR_SKULL_DRIVEY_RUN_BOMBER, 570, 124 + i * 70,
                             3210 + i * 40, 128, 186, -156, i * 3));
    }
    if (fall_has_birds) {
        static const struct { s16 height, x, depth, scale, drift, count; } flights[] = {
            { CLOUDS - 320, 130, 104, 136, -129, 5 },
            { CLOUDS + 870, 180, 171, 204, 180, 3 }
        };
        for (const auto &f : flights) {
            for (int i = 0; i < f.count; i++) {
                int rank = (i + 1) / 2, wing = i & 1 ? -rank : rank;
                int px = f.x - (f.drift > 0 ? 1 : -1) * rank * f.scale / 7 + wing * 33 * f.drift / 256;
                g->Add(new Flyby(SPR_SMALL_BIRD_FLY_01, 740, px, f.height + wing * 33,
                                 f.depth, f.scale, f.drift, i * 3 + f.count));
            }
        }
    }
    if (fall_has_projector) {
        static const struct { s16 x, height, depth, scale, drift; } signs[] = {
            { 266, 310, 374, 232, -52 },
            { 208, 1900, 118, 176, -22 },
            { 40, 2810, 360, 222, 57 }
        };
        for (const auto &s : signs) {
            g->Add(new Flyby(FALL_SHUTTLE, s.depth > 256 ? 1200 : 460, s.x, s.height, s.depth, s.scale, s.drift, Flyby::Projection));
            g->Add(new Flyby(SPR_ELECTRO_BEAM_LARGE, s.depth > 256 ? 1190 : 450, s.x, s.height, s.depth, s.scale, s.drift, Flyby::Projection));
        }
    }
    for (int i = 0; i < 5; i++) {
        static const u32 pieces[] = { SPR_SHUTTLE_EXPLODE_PIECE_01, SPR_SHUTTLE_EXPLODE_PIECE_04, SPR_SHUTTLE_EXPLODE_PIECE_02 };
        int close = i % 3 != 1;
        int px = (i & 1 ? 290 : 24) + i * 23 % 57 - 28;
        g->Add(new Flyby(pieces[i % 3], close ? 1220 : 380, px, 480 + i * 790,
                         close ? 335 + i * 13 : 140, close ? 256 : 156, i & 1 ? -47 : 53, Flyby::Debris));
    }
}

struct Trip : EntityBase {
    s32 speed, lastY; u8 landed, hurry;
    Trip() : EntityBase(1) {
        speed = lastY = 0;
        landed = hurry = 0;
        mask = 0;
        SetTick((TickFn)&Trip::Tick);
    }
    void Tick();
};
void Trip::Tick() {
    GameState *g = g_pGameState;
    Player *who = (Player *)g->player;
    if (!who) return;
    if (!landed && who->SpriteId() == SPR_KLAY_FALL) {
        who->SetSprite(FALL_SUIT, 1);
        who->SetLoopByCue(CUE_LOOP_START);
    }
    s32 x = who->WorldX(), y = who->WorldY(), heat = Heat(y);
    speed = y - lastY;
    g_fall.steps++;
    g_fall.space = 1 - Between(y, AIR_BEGINS, AIR_THICK) / 256.0f;
    g_fall.heat = heat / 256.0f;
    g_fall.wind = speed > 3 && speed < 40 ? Between(y, AIR_BEGINS, AIR_THICK) / 256.0f * speed / 9.5f : 0;
    if (!landed) g->camLow = y < FALL_HEIGHT * 16 - 500;         /* one looks where he is going */
    if (y < AIR_CALM && !landed) {
        /* Three times over, and upright when the air takes hold of him. */
        who->SetRotation(y < AIR_BEGINS ? (y * 3 * 1024 / AIR_BEGINS * 4) & 0xFFC : 0);
        if (lastY < AIR_BURNS && y >= AIR_BURNS) PlaySoundEffect(FX_KLAY_DIE_FALL, 0xA0, 0);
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
    Space(g);
    if (fall_has_fire) g->Add(new Flame);
    g->AddTicking(new Trip);
}
