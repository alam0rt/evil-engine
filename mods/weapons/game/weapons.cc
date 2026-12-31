/*
 * One of the four special weapons is chosen, and one button uses it. See include/weapons.h.
 *
 * The slot in the lower left corner is made of the counters that the original has for
 * these weapons: they are only put somewhere else while they are shown here, and go back
 * to their places for the pause menu.
 */
#include "player.hh"
#include "asset_names.hh"
#include "hud.hh"
#include "events.hh"
#include "screen.hh"
#ifdef EVIL_PSX
enum { g_viewMargin = 0, g_viewMarginY = 0 };
#else
#include "view.h"
#endif
#include "weapons.h"

enum {
    KINDS = 4,
    SHOWN = 120,                    /* steps; as long as the original shows a counter */
    ROW = 75,                       /* all four, after choosing */
    WAIT = 100,                     /* pressed in the air: this long */
    LEFT = 24, APART = 58,          /* pixels: the middle of the first one, and to the next */
    BOTTOM = 200, DIGITS = 210,
    TELL_L3 = 0x200, TELL_R3 = 0x400    /* bits that the pad of the time never sent */
};
static const u16 buttons[KINDS] = { PADL1, PADL2, PADR1, PADR2 };
static const s32 counters[KINDS] = { HUD_PHOENIX_HANDS, HUD_PHART_HEADS, HUD_ENEMAS, HUD_WILLIES };

struct Slot {
    u8 mine;                        /* its counter is here, and not where it belongs */
    s16 at, to;                     /* how far to the right */
    s16 below;                      /* how far from its height, while it slides */
    u8 light, wanted;               /* of 128 */
    s16 iconX, iconY, tensX, onesX; /* where they belong */
    s16 glowX, glowY, digitsY;
    s8 shift;
    u8 colour[4][3];                /* of the icon, the digits and the glow */
    CoordFn side;
};
static struct {
    s32 step, seen;                 /* seen: when Klaymen was on foot last */
    s16 slot, row, wait;            /* steps left */
    u8 passing;                     /* the counter comes in because of us */
    u8 keys[8], keyCount, down;     /* keys on their way into the pad */
    Slot of[KINDS];
} s;

static inline u8 &Chosen() { return g_pPlayerState->unused[0]; }    /* 1 to 4; 0 = none yet */
static u8 Has(int i) {
    PlayerState *p = g_pPlayerState;
    switch (i) {
    case 0: return p->phoenixHands;
    case 1: return p->phartHeads;
    case 2: return p->universeEnemas;
    }
    return p->superWillies;
}

extern "C" int weapons_on() { return weapons_wanted() && g_pGameState && !g_pGameState->demo; }
extern "C" int weapons_playing() { return weapons_on() && s.seen && s.step - s.seen < 4; }

extern "C" void weapons_forget() {
    s32 i;
    s.step = 1;
    s.seen = 0;
    s.row = s.wait = 0;
    s.slot = SHOWN;
    s.passing = s.keyCount = s.down = 0;
    for (i = 0; i < KINDS; i++) s.of[i].mine = 0;       /* the Hud is a new one */
}
extern "C" void weapons_hurt() { s.wait = 0; }

/* Triangle, unless the layout has something else on it: the one that is left over. */
extern "C" unsigned weapons_use_button() {
    static const u16 k[4] = { PADRup, PADRleft, PADRright, PADRdown };
    u16 taken = jumpButton | shootButton | runButton;
    for (s32 i = 0; i < 4; i++) if (!(taken & k[i])) return k[i];
    return PADRup;
}

/* ---- choosing ---------------------------------------------------------------- */
static void Choose(int to) {
    if (Chosen() != to + 1) PlaySoundEffect(FX_MENU_TOGGLE_UP_DOWN, 0xA0, 1);
    Chosen() = to + 1;
    s.row = ROW;
}
static void Turn(int by) {
    s32 at = Chosen() ? Chosen() - 1 : 0;
    for (s32 i = 1; i <= KINDS; i++) {
        s32 n = (at + by * i + KINDS * KINDS) % KINDS;
        if (Has(n)) {
            Choose(n);
            return;
        }
    }
    PlaySoundEffect(FX_BUTTON_BUZZER, 0xA0, 1);
    s.row = ROW;
}

extern "C" void weapons_tick(void *who) {
    Player *p = (Player *)who;
    s32 i;
    if (!weapons_on()) return;
    s.seen = s.step;
    if (s.wait) s.wait--;
    u16 pressed = p->pInput->pressed;
    if (pressed & (TELL_L3 | TELL_R3)) {
        u16 held = p->pInput->held;
        i = (held & TELL_L3 ? 1 : 0) + (held & TELL_R3 ? 2 : 0) - 1 + (held & PADL2 ? 3 : 0);
        if (i >= 0 && i < KINDS && Has(i)) Choose(i);
        else {
            PlaySoundEffect(FX_BUTTON_BUZZER, 0xA0, 1);
            s.row = ROW;
        }
    } else if (pressed & PADL1) Turn(-1);
    else if (pressed & PADR1) Turn(1);
    /* The first one that he finds, and another one when it is used up. */
    if (Chosen() > KINDS || !Chosen() || !Has(Chosen() - 1)) {
        s32 from = Chosen() && Chosen() <= KINDS ? Chosen() - 1 : 0;
        for (i = 0; i < KINDS; i++) {
            s32 n = (from + i) % KINDS;
            if (!Has(n)) continue;
            Chosen() = n + 1;
            s.row = ROW;
            break;
        }
        if (i == KINDS && Chosen()) {
            Chosen() = 0;
            s.row = ROW;                    /* the last one is gone: show that */
        }
    }
}

/* ---- using ------------------------------------------------------------------- */
extern "C" unsigned weapons_pressed(void *who, unsigned pressed) {
    (void)who;
    if (!weapons_on()) return pressed;
    u8 now = (pressed & weapons_use_button()) != 0;
    if (!now && !s.wait) return 0;
    s.wait = 0;
    if (s.slot < SHOWN) s.slot = SHOWN;
    if (Chosen() && Has(Chosen() - 1)) return buttons[Chosen() - 1];
    return now ? PADL1 : 0;                 /* he has none at all, so this only buzzes */
}
extern "C" int weapons_air(void *who) {
    if (!weapons_on()) return 0;
    if (((Player *)who)->pInput->pressed & weapons_use_button()) {
        if (Chosen()) {
            s.wait = WAIT;
            if (s.slot < SHOWN) s.slot = SHOWN;
        } else PlaySoundEffect(FX_BUTTON_BUZZER, 0xA0, 1);
    }
    return 1;
}

/* ---- keys that the pad does not have ------------------------------------------- */
extern "C" void weapons_key(int what) {
    if (s.keyCount < sizeof(s.keys)) s.keys[s.keyCount++] = what;
}
/* Each one is down for a step and up for another. Choosing a certain one takes the two
 * bits that no pad sends, with L2, which does nothing here. */
extern "C" unsigned weapons_pad(unsigned pads) {
    static const u16 tell[KINDS] = { TELL_L3, TELL_R3, TELL_L3 | TELL_R3, TELL_L3 | PADL2 };
    if (!weapons_playing() || g_pGameState->paused) {
        s.keyCount = s.down = 0;
        return pads;
    }
    if (!(pads & (TELL_L3 | TELL_R3))) pads &= ~(u32)PADL2;     /* else a test tells it */
    if (s.down) {
        s.down = 0;
        return pads;
    }
    if (!s.keyCount) return pads;
    u8 what = s.keys[0];
    s.keyCount--;
    for (s32 i = 0; i < s.keyCount; i++) s.keys[i] = s.keys[i + 1];
    s.down = 1;
    switch (what) {
    case WEAPONS_USE: return pads | weapons_use_button();
    case WEAPONS_BACK: return pads | PADL1;
    case WEAPONS_ON: return pads | PADR1;
    }
    what -= WEAPONS_FIRST;
    return what < KINDS ? pads | tell[what] : pads;
}

/* ---- showing it ---------------------------------------------------------------- */
struct WeaponSide : Placed {
    s16 X(s16 v) { return v + g_pWorld->camX - g_viewMargin; }
};
struct Parts { HudItem *icon, *glow; HudDigit *tens, *ones; };
static Parts Of(Hud *h, int i) {
    Parts p;
    p.glow = 0;
    switch (i) {
    case 0: p.icon = h->phoenixHand; p.tens = h->phoenixTens; p.ones = h->phoenixOnes; break;
    case 1: p.icon = h->phartBody; p.glow = h->phartHead; p.tens = h->phartTens; p.ones = h->phartOnes; break;
    case 2: p.icon = h->enema; p.tens = h->enemaTens; p.ones = h->enemaOnes; break;
    default: p.icon = h->willie; p.tens = h->willieTens; p.ones = h->willieOnes; break;
    }
    return p;
}
/* Where the pictures are, seen from the middle of the slot. */
static const struct { s8 x, y; } from[KINDS] = { { 0, 0 }, { -10, -16 }, { 0, 0 }, { -2, -16 } };

/* To another height: at once if it stands there, and else it slides to it. */
static void Height(HudItem *e, s16 shownY) {
    e->shownY = shownY;
    if (!e->shown) return;
    e->SetRender(0);
    e->y = shownY;
}
static void Light(HudItem *e, u8 r, u8 g, u8 b, u8 light) {
    e->ctx->SetColour(r * light >> 7, g * light >> 7, b * light >> 7);
}
static void Put(Hud *h, int i) {
    Parts p = Of(h, i);
    Slot *o = &s.of[i];
    p.icon->x = LEFT + from[i].x + o->at;
    o->below = p.icon->y - p.icon->shownY;
    if (p.glow) p.glow->x = LEFT + o->at;
    p.tens->baseX = p.tens->x = 37 + o->at;
    p.ones->baseX = 49 + o->at;
    /* The enema only adds light, so half of it still is a lot. */
    if (i == 2) Light(p.icon, 0x80, 0x80, 0x80, o->light * o->light >> 7);
    else if (i == 1) {
        Light(p.icon, 0x20, 0x60, 0x30, o->light);
        Light(p.glow, 0x20, 0x60, 0x30, o->light);
    } else Light(p.icon, 0x80, 0x80, 0x80, o->light);
    Light(p.tens, 0x80, 0x80, 0x80, o->light);
    Light(p.ones, 0x80, 0x80, 0x80, o->light);
}
static void Take(Hud *h, int i) {
    Parts p = Of(h, i);
    Slot *o = &s.of[i];
    HudItem *all[4] = { p.icon, p.tens, p.ones, p.glow };
    o->mine = 1;
    o->iconX = p.icon->x;
    o->iconY = p.icon->shownY;
    o->tensX = p.tens->baseX;
    o->onesX = p.ones->baseX;
    o->digitsY = p.tens->shownY;
    o->shift = p.ones->shift;
    o->side = p.icon->xform;
    if (p.glow) {
        o->glowX = p.glow->x;
        o->glowY = p.glow->shownY;
        Height(p.glow, BOTTOM);
    }
    for (s32 n = 0; n < 4; n++) if (all[n]) {
        all[n]->SetXform((CoordFn)&WeaponSide::X);
        all[n]->ctx->GetColour(&o->colour[n][0], &o->colour[n][1], &o->colour[n][2]);
    }
    p.ones->shift = 12;                     /* a single digit stands where the tens would */
    Height(p.icon, BOTTOM + from[i].y);
    Height(p.tens, DIGITS);
    Height(p.ones, DIGITS);
}
static void Return(Hud *h, int i) {
    Parts p = Of(h, i);
    Slot *o = &s.of[i];
    HudItem *all[4] = { p.icon, p.tens, p.ones, p.glow };
    o->mine = 0;
    for (s32 n = 0; n < 4; n++) if (all[n]) {
        all[n]->SetXform(o->side);
        all[n]->ctx->SetColour(o->colour[n][0], o->colour[n][1], o->colour[n][2]);
    }
    p.icon->x = o->iconX;
    p.tens->baseX = p.tens->x = o->tensX;
    p.ones->baseX = p.ones->x = o->onesX;
    p.ones->shift = o->shift;
    if (p.glow) {
        p.glow->x = o->glowX;
        Height(p.glow, o->glowY);
    }
    Height(p.icon, o->iconY);
    Height(p.tens, o->digitsY);
    Height(p.ones, o->digitsY);
}
extern "C" void weapons_hud_home(void *hud) {
    for (s32 i = 0; i < KINDS; i++) if (s.of[i].mine) Return((Hud *)hud, i);
    s.row = 0;
}

extern "C" int weapons_counter(void *hud, int counter) {
    (void)hud;
    if (s.passing || !weapons_playing()) return 0;
    for (s32 i = 0; i < KINDS; i++) if (counters[i] == counter) {
        s.row = SHOWN;                      /* he has found one */
        return 1;
    }
    return 0;
}

extern "C" void weapons_hud(void *hud) {
    Hud *h = (Hud *)hud;
    s32 i;
    s.step++;
    if (h->up[HUD_HELD]) return;
    u8 on = weapons_playing(), others = 0;
    for (i = 0; i < KINDS; i++) if (s.of[i].mine && Chosen() != i + 1) others = 1;
    for (i = 0; i < KINDS; i++) {
        Slot *o = &s.of[i];
        s32 left = 0;
        if (on && s.row) left = s.row;
        if (on && Chosen() == i + 1 && s.slot + s.row > left) left = s.slot + s.row;
        if (!left && !o->mine) continue;
        u8 fresh = !h->up[counters[i]];
        if (!left && fresh) {               /* it has slid out */
            Return(h, i);
            continue;
        }
        o->to = s.row ? i * APART : 0;
        o->wanted = Chosen() == i + 1 ? 0x80 : Has(i) ? 0x48 : 0x20;
        if (!o->mine) Take(h, i);
        if (left && fresh) {
            o->at = o->to;
            o->light = o->wanted;
            s.passing = 1;
            h->OnEvent(EV_COUNTER, counters[i], 0);
            s.passing = 0;
        }
        /* The others go down where they are, and it goes to the corner after that. */
        if (s.row || (Chosen() == i + 1 && !others)) {
            s16 d = o->to - o->at;
            o->at += d / 4 + (d > 0) - (d < 0);
            if ((d > 0 && o->at > o->to) || (d < 0 && o->at < o->to)) o->at = o->to;
        }
        s16 l = o->wanted - o->light;
        o->light += l / 4 + (l > 0) - (l < 0);
        Put(h, i);
        Parts p = Of(h, i);
        p.icon->timer = p.tens->timer = p.ones->timer = left;
        if (p.glow) p.glow->timer = left;
    }
    if (s.row) {
        if (!--s.row) s.slot = SHOWN;
    } else if (s.slot) s.slot--;
}

/* All four come in when he finds one: it flies to its place among them. */
extern "C" void weapons_fly(s16 *x, s16 *y, int toX, int toY) {
    s32 i = toY != 0xC8 && toY != 0x98 && toY != 0x88 ? -1 : toY == 0xC8 ? (toX == 0x18 ? 0 : 2) : toX == 0x118 ? 3 : 1;
    if (i < 0 || !weapons_playing()) return;
    *x = LEFT + i * APART - g_viewMargin + (toY == 0x88 ? from[i].x : 0);
    *y = BOTTOM + g_viewMarginY + (toY == 0x88 ? from[i].y : 0);
}

extern "C" int weapons_shown(int *x, int *y) {
    s32 i = Chosen() - 1;
    if (!weapons_playing() || i < 0 || i >= KINDS || !s.row || !s.of[i].mine || g_pGameState->paused) return 0;
    *x = LEFT + s.of[i].at;
    *y = BOTTOM + s.of[i].below;
    return 1;
}
