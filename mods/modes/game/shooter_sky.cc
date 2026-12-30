/*
 * What is behind the shooter's canal: he climbs from the clouds of an evening storm to the stars, which is the way
 * of FREE FALL (mods/atmosphere) the other way round. By the height in the map alone, and never by chance.
 *
 * Whole numbers, and few pieces: about 50 at once, all from pictures that are on the disc.
 *
 * @symbol _vt.10ShooterSky ShooterSky_vtable
 * @symbol Draw__10ShooterSky ShooterSky_Draw
 */
#include "game.hh"
#include "asset_names.hh"
#include "effects.hh"
#include "screen.hh"
#include "drawings.hh"
#include "modes.h"
#if __has_include("vapour.h")               /* a build may be without that mod */
#include "vapour.h"
#define HAS_VAPOUR
#endif

extern "C" { s16 Sine(u8 a); int strcmp(const char *, const char *); }

/* At so much of the way up (of 256): the colour at the top of the picture and at the bottom, and of the light in the air. */
struct Height { s16 up; u8 top[3], bottom[3], light[3]; };
static const Height heights[] = {
    { 0, { 26, 18, 42 }, { 92, 48, 40 }, { 44, 26, 30 } },          /* the clouds, and the evening below them */
    { 60, { 16, 18, 52 }, { 62, 38, 62 }, { 34, 26, 44 } },
    { 120, { 5, 9, 34 }, { 20, 30, 76 }, { 14, 26, 44 } },          /* the blue edge of the air */
    { 180, { 2, 2, 10 }, { 6, 8, 30 }, { 9, 16, 34 } },             /* dust between the stars */
    { 256, { 10, 2, 22 }, { 34, 6, 30 }, { 40, 10, 34 } },
};
enum { HEIGHTS = sizeof(heights) / sizeof(heights[0]) };
static s32 up;
static s32 Part(s32 v, s32 a, s32 b) { return v <= a ? 0 : v >= b ? 256 : (v - a) * 256 / (b - a); }
static void Mix(s32 which, u8 *out) {
    s32 i = 1;
    while (i < HEIGHTS - 1 && up > heights[i].up) i++;
    const u8 *a = which == 0 ? heights[i - 1].top : which == 1 ? heights[i - 1].bottom : heights[i - 1].light;
    const u8 *b = which == 0 ? heights[i].top : which == 1 ? heights[i].bottom : heights[i].light;
    s32 part = Part(up, heights[i - 1].up, heights[i].up);
    for (s32 c = 0; c < 3; c++) out[c] = a[c] + (b[c] - a[c]) * part / 256;
}

/* Moons: at what part of the way they pass the middle, how large (256 = as on the disc, and never more: its pixels would be larger too), how fast (256 = as the walls). */
struct Moon { s16 up, x, size, pace; u8 r, g, b; };
static const Moon moons[] = {
    { 150, 236, 256, 40, 66, 84, 110 }, { 196, 90, 256, 52, 90, 66, 120 }, { 238, 250, 200, 34, 120, 76, 58 }, { 186, 170, 90, 14, 96, 96, 104 }, { 226, 120, 60, 10, 80, 70, 110 },
};
enum { MOONS = sizeof(moons) / sizeof(moons[0]), STARS = 42 };
static Entity *moon;

struct ShooterSky : Drawable {
    ShooterSky() : Drawable(100) { visible = 0; }       /* behind the canal's walls, which are at 250 */
    void Draw();
};
static ShooterSky sky;

static u32 Mess(u32 n) { n = n * 2654435761u; n ^= n >> 15; return n * 1664525u >> 8; }
/* The rest of v by most, also for what is below 0. */
static s32 Round(s32 v, s32 most) { v %= most; return v < 0 ? v + most : v; }
static void Dot(s32 x, s32 y, s32 w, s32 h, s32 r, s32 g, s32 b) {
    PolyF4 *p = SCREEN->NewQuad();
    setlen(p, 5);
    p->code = 0x28;
    p->r0 = r; p->g0 = g; p->b0 = b;
    p->x0 = p->x2 = x; p->x1 = p->x3 = x + w;
    p->y0 = p->y1 = y; p->y2 = p->y3 = y + h;
    ADD(p);
}

void ShooterSky::Draw() {
    GameState *g = g_pGameState;
    s32 wide = SCREEN->w + 2 * g_shooter.wider, high = SCREEN->h + 2 * g_shooter.higher, l = -g_shooter.wider, t = -g_shooter.higher;
    s32 most = g->levelBottom - SCREEN->h;
    u8 a[3], b[3];
    up = most > 0 ? 256 - (g->camY << 8) / most : 0;
    if (up < 0) up = 0;
    Mix(0, a);
    Mix(1, b);
    /* Lightning far away, down in the clouds. */
    s32 t0 = g->frame % 331, flash = up < 90 && (t0 < 3 || (t0 > 6 && t0 < 10)) ? 40 : 0;
    /* What is added last is drawn first. */
    if (moon && moon->ctx) {
        SpriteContext *c = moon->ctx;
        for (s32 i = 0; i < MOONS; i++) {
            const Moon *m = &moons[i];
            s32 y = SCREEN->h / 2 - ((g->camY - (256 - m->up) * most / 256) * m->pace >> 8), size = 28 * m->size >> 8;
            if (y < t - size || y > t + high + size) continue;
            c->visible = 1;
            c->shaded = 1;
            c->sx = c->sy = m->size << 8;
            c->drawX = m->x - size - ((g->camX - 200) * m->pace >> 8);
            c->drawY = y - size;
            c->SetColour(m->r, m->g, m->b);
            c->angle = 0;
            c->SpriteContext::Draw();
            /* It is flat where it stood: the same once more behind it, upside down, makes it round. */
            c->pivotX = c->drawX + size;
            c->pivotY = c->drawY + size + (m->size >> 8);
            c->angle = 0x800;
            c->SpriteContext::Draw();
        }
        c->visible = 0;
    }
    s32 seen = Part(up, 70, 170);
    for (s32 i = 0; i < STARS && seen; i++) {
        s32 far = i % 3, pace = far == 0 ? 16 : far == 1 ? 40 : 84;
        u32 n = Mess(i + 1);
        s32 x = l + Round((n & 1023) - (g->camX * pace >> 8), wide), y = t + Round((n >> 10 & 1023) - (g->camY * pace >> 8), high);
        s32 light = (far == 0 ? 70 : far == 1 ? 120 : 190) * seen >> 8;
        light = light * (200 + (Sine(g->frame * 2 + n) * 56 >> 8)) >> 8;
        Dot(x, y, far == 2 ? 2 : 1, far == 2 ? 2 : 1, light, n & 1 ? light : light * 3 / 4, n & 2 ? light : light * 7 / 8);
    }
    PolyG4 *p = SCREEN->NewShadedQuad();
    setlen(p, 8);
    p->code = 0x38;
    p->r0 = p->r1 = a[0] + flash; p->g0 = p->g1 = a[1] + flash; p->b0 = p->b1 = a[2] + flash;
    p->r2 = p->r3 = b[0] + flash; p->g2 = p->g3 = b[1] + flash; p->b2 = p->b3 = b[2] + flash;
    p->x0 = p->x2 = l; p->x1 = p->x3 = l + wide;
    p->y0 = p->y1 = t; p->y2 = p->y3 = t + high;
    ADD(p);
}
extern "C" {
void ShooterSky_Draw(void *);
PsxVtableEntry ShooterSky_vtable[] = { { 0, 0, 0 }, { 0, 0, (void *)ShooterSky_Draw } };
}

extern "C" void shooter_sky_begin() {
    moon = (Entity *)shooter_model(SPR_OBJECT_LEVEL_EXIT_BALL_IDLE, 1);
}

#ifdef HAS_VAPOUR
/* The light of Soar Head's mist, as in FREE FALL. */
static VapourPlace air;
extern "C" const VapourPlace *vapour_guest_mode(int level, int stage) {
    if (strcmp(own_play(), PLAY_SHOOTER)) return 0;
    air.level = level;
    air.stage = stage;
    air.depth = 240;                        /* before the moons, behind the walls */
    air.pace = 40;
    air.stir = -1;
    up = 0;
    Mix(2, &air.r);
    return &air;
}
static void Light() { Mix(2, &air.r); }
#else
static void Light() { }
#endif
extern "C" void shooter_sky_show() {
    GameState *g = g_pGameState;
    if (!IsDrawn(g, &sky)) g->AddDrawing(&sky);
    sky.visible = 1;
    Light();
}
