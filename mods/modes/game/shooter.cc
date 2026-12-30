/*
 * The shooter: the picture moves up the canal by itself, and Klaymen in his sub flies in it, shoots, and is shot at.
 * See include/modes.h.
 *
 * Nothing here is by chance, and nothing takes memory while playing but the ships and what the original makes of them:
 * all bullets are in one pool. Whole numbers only, and C++ as of 1996.
 *
 * @symbol _vt.4Ship D_80010BA8
 * @symbol _vt.4Foe D_80010BA8
 * @symbol _vt.4Gift D_80010BA8
 * @symbol _vt.7Machine D_80010BA8
 * @symbol _vt.6Thrown D_80010BA8
 * @symbol _vt.7Bullets Bullets_vtable
 * @symbol _vt.8Particle D_80010BA8
 * @symbol _vt.5Light D_80010BA8
 * @symbol _vt.5Flash D_80010BA8
 * @symbol Draw__7Bullets Bullets_Draw
 * @symbol _vt.9ShieldBar ShieldBar_vtable
 * @symbol Draw__9ShieldBar ShieldBar_Draw
 */
#include "game.hh"
#include "vehicle.hh"
#include "asset_names.hh"
#include "enemy.hh"
#include "effects.hh"
#include "pad.hh"
#include "screen.hh"
#include "drawings.hh"
#include "lights.hh"
#include "modes.h"

extern "C" { s16 Sine(u8 a); s16 Cosine(u8 a); u8 VectorToAngle(s16 dx, s16 dy); int strcmp(const char *, const char *); }
extern u32 glideSprites[], glideHeadings[], kloggSprites[];
ShooterView g_shooter;

static u8 Shooter() { return !strcmp(own_play(), PLAY_SHOOTER); }
extern "C" int mode_thing(void *thing) {
    SpawnDef *def = (SpawnDef *)thing;
    if (def->layer != 3 || !Shooter()) return 0;
    if ((def->type < SHIP_AIMS || def->type > SHIP_LAST) && (def->type < GIFT_SHOTS || def->type > GIFT_LAST)) return 0;
    def->type += MODE_THINGS - PLAY_THING;
    return 1;
}

/* ---- bullets -------------------------------------------------------------- */

struct Shot { s32 x, y, vx, vy; u8 live, his, a; };    /* 16.16; his: 2 = a bird, that finds its own way, SPIKES = theirs, but larger; a = where it flies */
enum { SHOTS = 160, HIS = 48, SPIKES = 3 };                        /* so many of them only for him */
static Shot shots[SHOTS];
enum { BALL = 0xB8700CA1 };                             /* a clayball: round, and in every level */
static Entity *flame;
static Entity *models[4];                               /* what theirs, his, his birds and Klogg's look like; never shown themselves */

struct Bullets : Drawable {
    Bullets() : Drawable(1012) { visible = 0; }         /* above the ships */
    void Draw();
};
void Bullets::Draw() {
    GameState *g = g_pGameState;
    for (s32 his = 0; his < 4; his++) {
        if (!models[his] || !models[his]->ctx) continue;
        SpriteContext *c = models[his]->ctx;
        s16 w = c->width >> 1, h = c->height >> 1;
        c->visible = 1;
        c->shaded = 1;
        c->sx = c->sy = 0x10000;
        if (his == SPIKES) {
            if (g->frame & 4) c->SetColour(220, 220, 220);
            else c->SetColour(128, 110, 110);
        } else if (his == 2) c->SetColour(150, 130, 110);
        else if (his) c->SetColour(110, 170, 255);
        else {
            c->seeThrough = 0;                          /* they have to be seen on everything */
            /* They flash: what does not is clay, to be collected. */
            if (g->frame & 4) c->SetColour(255, 255, 255);
            else c->SetColour(255, 60, 160);
        }
        u8 mine = his && his != SPIKES;
        for (s32 i = mine ? 0 : HIS; i < (mine ? HIS : SHOTS); i++) {
            Shot *b = &shots[i];
            if (!b->live || b->his != his) continue;
            c->pivotX = (b->x >> 16) - g->camX;
            c->pivotY = (b->y >> 16) - g->camY;
            c->drawX = c->pivotX - w;
            c->drawY = c->pivotY - h;
            c->angle = !mine ? 0 : b->a ? b->a << 4 : 1; /* the pictures fly to the right */
            c->SpriteContext::Draw();
        }
        c->visible = 0;
    }
    if (flame && flame->ctx && g_shooter.shields > 0 && g->player->ctx->visible) {      /* behind him; longer when he goes up */
        SpriteContext *c = flame->ctx;
        s32 size = (g_shooter.rising ? 0xB000 : 0x7000) + (g->frame & 2) * 0x800;
        c->visible = 1;
        c->shaded = 1;
        c->seeThrough = 1;
        c->SetBlend(1);
        c->SetColour(150, 120, 100);
        c->sx = c->sy = size;
        c->pivotX = g->player->x - g->camX;
        c->pivotY = g->player->y - g->camY + 16 + (c->width * (size >> 8) >> 9);
        c->drawX = c->pivotX - (c->width * (size >> 8) >> 9);
        c->drawY = c->pivotY - (c->height * (size >> 8) >> 9);
        c->angle = 0x400;                               /* the picture flies to the left */
        c->SpriteContext::Draw();
        c->visible = 0;
    }
}
/* A light that goes out where something bursts: never larger than it is on the disc, or its pixels would be too. For more, more of them. */
static void Glare(s16 x, s16 y, u8 r, u8 g, u8 b, s32 more = 0) {
    if (HasRoom()) AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_BURST, x, y, ONE, ONE / 3, ONE, 14, 0, 1013), r, g, b);
    for (s32 i = 0; i < more && HasRoom(); i++) {
        s32 a = i * 256 / more, far = i & 1 ? 74 : 44;
        AddLight(new Flash(SPR_FX_UNIVERSE_ENEMA_BURST, x + (Cosine(a) * far >> 8), y + (Sine(a) * far >> 8), ONE, ONE / 3, ONE, 18, 2 + (i & 1) * 5, 1013), r, g, b);
    }
}
extern "C" {
void Bullets_Draw(void *);
void WarpedGrid_dtor(void *, int);
PsxVtableEntry Bullets_vtable[] = { { 0, 0, 0 }, { 0, 0, (void *)Bullets_Draw } };
}
static Bullets bullets;

/* ---- how many hits he has left --------------------------------------------- */

/* The bar of the bosses, Ynt's: a picture for each hit. The end with Ynt's sign is left out, and Klaymen is there. */
enum { SHIELDS = 5, BAR_SIGN = 30, BAR_X = 34, BAR_Y = 212 };   /* the last hit is the end */
static Entity *bar, *face, *bossBar;
/* A picture for each of five parts; the first is full. */
static void SetBar(Entity *e, s32 frame) {
    e->SetLastFrame(frame);
    e->SetFrame(frame);
    e->SetLoops(0);
}
struct ShieldBar : Drawable {
    ShieldBar() : Drawable(10000) { visible = 0; }      /* where the HUD is */
    void Draw();
};
void ShieldBar::Draw() {
    if (g_shooter.shields > 0 && bar && bar->ctx) {
        SpriteContext *c = bar->ctx;
        s16 w = c->width;
        u8 u = c->texU;
        c->visible = 1;
        c->texU = u + BAR_SIGN;
        c->width = w - BAR_SIGN;
        c->drawX = BAR_X - g_shooter.wider;
        c->drawY = BAR_Y + g_shooter.higher - (c->height >> 1);
        c->SpriteContext::Draw();
        c->texU = u;                                    /* it is loaded once for many steps */
        c->width = w;
        c->visible = 0;
    }
    if (g_shooter.boss > 0 && bossBar && bossBar->ctx) {
        SpriteContext *c = bossBar->ctx;
        c->visible = 1;
        c->drawX = SCREEN->w - 6 - c->width + g_shooter.wider;
        c->drawY = BAR_Y - (c->height >> 1) + g_shooter.higher;
        c->SpriteContext::Draw();
        c->visible = 0;
    }
    if (face && face->ctx) {
        SpriteContext *c = face->ctx;
        c->visible = 1;
        c->seeThrough = 0;
        c->drawX = BAR_X - g_shooter.wider - 8 - (c->width >> 1);
        c->drawY = BAR_Y + g_shooter.higher - (c->height >> 1);
        c->SpriteContext::Draw();
        c->visible = 0;
    }
}
extern "C" {
void ShieldBar_Draw(void *);
PsxVtableEntry ShieldBar_vtable[] = { { 0, 0, 0 }, { 0, 0, (void *)ShieldBar_Draw } };
}
static ShieldBar shieldBar;

static u8 stands;                                       /* the picture does: somebody is in its way */
static void Fire(s32 x, s32 y, s32 vx, s32 vy, u8 his, u8 a) {
    u8 mine = his && his != SPIKES;
    for (s32 i = mine ? 0 : HIS; i < (mine ? HIS : SHOTS); i++) {
        Shot *b = &shots[i];
        if (b->live) continue;
        b->x = x << 16; b->y = y << 16;
        b->vx = vx; b->vy = vy;
        b->live = 1;
        b->his = his;
        b->a = a;
        return;
    }
}
/* 256 is a full turn, 0 to the right, 64 down; speed in 1/256 pixels, on the picture. */
static void FireAt(s32 x, s32 y, u8 a, s32 speed, u8 kind = 0) { Fire(x, y, Cosine(a) * speed, Sine(a) * speed - (stands ? 0 : 0x10000), kind, a); }
/* n of them around a, that far from each other. */
static void Fan(s32 x, s32 y, u8 a, s32 n, s32 apart, s32 speed, u8 kind = 0) { for (s32 i = 0; i < n; i++) FireAt(x, y, a + (i * 2 - n + 1) * apart / 2, speed, kind); }
static void Ring(s32 x, s32 y, u8 a, s32 n, s32 speed, u8 kind = 0) { for (s32 i = 0; i < n; i++) FireAt(x, y, a + i * 256 / n, speed, kind); }

/* A bird turns to the nearest of them, as fast as it can. */
static void Steer(Shot *b) {
    GameState *g = g_pGameState;
    s32 best = 200 * 200, bx = b->x >> 16, by = b->y >> 16, tx = bx, ty = by - 100;
    for (SolidNode *n = g->solids; n; n = n->next) {
        Entity *e = n->item;
        if (!(e->mask & 4) || e->y < g->camY || e->y > g->camY + SCREEN->h) continue;
        s32 dx = e->x - bx, dy = e->y - by;
        if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; tx = e->x; ty = e->y; }
    }
    s8 turn = VectorToAngle(tx - bx, ty - by) - b->a;
    b->a += turn > 7 ? 7 : turn < -7 ? -7 : turn;
    b->vx = Cosine(b->a) * 0x500;
    b->vy = Sine(b->a) * 0x500;
}

static void MoveShots(Entity *ship, u8 safe) {
    GameState *g = g_pGameState;
    g_shooter.bullets = 0;
    for (s32 i = 0; i < SHOTS; i++) {
        Shot *b = &shots[i];
        if (!b->live) continue;
        if (b->his == 2) Steer(b);
        b->x += b->vx;
        b->y += b->vy;
        s16 x = b->x >> 16, y = b->y >> 16;
        if (x < g->camX - 24 || x > g->camX + SCREEN->w + 24 || y < g->camY - 12 || y > g->camY + SCREEN->h + 12 || (b->his != 2 && g->TileAt(x, y))) { b->live = 0; continue; }
        if (i < HIS) {
            /* All of its corner: a shot is wider than a point. */
            Point lo, hi;
            lo.x = x - 9; lo.y = y - 8;
            hi.x = x + 9; hi.y = y + 8;
            if (g->SendInBox(lo, hi, 4, EV_SHOT, 0, ship)) b->live = 0;
            continue;
        }
        g_shooter.bullets++;
        s32 dx = x - ship->x, dy = y - ship->y;
        s32 more = b->his == SPIKES ? 5 : 0;
        if (!safe && dx < 9 + more && dx > -9 - more && dy < 11 + more && dy > -11 - more) {        /* smaller than he looks */
            b->live = 0;
            ship->Send(EV_HURT, 0, ship);
        }
    }
}

/* ---- what does him good ---------------------------------------------------- */

static s32 power, fast, birds;                          /* how many shots at once, 1 .. 4; 0 .. 2 */
static void Take(s32 kind);
static u32 giftSprites[] = { SPR_OBJECT_BALL_SHOOT, SPR_PREFIX_GROW, SPR_PROJECTILE_PHOENIX_FLY, SPR_PREFIX_HAMSTER, SPR_PREFIX_UNIVERSE_ENEMA_1 };
/* It drifts down, a little slower than the picture, until he has it or it is out of the picture. */
struct Gift : Enemy {
    s32 kind, age;
    Gift(s32 k, s16 px, s16 py) : Enemy(giftSprites[k - GIFT_SHOTS], px, py) {
        kind = k;
        age = 0;
        harm = 2;
        mask = 0;
        SetTick((TickFn)&Gift::Tick);
        SetEvent((EventFn)&Placed::Ignore);
        SetLoops(1);
    }
    void Tick() {
        GameState *g = g_pGameState;
        Entity *who = g->player;
        s32 dx = who->x - x, dy = who->y - y;
        if (++age & 1) y += stands ? 1 : 0;
        ctx->shaded = 1;
        s32 glow = 128 + (Sine(age * 6) * 60 >> 8);
        ctx->SetColour(glow, glow, glow);
        g_shooter.giftX = -dx;
        g_shooter.giftY = -dy;
        Update();
        if (dx * dx + dy * dy < 30 * 30) Take(kind);
        else if (y < g->camY + SCREEN->h + 40) return;
        g_shooter.giftX = 999;
        Remove();
    }
};

/* ---- the others ----------------------------------------------------------- */

/* Shows the picture for that direction, as Glide::TurnSprite. a: 4096 is a full turn, 0 up, and so to the right. */
static void Head(Entity *e, u8 *had, s32 a) {
    u8 now = ((a + 0x80) >> 8) & 15;
    e->rotation = (s8)a;
    if (now == *had) return;
    *had = now;
    e->spriteId = glideHeadings[now];
    e->sprite.Load(e->spriteId);
    e->LoadFrame();
    e->changed = 1;
}

static s32 nearX = 999, nearY = 999;                    /* the nearest of them, for the pilot */
static s32 seen;                                        /* how many of them moved in this step */

/* What each of them looks like (0 = a sub, that turns), and how many hits it takes. */
struct FoeKind { u32 sprite; s16 life, wide; };
static FoeKind foeKinds[] = {
    { 0, 2, 26 }, { 0, 4, 26 }, { 0, 6, 26 }, { SPR_SKULL_NORM_FLY_2, 1, 24 }, { SPR_SKULL_ROBOT_HOVER, 10, 30 },
    { SPR_SKULL_DRIVEY_RUN_BOMBER, 5, 28 }, { SPR_MINE, 3, 26 },
};
static u32 foeSprites[SHIP_BOSS - SHIP_AIMS][2];
static u32 *SpritesOf(SpawnDef *s) {
    s32 i = s->type - MODE_THINGS + PLAY_THING - SHIP_AIMS;
    foeSprites[i][0] = foeKinds[i].sprite;
    return foeKinds[i].sprite ? foeSprites[i] : glideSprites;
}

struct Foe : Enemy {
    s16 homeX, homeY, along; u16 count; Point *points; s32 kind, life, age, vx, vy; u8 heading, hurt, turns;
    Foe(SpawnDef *s) : Enemy(s, SpritesOf(s)) {
        kind = s->type - MODE_THINGS + PLAY_THING;
        life = foeKinds[kind - SHIP_AIMS].life;
        turns = foeKinds[kind - SHIP_AIMS].sprite == 0;
        homeX = s->x;
        homeY = s->y;
        along = 0;
        age = 0;
        hurt = 0;
        heading = 8;
        count = 0;
        points = 0;
        vx = vy = 0;
        harm = 2;                           /* touching: Touch(), fairer than all of its picture */
        if (s->group) g_pGameState->SwitchMap(s->group, &points, &count);
        SetSprite(turns ? glideHeadings[8] : foeKinds[kind - SHIP_AIMS].sprite, 1);
        SetEvent((EventFn)&Foe::OnEvent);
        SetTick((TickFn)&Foe::Tick);
        SetRender(0);
        Colour();
    }
    void Colour() {
        ctx->shaded = 1;
        if (hurt) ctx->SetColour(255, 255, 255);
        else if (kind == SHIP_AIMS) ctx->SetColour(210, 80, 60);
        else if (kind == SHIP_FAN) ctx->SetColour(70, 200, 80);
        else if (kind == SHIP_RING) ctx->SetColour(190, 90, 220);
        else if (kind == SHIP_MINE) ctx->SetColour(age & 16 ? 220 : 160, 90, 80);
        else ctx->SetColour(128, 128, 128);
    }
    s32 OnEvent(u16 ev, s32 arg, Entity *from) {
        GameState *g = g_pGameState;
        if (ev != EV_SHOT) return Enemy::OnEvent(ev, arg, from);
        if (gone || hit) return 0;
        hurt = 4;
        life -= arg ? arg : 1;
        if (life > 0) return 1;
        hit = 1;
        g_shooter.beaten++;
        Glare(x, y, 130, 90, 50);
        if (kind == SHIP_MINE) Ring(x, y, age, 10, 0x180);
        if (g_shooter.beaten % 10 == 0) {
            /* Every tenth leaves something, one after the other, so that it does not depend on the map alone. */
            static u8 next[] = { GIFT_SHOTS, GIFT_MEND, GIFT_FAST, GIFT_BIRDS };
            g->Add(new Gift(next[g_shooter.beaten / 10 - 1 & 3], x, y));
        }
        return 1;
    }
    void Shoot() {
        GameState *g = g_pGameState;
        s32 t = age;
        u8 at = VectorToAngle(g->player->x - x, g->player->y - y);
        if (IsOffScreen() || y > g->camY + 190) return;                 /* never from beside or behind him */
        switch (kind) {
        case SHIP_AIMS: if (t % 60 == 30) FireAt(x, y, at, 0x220); break;
        case SHIP_FAN: if (t % 90 == 40) Fan(x, y, at, 5, 12, 0x1C0); break;
        case SHIP_RING: if (t % 80 == 40) Ring(x, y, t / 80 * 9, 14, 0x160); break;
        case SHIP_SPIRAL: if (t % 150 > 60 && t % 6 == 0) Ring(x, y, t * 2, 2, 0x180); break;
        case SHIP_BOMBER: if (t % 32 == 16) FireAt(x, y + 14, 64, 0x1E0); break;
        }
    }
    void Touch() {
        Entity *who = g_pGameState->player;
        s32 dx = who->x - x, dy = who->y - y, wide = foeKinds[kind - SHIP_AIMS].wide;
        if (dx * dx + dy * dy < nearX * nearX + nearY * nearY) { nearX = -dx; nearY = -dy; }
        if (dx * dx + dy * dy < wide * wide) who->Send(EV_HURT, 0, this);
    }
    void Fly() {
        GameState *g = g_pGameState;
        if (count > 1) {
            Point to;
            InterpolateTimedPathPosition(&along, &to, points, count, 8);
            x = homeX + to.x;
            y = homeY + to.y;
            return;
        }
        /* Without a way of its own: */
        switch (kind) {
        case SHIP_MINE: break;
        case SHIP_DIVES:                    /* it waits, takes aim once, and dives */
            if (age < 40) { y = homeY + (Sine(age * 6) * 6 >> 8) - age; break; }
            if (age == 40) {
                u8 at = VectorToAngle(g->player->x - x, g->player->y - y);
                vx = Cosine(at) * 0x300;
                vy = Sine(at) * 0x300;
            }
            homeX += vx >> 16;
            homeY += vy >> 16;
            x = homeX;
            y = homeY - 40;
            break;
        case SHIP_BOMBER:                   /* from side to side at the top of the picture, for a while */
            x = homeX + (Sine(age) * 100 >> 8);
            y = age < 500 ? g->camY + 40 : y + 1;
            SetFlipX((u8)(age + 64) > 127);
            break;
        default:                            /* it comes towards him, and sways */
            x = homeX + (Sine(age * 2) * 20 >> 8);
            y = homeY + age / 2;
        }
    }
    void Tick() {
        s16 wasX = x, wasY = y;
        age++;
        Fly();
        if (hurt) hurt--;
        Colour();
        if (turns) {
            s32 a = 0x800;
            if (kind == SHIP_AIMS) a = ((s32)VectorToAngle(g_pGameState->player->x - x, g_pGameState->player->y - y) << 4) + 0x400;
            else if (kind == SHIP_RING) a = age * 48;
            else if (count > 1 && (x != wasX || y != wasY)) a = ((s32)VectorToAngle(x - wasX, y - wasY) << 4) + 0x400;
            Head(this, &heading, a & 0xFFF);
        }
        Shoot();
        Touch();
        seen++;
        Enemy::Tick();
    }
};

/* ---- Klogg ---------------------------------------------------------------- */

/* He comes in his machine as often as he is in the map, with one life for all of that. Each time he has lost his share
 * he makes off, smoking, and the last time it is the end of the machine. While he is there the picture stands still. */
enum { SHARE = 40, MACHINE_SKULL = 50, MACHINE_GUNS = 72, GUN_APART = 48 };
static s32 klogg, kloggAll, meetings, met;

/* Thrown out of it. He will be back. */
struct Thrown : Enemy {
    s32 vx, vy, fx, fy;
    Thrown(s16 px, s16 py) : Enemy(SPR_BOSS_KLOGG_PIECE_01, px, py) {
        mask = 0;
        harm = 2;
        fx = px << 16;
        fy = py << 16;
        vx = 0x14000;
        vy = 0x18000;
        SetTick((TickFn)&Thrown::Tick);
        SetEvent((EventFn)&Placed::Ignore);
        SetLoops(1);
    }
    void Tick() {
        fx += vx;
        fy += vy;
        vy -= 0x1400;
        x = fx >> 16;
        y = fy >> 16;
        Update();
        if (y < g_pGameState->camY - 120) Remove();
    }
};

struct Machine : Enemy {
    enum { COMES, FIGHTS, FLEES, BREAKS };
    s32 age, state, above, rise, least, look, shown; s16 middle; u8 hurt;
    Machine(SpawnDef *s) : Enemy(s, kloggSprites) {
        GameState *g = g_pGameState;
        if (!met) {
            for (DefNode *n = g->defs; n; n = n->next) if (n->item->type == SHIP_BOSS + MODE_THINGS - PLAY_THING) meetings++;
            klogg = kloggAll = SHARE * (meetings < 2 ? 2 : meetings);
        }
        met++;
        least = met < meetings ? kloggAll * (meetings - met) / meetings : 0;
        age = rise = shown = 0;
        state = COMES;
        above = 150;
        hurt = 0;
        harm = 2;
        middle = g->camX + SCREEN->w / 2;
        look = SPR_KLOGG_IDLE_1;
        SetSprite(look, 1);
        SetTick((TickFn)&Machine::Tick);
        SetEvent((EventFn)&Machine::OnEvent);
        SetRender(0);
        stands = 1;
        ShowLife();
        Place();
    }
    void ShowLife() { if (klogg > 0) SetBar(bossBar, 4 - (klogg - 1) * 5 / kloggAll); }
    void Show(s32 sprite, s32 steps) {
        if (look != sprite) SetSprite(look = sprite, 1);
        shown = steps;
    }
    s32 Top() { return g_pGameState->camY - g_shooter.higher - above; }
    /* It hangs from the edge of the picture: that is where it was cut off on the disc. */
    void Place() {
        x = middle - box.l - (ctx->width >> 1);
        y = Top() - box.t;
    }
    void ClearAir() { for (s32 i = HIS; i < SHOTS; i++) shots[i].live = 0; }
    s32 OnEvent(u16 ev, s32 arg, Entity *from) {
        if (ev != EV_SHOT) return Enemy::OnEvent(ev, arg, from);
        if (state != FIGHTS) return state == COMES;     /* nothing gets through until he is there */
        hurt = 4;
        klogg -= arg ? arg : 1;
        if (klogg < least) klogg = least;
        ShowLife();
        if (klogg > least) return 1;
        mask = 0;
        age = 0;
        state = least ? FLEES : BREAKS;
        ClearAir();
        g_pGameState->Shake();
        Show(least ? SPR_KLOGG_HIT : SPR_KLOGG_DIE, 0);
        return 1;
    }
    void Smoke(s32 every) {
        if (age % every) return;
        s32 n = age / every;
        s16 px = middle + (Cosine(n * 97) * 70 >> 8), py = Top() + 50 + (Sine(n * 97) * 34 >> 8);
        Explode(px - x, py - y);
        Glare(px, py, 130, 80, 40);
    }
    void Shoot() {
        Entity *who = g_pGameState->player;
        s32 t = age, part = 3 - (klogg * 3 + kloggAll - 1) / kloggAll, side = t / 45 & 1 ? 1 : -1, top = Top();
        s16 gx = middle + side * GUN_APART, gy = top + MACHINE_GUNS;
        u8 at = VectorToAngle(who->x - gx, who->y - gy), him = VectorToAngle(who->x - middle, who->y - top - MACHINE_SKULL);
        u8 shot = 0;
        if (part <= 0) {                                /* one gun after the other */
            if (t % 45 == 0) { Fan(gx, gy, at, 3, 16, 0x220); shot = 1; }
            if (t % 180 == 100) FireAt(middle, top + 90, him, 0x1A0, SPIKES);
        } else if (part == 1) {                         /* both guns down, and skulls between */
            if (t % 60 < 20 && t % 5 == 0) {
                FireAt(middle - GUN_APART, gy, 64 + (Sine(t * 2) * 20 >> 8), 0x240);
                FireAt(middle + GUN_APART, gy, 64 - (Sine(t * 2) * 20 >> 8), 0x240);
                shot = 1;
            }
            if (t % 90 == 45) Fan(middle, top + 90, him, 3, 26, 0x1A0, SPIKES);
        } else {                                        /* he has had enough */
            if (t % 8 == 0) { Ring(gx, gy, t * 3, 3, 0x190); shot = 1; }
            if (t % 110 == 60) Ring(middle, top + MACHINE_SKULL, t, 9, 0x180, SPIKES);
            Smoke(40);
        }
        if (shot) Show(SPR_KLOGG_SHOOT, 14);
    }
    void Tick() {
        GameState *g = g_pGameState;
        Entity *who = g->player;
        age++;
        if (shown && --shown == 0) Show(SPR_KLOGG_IDLE_1, 0);
        s32 to = g->camX + SCREEN->w / 2;
        if (state == FIGHTS) to += Sine(age) * 60 >> 8;
        else if (state != COMES) to = middle + (age & 2 ? 2 : -2);
        middle += (to - middle) / (state == FLEES || state == BREAKS ? 1 : 12);
        if (hurt) hurt--;
        ctx->shaded = 1;
        ctx->SetColour(hurt ? 230 : 128, hurt ? 230 : 128, hurt ? 230 : 128);
        g_shooter.boss = klogg;
        g_shooter.bossX = middle - who->x;
        seen++;
        switch (state) {
        case COMES:
            if ((above -= 2) <= 0) {
                above = age = 0;
                state = FIGHTS;
            }
            break;
        case FIGHTS:
            Shoot();
            break;
        case FLEES:
            Smoke(age < 50 ? 7 : 12);
            if (age == 40) {                            /* what falls out of it */
                g->Add(new Gift(GIFT_SHOTS, middle - 30, Top() + 90));
                g->Add(new Gift(GIFT_MEND, middle + 30, Top() + 90));
            }
            if (age > 50) {
                rise += 0x1800;
                above += rise >> 16;
            }
            if (above > 170) End();
            break;
        case BREAKS:
            Smoke(5);
            if (age % 30 == 0) g->Shake();
            if (age > 120) {
                for (s32 i = 0; i < 8; i++) Explode((Cosine(i * 32) * 70 >> 8) + middle - x, (Sine(i * 32) * 40 >> 8) + Top() + 50 - y);
                Glare(middle, Top() + 50, 200, 150, 100, 12);
                g->Add(new Thrown(middle, Top() + 60));
                g_shooter.beaten++;
                End();
            }
        }
        if (gone) return;
        Place();
        if (state == FIGHTS && who->y < Top() + 105 && who->x > middle - 80 && who->x < middle + 80) who->Send(EV_HURT, 0, this);
        Update();
    }
    void End() {
        stands = 0;
        gone = 1;
        g_shooter.boss = 0;
        Remove();
    }
};

/* ---- he ------------------------------------------------------------------- */

struct Ship : Glide {
    s32 scroll, shields, safe, wait, leaving, begun, age, flock;
    Ship(Pad *pad, s16 px, s16 py);
    void Tick();
    void TickLeaving();
    s32 OnEvent(u16 ev, s32 arg, Entity *from);
    void Fly();
    void Look();
    void Foes();
    u8 Free(s32 px, s32 py) { return !TileAt(px, py); }
    u8 Room(s32 px, s32 py) { return Free(px - 10, py) && Free(px + 10, py) && Free(px, py - 14) && Free(px, py + 12); }
    /* How far to that side until there is room at that height, or 0. */
    s32 Beside(s32 to, s32 py) {
        for (s32 d = 3; d <= 60 && Room(x + to * d, y); d += 3) if (Room(x + to * d, py)) return d;
        return 0;
    }
    void View();
};

/* Something to draw with: it is loaded, and moves if it has more than one picture, but does not show itself. */
static Entity *Model(u32 sprite, u8 still);
extern "C" void *shooter_model(unsigned sprite, int still) { return Model(sprite, still); }
static Entity *Model(u32 sprite, u8 still) {
    Entity *e = new Entity(sprite, 1012, g_pGameState->spawnPoint.x, g_pGameState->spawnPoint.y, 0);
    e->SetTick((TickFn)&Entity::Update);
    e->SetEvent((EventFn)&Placed::Ignore);
    if (still) {
        e->SetLastFrame(0);
        e->SetFrame(0);
    }
    e->SetLoops(!still);
    e->drawAlways = 1;
    e->ctx->visible = 0;
    g_pGameState->Add(e);
    return e;
}

Ship::Ship(Pad *pad, s16 px, s16 py) : Glide(pad, px, py) {
    GameState *g = g_pGameState;
    velX = velY = 0;
    angle = 0;
    safe = 60;
    shields = SHIELDS;
    wait = leaving = begun = age = flock = 0;
    power = 1;
    klogg = meetings = met = 0;
    seen = 0;
    fast = birds = 0;
    stands = 0;
    g_shooter.boss = 0;
    g_shooter.giftX = 999;
    SetTick((TickFn)&Ship::Tick);
    SetEvent((EventFn)&Ship::OnEvent);
    heading = 0;
    rotation = 0;
    SetSprite(glideHeadings[0], 1);
    for (s32 i = 0; i < SHOTS; i++) shots[i].live = 0;
    models[0] = Model(BALL, 0);
    models[1] = Model(SPR_PROJECTILE_NORMAL_BALL, 0);
    models[SPIKES] = Model(SPR_BOSS_KLOGG_DROP_BAD, 0);
    models[2] = Model(SPR_PROJECTILE_PHOENIX_FLY, 0);
    flame = Model(SPR_PROJECTILE_FIRE_SHOT_1, 0);
    shooter_sky_begin();
    bossBar = Model(SPR_BOSS_KLOGG_POINTER, 1);
    bar = Model(SPR_BOSS_YNT_POINTER, 1);
    face = Model(SPR_PREFIX_ONE_UP, 0);
    scroll = (py - 180) << 16;
    Look();
}

/* The picture goes up at its own pace, and only a little to the side with him. */
void Ship::Look() {
    GameState *g = g_pGameState;
    s32 toX = x - SCREEN->w / 2, most = g->levelRight - SCREEN->w;
    if (toX > most) toX = most;
    if (toX < 0) toX = 0;
    g->camFrozen = 1;                       /* it is moved here, not by World::MoveCamera */
    g->camX = begun ? g->camX + (toX - g->camX) / 6 : toX;
    if (scroll < 5 << 16) scroll = 5 << 16;
    if ((scroll >> 16) > g->levelBottom - SCREEN->h - 5) scroll = (g->levelBottom - SCREEN->h - 5) << 16;
    g->camY = scroll >> 16;
    begun = 1;
}

s32 Ship::OnEvent(u16 ev, s32 arg, Entity *from) {
    if (ev != EV_HURT || safe || leaving) return 0;
    if (shields > 1) {                      /* the next picture of the bar has one less */
        SetBar(bar, SHIELDS + 1 - shields);
        if (power > 1) power--;
    }
    if (--shields <= 0) {                   /* Glide does the rest: he bursts, and the level begins again */
        g_shooter.shields = 0;
        SetState((TickFn)&Glide::Die);
        return 0;
    }
    safe = 90;
    Play(FX_KLAY_SUB_BUMP);
    g_pGameState->Shake();
    return 0;
}

static void Take(s32 kind) {
    GameState *g = g_pGameState;
    Ship *he = (Ship *)g->player;
    Glare(he->x, he->y, 90, 120, 160, kind == GIFT_BLAST ? 12 : 0);
    he->Play(kind == GIFT_MEND ? FX_PICKUP_ONE_UP : FX_PICKUP_OBJECT);
    switch (kind) {
    case GIFT_SHOTS: if (power < 4) power++; break;
    case GIFT_FAST: if (fast < 2) fast++; break;
    case GIFT_BIRDS: if (birds < 2) birds++; break;
    case GIFT_MEND:
        if (he->shields > 0 && he->shields < SHIELDS) SetBar(bar, SHIELDS - ++he->shields);
        break;
    case GIFT_BLAST:                        /* all that flies is gone, and nobody in the picture gets away with nothing */
        for (s32 i = HIS; i < SHOTS; i++) shots[i].live = 0;
        for (SolidNode *n = g->solids; n; n = n->next) {
            Entity *e = n->item;
            if ((e->mask & 4) && e->y > g->camY - 20 && e->y < g->camY + SCREEN->h + 20) e->Send(EV_SHOT, 12, he);
        }
        g->Shake();
    }
}

void Ship::Foes() {
    GameState *g = g_pGameState;
    for (DefNode *n = g->defs; n; n = n->next) {
        SpawnDef *d = n->item;
        s32 kind = d->type - MODE_THINGS + PLAY_THING;
        if (kind < SHIP_AIMS || kind > GIFT_LAST || d->flags & 1) continue;
        /* Once, when the picture comes to its place. */
        if (d->y < g->camY - 20 || d->y > g->camY + 60) continue;
        d->flags |= 1;
        if (kind >= GIFT_SHOTS) {
            g->Add(new Gift(kind, d->x, d->y));
            continue;
        }
        Enemy *f = kind == SHIP_BOSS ? (Enemy *)new Machine(d) : (Enemy *)new Foe(d);
        g->Add(f);
        if (kind == SHIP_BOSS) g->ChangeDepth(f->ctx, 1300);            /* before the stone beside the canal */
        g->AddSolid(f);                     /* so that shots find it */
    }
}

void Ship::Fly() {
    s32 held = shooter_pilot(input->held), toX = 0, toY = 0;
    if (held & PADLright) toX = 0x2C000;
    else if (held & PADLleft) toX = -0x2C000;
    if (held & PADLdown) toY = 0x28000;
    else if (held & PADLup) toY = -0x28000;
    if (toX && toY) { toX = toX * 3 / 4; toY = toY * 3 / 4; }
    velX += (toX - velX) / 4;
    velY += (toY - velY) / 4;
    s32 rise = scroll;
    if (scroll > 5 << 16 && !stands) scroll -= 0x10000;
    rise = scroll - rise;
    s32 nx = (x << 16) + xf + velX, ny = (y << 16) + yf + velY + rise;
    /* He stays in the picture, and stops at walls: each way by itself, so that he slides along them. */
    GameState *g = g_pGameState;
    s32 top = (scroll >> 16) + 24, bottom = (scroll >> 16) + SCREEN->h - 16;
    if ((ny >> 16) < top) ny = top << 16;
    if ((ny >> 16) > bottom && velY > 0) ny = bottom << 16;
    if (Room(nx >> 16, y)) { x = nx >> 16; xf = nx; }
    else velX = 0;
    if (Room(x, ny >> 16)) { y = ny >> 16; yf = ny; }
    else {
        velY = 0;
        /* The picture would push him into it: he slides to where it goes on, if that is not far. */
        s32 l = Beside(-1, ny >> 16), r = Beside(1, ny >> 16);
        if (l && (!r || l <= r)) x -= 3;
        else if (r) x += 3;
    }
    if (y > bottom + 24) {                                  /* the picture has left him behind */
        safe = 0;
        shields = 1;
        OnEvent(EV_HURT, 0, this);
        return;
    }
    if (wait) wait--;
    if (!wait && held & (shootButton | jumpButton)) {
        if (power != 2) Fire(x, y - 20, 0, -0x80000, 1, 192);
        if (power == 2 || power == 4) {
            Fire(x - 9, y - 14, 0, -0x80000, 1, 192);
            Fire(x + 9, y - 14, 0, -0x80000, 1, 192);
        }
        if (power > 2) {
            Fire(x - 8, y - 14, -0x18000, -0x7C000, 1, 184);
            Fire(x + 8, y - 14, 0x18000, -0x7C000, 1, 200);
        }
        if (birds && ++flock % (birds > 1 ? 4 : 7) == 0) {
            Fire(x - 14, y, 0, 0, 2, 160);
            Fire(x + 14, y, 0, 0, 2, 224);
        }
        Play(FX_KLAY_SHOOT_NORMAL);
        wait = 9 - fast * 2;
    }
    u32 zone;
    s32 arg;
    if (g->FindZone(x, y, &zone, &arg) && zone == 0) {
        exitLevel = arg;
        fading = 0;
        exitTimer = 0x5C;
        leaving = 1;
        SetTick((TickFn)&Ship::TickLeaving);
    }
}

void Ship::View() {
    ShooterView *v = &g_shooter;
    v->steps++;
    v->rising = velY < -0x8000;
    v->x = x; v->y = y;
    v->scroll = scroll >> 16;
    v->shields = shields;
    v->shots = power * 100 + fast * 10 + birds;
    v->left = v->right = v->up = 0;
    while (v->left < 8 && Room(x - (v->left + 1) * 16, y)) v->left++;
    while (v->right < 8 && Room(x + (v->right + 1) * 16, y)) v->right++;
    while (v->up < 8 && Room(x, y - (v->up + 1) * 16)) v->up++;
    /* The nearest thing that comes at him. */
    v->dx = nearX; v->dy = nearY;
    nearX = nearY = 999;
    for (s32 i = HIS; i < SHOTS; i++) {
        s32 dx = (shots[i].x >> 16) - x, dy = (shots[i].y >> 16) - y;
        if (shots[i].live && dx * dx + dy * dy < v->dx * v->dx + v->dy * v->dy) { v->dx = dx; v->dy = dy; }
    }
}

void Ship::Tick() {
    if (!IsDrawn(g_pGameState, &bullets)) g_pGameState->AddDrawing(&bullets);
    bullets.visible = 1;
    shooter_sky_show();
    if (!IsDrawn(g_pGameState, &shieldBar)) g_pGameState->AddDrawing(&shieldBar);
    shieldBar.visible = 1;
    View();
    g_shooter.foes = seen;
    seen = 0;
    if (safe) safe--;
    age++;
    Fly();
    if (shields > 0) {
        Look();
        Foes();
        MoveShots(this, safe != 0);
        Head(this, &heading, velX >> 9 & 0xFFF);
    }
    ctx->visible = !(safe & 4);
    ctx->shaded = 1;
    /* The fewer he has left, the faster he glows. */
    if (shields < 3 && age & (shields > 1 ? 16 : 8)) ctx->SetColour(220, 90, 70);
    else ctx->SetColour(128, 128, 128);
    Entity::Update();
}

/* Through the exit, and on by himself. */
void Ship::TickLeaving() {
    if (--exitTimer == 0) g_pGameState->nextLevel = exitLevel;
    else if (!fading && exitTimer < 0x21) {
        g_pGameState->AddTicking(new ScreenFade);
        fading = 1;
    }
    ctx->visible = 1;
    y -= 3;
    MoveShots(this, 1);
    Head(this, &heading, 0);
    Entity::Update();
}

extern "C" void *mode_player(void *state) {
    GameState *g = (GameState *)state;
    if (!Shooter()) return 0;
    g_shooter.steps = g_shooter.beaten = 0;
    Ship *s = new Ship(pad1, g->spawnPoint.x, g->spawnPoint.y);
    s->input = g->pad;
    return (Entity *)s;
}
