/*
 * Plays the moves that lab.h wants to know, one after the other, and writes down where he was.
 */
#include "player.hh"
#include "events.hh"
#include "lab.h"
#include "play.h"

extern "C" int printf(const char *, ...);
extern "C" int fflush(void *);
extern "C" int memcmp(const void *, const void *, unsigned long);
extern "C" void port_pad_request_quit(void);
extern "C" int g_portJobResult;
extern "C" { LabPlace g_labPlaces[LAB_PLACES]; int g_labPlaceCount, g_labOn, g_labForm; }

enum { JUMP = PADRdown, RUN = PADRleft, RIGHT = PADLright, GRABS = 24, SWEEP = 96, FINE = 8, SETTLE = 14, OVER = 90, MOST = 260 };

struct Work {
    s32 place, sub, t, begun;               /* which place, which try there, steps since it began */
    s32 startX, startY, count, phase, was, press, meets, first;
    s16 x[LAB_STEPS], y[LAB_STEPS];
    s32 l, r, top, how, lasting, reached, same, deaths, gl, gr, gy, turns, deep, deepest;
    u16 held;
};
static Work w;

static Player *He() { return (Player *)g_pGameState->player; }
static void Put(s32 x, s32 y) {
    Player *p = He();
    p->x = Unscale(x, p->scaleX);
    p->y = Unscale(y, p->scaleY);
    p->xf = p->yf = 0;
    p->velX = p->velY = p->carryX = p->cushion = 0;
}
static void See(s32 x, s32 y) {
    GameState *g = g_pGameState;
    g->camX = x - SCREEN->w / 2;
    g->camY = y - SCREEN->h / 2;
}
static void Say(const char *name, s32 arg) {
    printf("lab arc %s %d %d", name, arg, w.count);
    for (s32 i = 0; i < w.count; i++) printf(" %d,%d", w.x[i], w.y[i]);
    printf("\n");
}
static void Next(s32 place) {
    if (place) { printf("lab at %d, step %d\n", w.place, g_pGameState->frame); fflush(0); }
    w.t = -1;
    w.count = w.phase = w.press = w.was = w.same = 0;
    if (place) { w.place++; w.sub = 0; w.l = 999; w.r = -999; w.top = 999; w.how = w.lasting = w.first = w.deaths = w.turns = w.deep = w.deepest = 0; w.gl = 999; w.gr = -999; w.gy = 999; }
    else w.sub++;
}
static void Note(s32 x, s32 y) {
    if (w.count < LAB_STEPS) { w.x[w.count] = x - w.startX; w.y[w.count++] = y - w.startY; }
}
/* He is on the floor again, or there is no more room. Those steps on the floor are not part of it. */
enum { STILL = 5 };
static s32 Over(s32 y) {
    if (y == w.was) w.same++;
    else w.same = 0;
    w.was = y;
    if (w.same >= STILL) { w.count -= STILL; return 1; }
    return w.count >= LAB_STEPS;
}
static s32 In(Player *p, TickFn f) { return p->state == f; }

/* Off a ledge, with and without a jump. The last step on the floor is where it begins. */
static u16 Ledge(const LabPlace *at, Player *p, s32 x, s32 y) {
    u8 slow = at->what == TRY_WALK || at->what == TRY_STEP, jumps = at->what != TRY_FALL && at->what != TRY_STEP;
    u16 held = slow ? RIGHT : RIGHT | RUN;
    s32 floor = at->y;
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < SETTLE) { Put(at->x, at->y - 4); See(at->x, at->y); w.phase = 0; return 0; }
    if (w.phase == 0) {
        if (w.t > SETTLE + 6 && !w.press && jumps && x >= at->edge - (slow ? 30 : 44)) w.press = w.t;
        if (y < floor - 2 || y > floor + 2) {
            if (w.t > SETTLE + 6) { w.phase = 1; Note(x, y); }
        } else { w.startX = x; w.startY = y; }
    } else {
        Note(x, y);
        if (Over(y)) {
            Say(at->what == TRY_RUN ? "run" : at->what == TRY_TAP ? "tap" : at->what == TRY_WALK ? "walk" : at->what == TRY_STEP ? "step" : "fall", 0);
            Next(1);
            return 0;
        }
    }
    if (w.press && w.t - w.press < (at->what == TRY_TAP ? 2 : 60)) held |= JUMP;
    return held;
}
/* How far past the end of the floor can he still take off? He runs on for a few steps after jump is pressed. Each time it is
 * pressed a little later, until he falls. */
static u16 Late(const LabPlace *at, Player *p, s32 x, s32 y) {
    u16 held = at->arg ? RIGHT : RIGHT | RUN;
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < SETTLE) { Put(at->x, at->y - 4); See(at->edge, at->y); return 0; }
    if (w.t < SETTLE + 6) return held;
    if (!w.press && x >= at->edge - 30 + w.sub * 2) w.press = w.t;
    if (y < at->y - 2) {
        if (w.startX - at->edge + 1 > w.first) w.first = w.startX - at->edge + 1;
        Next(0);
        return 0;
    }
    if (y > at->y + 8 || w.t > MOST || w.sub > 30) {
        printf("lab late %d %d\n", at->arg, w.first);
        Next(1);
        return 0;
    }
    w.startX = x;
    return w.press ? held | JUMP : held;
}
/* Under a ceiling: how far from his feet it was, and how he falls after it. The first one that he reaches counts. */
static u16 Bump(const LabPlace *at, Player *p, s32 x, s32 y) {
    if (w.reached && w.phase != 2) { Next(1); return 0; }
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < SETTLE) { Put(at->x, at->y - 4); See(at->x, at->y); return 0; }
    if (w.t == SETTLE + 20) w.press = w.t;
    if (w.phase == 0 && w.press && y < at->y - 2) w.phase = 1;
    if (w.phase == 1 && In(p, (TickFn)&Player::Fall)) {     /* what the game does when his head hits something */
        printf("lab head %d\n", y - at->edge);
        w.startX = x;
        w.startY = y;
        w.phase = 2;
        w.reached = 1;
    } else if (w.phase == 2) {
        Note(x, y);
        if (Over(y)) {
            Say("bump", 0);
            Next(1);
            return 0;
        }
    }
    if (w.t > MOST) { Next(1); return 0; }
    return w.phase == 2 ? RIGHT | RUN : w.press && w.phase < 2 ? JUMP | RIGHT | RUN : 0;
}
/* Does he get through there? */
static u16 Body(const LabPlace *at, Player *p, s32 x, s32 y) {
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < SETTLE) { Put(at->x, at->y - 4); See(at->x, at->y); return 0; }
    if (x > at->edge || w.t > MOST) {
        if (x > at->edge) printf("lab body %d\n", at->arg);
        Next(1);
        return 0;
    }
    return RIGHT;
}
/* Down beside a ledge that he looks at, each time a little further away from it. */
static u16 Grab(const LabPlace *at, Player *p, s32 x, s32 y) {
    s32 from = at->edge - 1 - w.sub;
    if (w.sub >= GRABS) {                   /* now from near by, with his feet below it: the deepest first */
        s32 deep = GRABS + 24 - w.sub, near = at->edge - 1 - w.first / 2;
        if (w.sub == GRABS && w.t == 0) printf("lab grab %d\n", w.first);
        if (w.t == 0) p->SetState((TickFn)&Player::Fall);
        if (w.t < 4) { Put(near, at->y - 60); p->flipX = 0; See(near, at->y); return 0; }
        if (w.t == 4) { Put(near, at->y + deep); return 0; }
        if (deep > 0 && (w.t < 8 || y > at->y)) { if (w.t >= 8) Next(0); return 0; }
        printf("lab deep %d\n", deep);
        Next(1);
        return 0;
    }
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < 4) { Put(from, at->y - 60); p->flipX = 0; See(from, at->y); return 0; }
    if (y > at->y + 30) { Next(0); return 0; }
    if (w.t > 8 && x > from) { w.first = w.sub + 1; Next(0); }
    return 0;
}
/* Coming down with his feet in a floor that is open from below: how deep may they be? The deepest first. */
static u16 Sink(const LabPlace *at, Player *p, s32 x, s32 y) {
    s32 deep = 15 - w.sub;
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < 4) { Put(at->x, at->y - 60); See(at->x, at->y); return 0; }
    if (w.t == 4) { Put(at->x, at->y + deep); return 0; }
    if (w.t < 8) return 0;
    if (w.t < 8) return 0;
    if (deep > 0 && y > at->y) { Next(0); return 0; }
    printf("lab sink %d\n", deep);
    Next(1);
    return 0;
}
static u16 Pole(const LabPlace *at, Player *p, s32 x, s32 y) {
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < 4) { Put(at->x, at->y); See(at->x, at->y); return 0; }
    if (w.phase == 0) {
        if (In(p, (TickFn)&Player::PoleIdle)) { w.phase = 1; w.press = w.t + 4; w.startX = x; w.startY = y; }
        else if (w.t > MOST) { Next(1); return 0; }
        return 0;
    }
    if (w.t >= w.press) {
        if (w.t > w.press) Note(x, y);
        if (Over(y)) {
            Say("pole", 0);
            Next(1);
            return 0;
        }
        return RIGHT | RUN | JUMP;
    }
    return 0;
}
/* From the top of the shaft on. */
static u16 Lift(const LabPlace *at, Player *p, s32 x, s32 y) {
    if (w.t == 0) p->SetState((TickFn)&Player::Fall);
    if (w.t < SETTLE) { Put(at->x, at->y - 4); See(at->x, at->y); return 0; }
    if (w.phase == 0) {
        if (In(p, (TickFn)&Player::Elevator)) w.phase = 1;
        else if (w.t > 60) { Next(1); return 0; }
        return 0;
    }
    if (w.phase == 1) {
        if (!In(p, (TickFn)&Player::Elevator)) { w.phase = 2; w.startX = x; w.startY = y; }
        else if (w.t > MOST) Next(1);
        return RIGHT | RUN;
    }
    Note(x, y);
    if (Over(y)) {
        Say("lift", at->arg);
        Next(1);
        return 0;
    }
    return RIGHT | RUN;
}

/* Down on to it from above, at many places across it. What happens to him says what it is. After that from its middle, and
 * then all the way to one side. Each time it is made anew. */
enum { TRIES = SWEEP * 2 / FINE + 1, DEEPEST = 30 };
static PlayerState s_had;
/* That one and no other. 1 = the game has made it already, 2 = it is to be forgotten. */
static void Renew(const LabPlace *at, s32 now) {
    for (DefNode *n = g_pGameState->defs; n; n = n->next) {
        SpawnDef *d = n->item;
        if (d->x != at->x || d->y != at->y) { d->flags |= 1; continue; }
        if (!now) continue;
        d->flags &= ~3;
        d->type = at->edge;                                 /* some change it when they are gone */
    }
}
static void Gave(const LabPlace *at, s32 off, s32 y) {
    if (off < w.gl) w.gl = off;
    if (off > w.gr) w.gr = off;
    if (y - at->y < w.gy) w.gy = y - at->y;
}
/* Has he something that he had not? Then it was that thing. */
static void Look(const LabPlace *at, s32 off, s32 y) {
    if (g_pPlayerState->lives < 5) return;                  /* he died */
    s_had.lives = 5;
    if (!memcmp(&s_had, g_pPlayerState, sizeof(s_had))) return;
    if (g_pPlayerState->powerups & ~s_had.powerups & HAS_BIRD) {    /* and gone again, for the next try */
        w.turns = LAB_BIRD;
        g_pPlayerState->powerups &= ~HAS_BIRD;
    }
    memcpy(&s_had, g_pPlayerState, sizeof(s_had));
    Gave(at, off, y);
}
/* An exit asks whether it may take him. It may not: the stage would be over. That it asked is enough. */
static s32 s_asked;
struct Guest : Player { s32 OnAsked(u16 ev, s32 arg, Entity *from) { if (ev == EV_CAN_LEAVE) s_asked = 1; return 0; } };
static s32 Met(Player *p) {
    if (s_asked) { s_asked = 0; return LAB_TAKES_HIM; }
    if (p->plat) return LAB_CARRIES_HIM;
    return In(p, (TickFn)&Player::ButtBounce) && p->velY < 0 && w.was > 0 ? LAB_BOUNCES_HIM : 0;
}
static u16 Thing(const LabPlace *at, Player *p, s32 x, s32 y) {
    /* First the sweep, then how it throws him, then how far down in it that still happens. */
    s32 go = w.sub - TRIES, arcs = w.how != LAB_BOUNCES_HIM ? 0 : w.lasting ? 3 : 2, deep = w.how == LAB_BOUNCES_HIM || w.how == LAB_TAKES_HIM ? go - arcs + 1 : 0;
    s32 middle = (w.l + w.r) / 2, from = at->x + (go < 0 ? w.sub * FINE - SWEEP : middle);
    if (go >= 0 && ((go >= arcs && deep <= 0) || w.deepest || deep > DEEPEST)) {
        printf("lab thing %d %d %d %d %d %d %d %d %d %d %d\n", at->arg, w.how, w.lasting, w.l, w.r, w.top, w.gl, w.gr, w.gy, w.deep, w.turns);
        Next(1);
        return 0;
    }
    if (w.t == 0) {
        p->levelExit = p->dying = 0;
        p->ctx->visible = 1;
        g_pGameState->canPause = 0;
        p->SetState((TickFn)&Player::Fall);
        Put(at->x - 900, at->y - 200);
        w.meets = s_asked = 0;
    }
    if (at->what == TRY_EXIT) p->SetEvent((EventFn)&Guest::OnAsked);
    if (w.t < 6) { Put(at->x - 900, at->y - 200); See(at->x - 900, at->y); Renew(at, w.t == 5); return RUN; }     /* what is out of the picture goes */
    if (w.t == 6 && at->what != TRY_EXIT) p->SetState((TickFn)&Player::Fall);      /* now with run held, which is how fast he is in the air */
    if (w.t < 6 + SETTLE) { s_asked = 0; Put(from, at->y - (at->what == TRY_EXIT ? OVER * 2 : OVER)); See(at->x, at->y); for (s32 i = 0; i < 32; i++) g_pGameState->SendToAll(0xFFFF, EV_SWITCH_ON, i, p); return RUN; }
    if (w.t == 6 + SETTLE) memcpy(&s_had, g_pPlayerState, sizeof(s_had));
    if (deep > 0) {
        s32 now = at->y + w.top + deep * FINE;
        if (w.t == 6 + SETTLE) { if (w.how == LAB_BOUNCES_HIM && now >= at->y && !at->hovers) { w.deepest = 1; Next(0); } else { Put(from, now); w.was = 1; } return RUN; }
        if (Met(p)) { w.deep = deep * FINE; Next(0); }
        else if (w.t > 6 + SETTLE + 4) { w.deepest = 1; Next(0); }
        w.was = p->velY;
        return RUN;
    }
    if (go < 0) Look(at, w.sub * FINE - SWEEP, y);
    if (w.phase == 0) {
        s32 met = Met(p);
        w.was = p->velY;
        if (met) {
            w.meets++;
            if (go < 0) {
                if (!w.how) w.how = met;
                if (w.meets == 1) {
                    s32 off = w.sub * FINE - SWEEP;
                    if (off < w.l) w.l = off;
                    if (off > w.r) w.r = off;
                    if (y - at->y < w.top) w.top = y - at->y;
                    if (met != LAB_BOUNCES_HIM || w.lasting) { Next(0); return 0; }
                } else { w.lasting = 1; Next(0); return 0; }
            } else if (w.meets == (go == 2 ? 3 : 1)) { w.phase = 1; w.same = 0; w.startX = x; w.startY = y; }
        }
        if (y == w.press) w.same++;
        else w.same = 0;
        w.press = y;
        if (y > at->y + 60 || w.same > STILL || w.t > MOST) {     /* past it, or on the floor */
            Next(0);
            return 0;
        }
        /* Jump is pressed shortly before he is there, and held. */
        if (go > 0 && (p->velY < 0 || y > at->y + w.top - 40)) return RUN | JUMP;
        return RUN;
    }
    Note(x, y);
    if (Over(y)) {
        printf("lab bounce %d ", at->arg);
        Say("", go);
        Next(0);
        return 0;
    }
    return RIGHT | RUN | (go > 0 ? JUMP : 0);
}

extern "C" void lab_step() {
    GameState *g = g_pGameState;
    if (!g_labOn || !g || !g->player) return;
    Player *p = He();
    s32 x = p->WorldX(), y = p->WorldY();
    u16 held = 0;
    static s32 waited;
    if (waited < 60 || (waited < 400 && !In(p, (TickFn)&Player::Idle))) { waited++; return; }    /* he comes in */
    if (waited < 1000) {
        waited = 1000;
        w.place = -1;
        Next(1);
        w.t = 0;
        evil_skim(1);
        /* The game has numbered the kinds anew. */
        for (DefNode *n = g->defs; n; n = n->next) for (s32 i = 0; i < g_labPlaceCount; i++)
            if (g_labPlaces[i].what >= TRY_THING && g_labPlaces[i].x == n->item->x && g_labPlaces[i].y == n->item->y) g_labPlaces[i].edge = n->item->type;
        printf("lab kinds ");
        for (s32 i = 0; i < 256; i++) { u8 t = i; printf("%c", p->IsLethal(&t) ? 'x' : i && p->IsSolidTile(i) ? 's' : '.'); }
        printf("\n");
    }
    if (w.place >= g_labPlaceCount) {
        printf("lab done\n");
        fflush(0);
        g_portJobResult = 0;
        g_labOn = 0;
        port_pad_request_quit();
        return;
    }
    /* He dies: the game may do that in peace, and then the next try. What kills him twice is left alone. */
    static s32 dead, size;
    if (!size) {
        if (g_labForm == LAB_SMALL) p->Shrink();
        size = p->scaleX;
    }
    if (g->playerDead || dead) {
        if (!dead && ++w.deaths > 2) Next(1);
        dead = g->playerDead || !In(p, (TickFn)&Player::Idle) ? dead + 1 : 0;
        if (g->playerDead) g->levelOver = 1;
        g_pPlayerState->lives = 5;
        w.t = -1;
        w.count = w.phase = w.press = 0;
        g->pad->pressed = g->pad->held = 0;
        if (!dead) Next(0);
        return;
    }
    if (p->scaleX != size) {                                /* something gave him another size */
        const LabPlace *of = &g_labPlaces[w.place];
        if (of->what >= TRY_THING && w.sub < TRIES && w.t > 6 + SETTLE) { w.turns = LAB_SMALL; Gave(of, w.sub * FINE - SWEEP, y); }
        g_pPlayerState->small = g_labForm == LAB_SMALL;
        p->scaleX = p->scaleY = p->baseScaleX = p->baseScaleY = size;
    }
    if (g_labForm == LAB_BIRD) g_pPlayerState->powerups |= HAS_BIRD;
    p->invuln = 0;
    const LabPlace *at = &g_labPlaces[w.place];
    switch (at->what) {
    case TRY_RUN: case TRY_TAP: case TRY_FALL: case TRY_WALK: case TRY_STEP: held = Ledge(at, p, x, y); break;
    case TRY_LATE: held = Late(at, p, x, y); break;
    case TRY_BUMP: held = Bump(at, p, x, y); break;
    case TRY_BODY: held = Body(at, p, x, y); break;
    case TRY_GRAB: held = Grab(at, p, x, y); break;
    case TRY_SINK: held = Sink(at, p, x, y); break;
    case TRY_POLE: held = Pole(at, p, x, y); break;
    case TRY_LIFT: held = Lift(at, p, x, y); break;
    case TRY_THING: case TRY_EXIT: held = Thing(at, p, x, y); break;
    }
    /* With the bird he glides as long as jump is held. */
    if (g_labForm == LAB_BIRD && w.count && p->velY > 0 && at->what != TRY_TAP && at->what != TRY_WALK && at->what != TRY_STEP && at->what != TRY_BUMP) held |= JUMP;
    g_pPlayerState->lives = 5;
    w.t++;
    g->pad->pressed = held & ~w.held;
    g->pad->held = held;
    w.held = held;
}
