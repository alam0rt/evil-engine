/* =============================================================================
 * shooter_map.c  --  maps for the shooter: checked, and made by chance
 * =============================================================================
 * They are canals (level-editor's canal.c) that go up: the start is at the bottom, the exit at the top.
 * ========================================================================== */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "editor.h"
#include "maps.h"
#include "modes.h"
#include "stage.h"

/* Where the disc has Finn seen from above, swimming down. */
enum { DOWN = 0x10bb5810, MONKEY = 0x004a981c, ROBOT = 0x222d9098, BLIMP = 0x12308128, MINE = 0x040a2110, KLOGG = 0x193ca112 };
enum { ORB = 0xe8628689, ARROWS = 0x8c30008c, PHOENIX = 0x9158a0f6, HAMSTER = 0xa9228088, ENEMA = 0x6a351094 };
static const ObjectKind k_kinds[] = {
    { SHIP_AIMS, 3, 0, -1, DOWN, -24, -24, 24, 24, "Red ship, aims" },
    { SHIP_FAN, 3, 0, -1, DOWN, -24, -24, 24, 24, "Green ship, a fan" },
    { SHIP_RING, 3, 0, -1, DOWN, -24, -24, 24, 24, "Violet ship, rings" },
    { SHIP_DIVES, 3, 0, -1, MONKEY, -21, -23, 21, 23, "Monkey, dives at him" },
    { SHIP_SPIRAL, 3, 0, -1, ROBOT, -35, -32, 35, 32, "Robot, spirals" },
    { SHIP_BOMBER, 3, 0, -1, BLIMP, -31, -21, 31, 21, "Blimp, drops bombs" },
    { SHIP_MINE, 3, 0, -1, MINE, -23, -23, 23, 23, "Mine that bursts" },
    { SHIP_BOSS, 3, 0, -1, KLOGG, -92, -58, 92, 58, "Klogg in his machine" },
    { GIFT_SHOTS, 3, 0, -1, ORB, -11, -11, 11, 11, "One more shot" },
    { GIFT_FAST, 3, 0, -1, ARROWS, -8, -16, 8, 16, "Shoots faster" },
    { GIFT_BIRDS, 3, 0, -1, PHOENIX, -20, -13, 20, 13, "Phoenix birds" },
    { GIFT_MEND, 3, 0, -1, HAMSTER, -14, -16, 14, 16, "One hit less" },
    { GIFT_BLAST, 3, 0, -1, ENEMA, -19, -17, 19, 17, "Clears the picture" },
};
enum { KINDS = sizeof(k_kinds) / sizeof(k_kinds[0]) };

/* Is there room for him in the middle of that tile? He is 20 pixels wide and 26 high. */
static int room(const Stage *s, int x, int y) {
    static const signed char k_at[5][2] = { { 0, 0 }, { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
    int i;
    for (i = 0; i < 5; i++) {
        int tx = x + k_at[i][0], ty = y + k_at[i][1];
        if (tx < 0 || ty < 0 || tx >= s->header.width || ty >= s->header.height || stage_kind_at(s, tx, ty)) return 0;
    }
    return 1;
}
/* Where he can get to. The picture never goes back, so neither can he: only up and to the sides. */
static unsigned char *way_up(const Stage *s, int x, int y) {
    int w = s->header.width, h = s->header.height, i;
    unsigned char *been = calloc((size_t)w * (size_t)h, 1);
    if (!room(s, x, y)) return been;
    been[y * w + x] = 1;
    for (; y >= 0; y--) {
        for (i = 1; i < w; i++) if (been[y * w + i - 1] && room(s, i, y)) been[y * w + i] = 1;
        for (i = w - 2; i >= 0; i--) if (been[y * w + i + 1] && room(s, i, y)) been[y * w + i] = 1;
        for (i = 0; y && i < w; i++) if (been[y * w + i] && room(s, i, y - 1)) been[(y - 1) * w + i] = 1;
    }
    return been;
}
static void check(const Stage *s, PlaySay say) {
    int w = s->header.width, h = s->header.height, x = s->header.startX, y = s->header.startY, i, tx, ty, exits = 0, near = 0, lost = 0, lostX = 0, lostY = 0;
    unsigned char *been;
    char text[100];
    if (!room(s, x, y)) { say(MAP_WRONG, x, y, "THE START IS NOT IN THE CANAL, OR TOO NEAR TO A WALL"); return; }
    been = way_up(s, x, y);
    for (i = 0; i < s->zoneCount; i++) {
        const StageZone *z = &s->zones[i];
        if (z->kind) continue;
        exits++;
        for (ty = z->t / 16; ty < z->b / 16; ty++) for (tx = z->l / 16; tx < z->r / 16; tx++) if (tx >= 0 && ty >= 0 && tx < w && ty < h) near |= been[ty * w + tx];
    }
    if (!exits) say(MAP_WRONG, -1, -1, "THERE IS NO EXIT: THE CANALS TOOL HAS ONE");
    else if (!near) {
        for (ty = 0; ty < h && !memchr(been + ty * w, 1, (size_t)w); ty++) { }
        for (tx = 0; tx < w - 1 && ty < h && !been[ty * w + tx]; tx++) { }
        say(MAP_WRONG, tx, ty, "THE CANAL HAS TO GO UP TO THE EXIT, AND NEVER DOWN: HERE IT ENDS");
    }
    for (i = 0; i < s->objectCount; i++) {
        const StageObject *o = &s->objects[i];
        tx = o->x / 16; ty = o->y / 16;
        if (tx < 0 || ty < 0 || tx >= w || ty >= h) { say(MAP_WRONG, -1, -1, "A THING IS OUTSIDE OF THE MAP"); continue; }
        if ((o->layer & 15) == 3 && o->type >= PLAY_THING) continue;     /* they fly over walls */
        if (!canal_thing(o)) { say(MAP_WRONG, tx, ty, "THIS THING ONLY WORKS WHERE HE IS ON FOOT"); continue; }
        if (!been[ty * w + tx] && o->type < 201) { lost++; lostX = tx; lostY = ty; }
    }
    if (lost) { snprintf(text, sizeof(text), "%d OF THE THINGS CANNOT BE REACHED", lost); say(MAP_ODD, lostX, lostY, text); }
    free(been);
}

/* ---- by chance ----------------------------------------------------------------- */

static unsigned s_seed;
static unsigned char *s_way;                /* where he can get to, on the map that is made */
static int roll(int n) { s_seed = s_seed * 1103515245u + 12345u; return n > 0 ? (int)((s_seed >> 16 & 0x7FFF) * (unsigned)n >> 15) : 0; }

static int put(Stage *s, int layer, int type, int x, int y) {
    StageObject o;
    const ObjectKind *k;
    memset(&o, 0, sizeof(o));
    o.type = (unsigned short)type;
    o.layer = (unsigned char)layer;
    if (type < PLAY_THING) {
        k = object_kind(&o);
        if (!k || x < 0 || y < 0 || x >= s->header.width * 16 || y >= s->header.height * 16 || !s_way[y / 16 * s->header.width + x / 16]) return -1;
    } else for (k = k_kinds; k->type != type; k++) { }
    if (s->objectCount >= MAP_THINGS || x < 32 || y < 32 || x >= s->header.width * 16 - 32) return -1;
    o.channel = k->channel;
    o.x = (short)x; o.y = (short)y;
    o.l = (short)(x + k->l); o.t = (short)(y + k->t); o.r = (short)(x + k->r); o.b = (short)(y + k->b);
    s->from[s->objectCount] = -1;
    s->objects[s->objectCount] = o;
    return s->objectCount++;
}
/* The middle of the water in that row of tiles. */
static int middle(const Stage *s, int ty) {
    int x, l = -1, r = -1, best = -1, from = 0;
    for (x = 0; x <= s->header.width; x++) {
        int wet = x < s->header.width && ty >= 0 && ty < s->header.height && !stage_kind_at(s, x, ty);
        if (wet && l < 0) l = x;
        if (!wet && l >= 0) { r = x; if (r - l > best) { best = r - l; from = l; } l = -1; }
    }
    return best < 0 ? s->header.width * 8 : from * 16 + best * 8;
}
static void swoop(Stage *s, int i, int w, int h, int speed) {
    MapPath p = { PATH_EIGHT, 0, 0, 0, 0, { { 0 } } };
    if (i < 0) return;
    p.shape = (short)(h ? PATH_EIGHT : PATH_ACROSS);
    p.w = (short)w; p.h = (short)h; p.speed = (short)speed;
    path_limit(&p);
    path_new(s, &s->objects[i], &p);
}
static void wave(Stage *s, int y, int hard, int far) {
    int x = middle(s, y / 16), how = roll(far > 60 ? 10 : far > 25 ? 8 : 5), i, n = 2 + hard;
    switch (how) {
    case 0:                                                     /* a wedge */
        for (i = 0; i < n + 1; i++) put(s, 3, SHIP_AIMS, x + (i & 1 ? 1 : -1) * (i + 1) / 2 * 44, y - (i + 1) / 2 * 34);
        break;
    case 1:                                                     /* one after the other, from side to side */
        for (i = 0; i < n; i++) swoop(s, put(s, 3, SHIP_AIMS, x, y - i * 60), 90, 0, 3);
        break;
    case 2:
        put(s, 3, SHIP_FAN, x, y);
        if (hard > 1) { put(s, 3, SHIP_AIMS, x - 80, y - 30); put(s, 3, SHIP_AIMS, x + 80, y - 30); }
        break;
    case 3:                                                     /* a flock */
        for (i = 0; i < n + 2; i++) put(s, 3, SHIP_DIVES, x + (i & 1 ? 1 : -1) * (30 + i * 14), y - i * 36);
        break;
    case 4:
        for (i = 0; i < n; i++) put(s, 3, SHIP_MINE, x + (i % 3 - 1) * 70, y - i * 40);
        put(s, 3, SHIP_AIMS, x, y - n * 40 - 30);
        break;
    case 5:
        put(s, 3, SHIP_BOMBER, x, y);
        if (hard > 1) put(s, 3, SHIP_DIVES, x, y - 90);
        break;
    case 6:
        put(s, 3, SHIP_FAN, x - 60, y);
        put(s, 3, SHIP_FAN, x + 60, y - 40);
        break;
    case 7:
        put(s, 3, SHIP_SPIRAL, x, y);
        break;
    case 8:
        swoop(s, put(s, 3, SHIP_RING, x, y), 80, 40, 2);
        break;
    default:
        put(s, 3, SHIP_RING, x, y);
        for (i = 0; i < n; i++) swoop(s, put(s, 3, SHIP_AIMS, x, y - 70 - i * 40), 100, 0, 4);
    }
}
/* Klogg's meetings: the last (0) at the top, the others as far from each other. */
static int klogg_at(const Stage *s, int i, int n) { return 480 + i * (s->header.height * 16 - 480) / n; }
static Stage *make(const MapRecipe *r) {
    Stage *s = map_new(r->base, r->part, r->width, r->height);
    int wide = r->width / CANAL, high = r->height / CANAL, cy, cx, i, y;
    static const short k_gifts[6] = { GIFT_SHOTS, GIFT_BIRDS, GIFT_MEND, GIFT_SHOTS, GIFT_BLAST, GIFT_FAST };
    int waves = 0, meetings = r->height < 160 ? 1 : r->height < 220 ? 2 : 3;
    double at, to, half = 3.0 - r->rough * 0.3;
    StageZone z = { 0 };
    if (!s) return NULL;
    strcpy(s->map.play, PLAY_SHOOTER);
    s_seed = (unsigned)r->seed * 2654435761u + 77;
    snprintf(s->map.key, sizeof(s->map.key), "%08x%08x", (unsigned)r->seed * 2654435761u + 1, (unsigned)r->seed * 40503u + (unsigned)r->height);
    at = to = wide / 2.0;
    for (cy = high - 2; cy >= 1; cy--) {
        double want = half + 0.4 * sin(cy * 0.7 + r->seed);
        int open = 0;
        for (i = 0; r->enemies && i < meetings; i++) open |= cy * CANAL * 16 > klogg_at(s, i, meetings) - 100 && cy * CANAL * 16 < klogg_at(s, i, meetings) + 330;
        if (open && want < 3.9) want = 3.9;             /* Klogg's machine is wide */
        if (cy < high - 7 && cy > 7 && !roll(4 - r->rough / 2)) to = 1 + half + (wide - 2 - 2 * half) * roll(1000) / 1000.0;
        if (cy <= 7) to = wide / 2.0;
        at += to - at > 0.5 ? 0.5 : to - at < -0.5 ? -0.5 : to - at;          /* never so far that he cannot follow */
        for (cx = 1; cx < wide - 1; cx++) if (fabs(cx + 0.5 - at) <= want) canal_set(s, cx, cy, 1);
    }
    canal_lay_all(s);
    s->header.startY = (short)(s->header.height - 14);
    s->header.startX = (short)(middle(s, s->header.startY) / 16);
    s_way = way_up(s, s->header.startX, s->header.startY);
    z.l = 0; z.r = (short)(s->header.width * 16);
    z.t = 0; z.b = (short)(4 * CANAL * 16);       /* he is in it when the picture stops, whatever he does */
    z.kind = 0;
    z.arg = 99;
    s->zones[0] = z;
    s->zoneFrom[0] = -1;
    s->zoneCount = 1;
    /* Something every four or five seconds, more and harder further up. */
    for (y = s->header.height * 16 - 480; r->enemies && y > 860; y -= 330 - r->enemies * 40 + roll(60)) {
        int near = 0;
        for (i = 0; i < meetings; i++) near |= y > klogg_at(s, i, meetings) - 60 && y < klogg_at(s, i, meetings) + 260;
        if (near) continue;                 /* he comes alone */
        int far = 100 - y * 100 / (s->header.height * 16);
        wave(s, y, r->enemies - 1 + far / 60, far);
        if (far > 8 && ++waves % 3 == 1) put(s, 3, k_gifts[waves / 3 % 6], middle(s, (y - 60) / 16), y - 60);
        if (roll(4) < r->treats) {
            int x = middle(s, (y - 110) / 16), bend = roll(3) - 1;
            for (i = -2; i <= 2; i++) put(s, 2, 2, x + i * bend * 14, y - 110 + i * 24);
        }
        if (far > 30 && roll(9) < r->treats) put(s, 2, 9, middle(s, (y - 170) / 16) + 40, y - 170);
    }
    if (r->enemies) {
        /* He makes off each time but the last. */
        put(s, 3, GIFT_MEND, middle(s, 48), 768);
        for (i = 0; i < meetings; i++) {
            y = klogg_at(s, i, meetings);
            put(s, 3, SHIP_BOSS, middle(s, y / 16), y);
            put(s, 3, i ? GIFT_SHOTS : GIFT_BIRDS, middle(s, (y + 250) / 16), y + 250);
        }
    }
    free(s_way);
    return s;
}

const PlayMode g_playShooter = { PLAY_SHOOTER, "Shooter", "FINN", 48, 240, k_kinds, KINDS, check, make };

/* ---- for tests: he flies by himself --------------------------------------------- */

int shooter_pilot(int held) {
    enum { UP = 0x1000, RIGHT = 0x2000, DOWNWARDS = 0x4000, LEFT = 0x8000, FIRE = 0x20 };
    static int how = -1;
    const Stage *s = map_used();
    const ShooterView *v = &g_shooter;
    int want = 0, to;
    if (how < 0) how = getenv("PORT_SHOOTER_PILOT") ? atoi(getenv("PORT_SHOOTER_PILOT")) : 0;
    if (!how || !s) return held;
    if (how == 2) return 0;
    to = middle(s, (v->y - 90) / 16);
    if (v->boss) to = v->x + v->bossX;                       /* under him */
    if (abs(v->giftX) < 130 && v->giftY > -150 && v->giftY < 20) to = v->x + v->giftX;
    if (v->x < to - 10) want |= RIGHT;
    if (v->x > to + 10) want |= LEFT;
    if (v->dy < 24 && v->dy > -70 && abs(v->dx) < 34) {      /* out of its way, to where there is room */
        want &= ~(LEFT | RIGHT);
        if (v->dx > 0) want |= v->left > 1 ? LEFT : RIGHT;
        else want |= v->right > 1 ? RIGHT : LEFT;
    }
    if (v->y - v->scroll > 196) want |= UP;
    if (v->y - v->scroll < 160) want |= DOWNWARDS;
    return want | FIRE;
}
