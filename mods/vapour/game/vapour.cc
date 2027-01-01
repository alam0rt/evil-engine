#include "game.hh"
#include "screen.hh"
#include "events.h"
#include "hud.hh"
#include "hud_groups.hh"
#include "asset_names.hh"
#include "map_air.h"
#include "vapour.h"

extern "C" const VapourPlace *vapour_guest(int level, int stage) __attribute__((weak));
extern "C" const VapourPlace *vapour_guest_mode(int level, int stage) __attribute__((weak));

/* Only remember the last placement. Never follow a saved entity pointer. */
struct Track {
    Entity *owner;
    short x, y, frame, top;
};
enum { MAX_TRACKS = 32, MAX_HIDDEN = 4, MAX_EVENTS = 4, BEFORE_KLAYMEN = 1000 };
struct Tracks {
    int count;
    Track list[MAX_TRACKS];
};
static Tracks tracks[2];
/* WIZZ layers 0 to 2 paint the vortex. Layer 3 carries the central rock. */
static void *mageSky;
static int storm, spell, spellX, spellY;
static Tracks *now, *last;
static VapourField fog;
static int camX, camY;
static const VapourPlace *place;
static void *hidden[MAX_HIDDEN];
static int hiddenCount;
int vapour_collect;
static int enabled, rains, lamps, lampsLevel;
static int groundLayer, groundDrawn;
static Drawable *ground;                /* the level's own layer, the last one behind Klaymen */
static Puff events[MAX_EVENTS];         /* in the level, until the next step        */
static int eventCount;

/* The memory of the last stage's layers and sprites is used again for others. */
static EvilAirMap map;
static int isMap;
static VapourPlace own;                 /* of a map that says itself what is in its air */
static void OwnPlace(const EvilAir *a, int level, int stage) {
    VapourPlace p = { (u8)level, (u8)stage, (u8)a->r, (u8)a->g, (u8)a->b, 1040, 0, 0, 0, 1, 0, 0,
                      { a->wind, (s16)-a->up, 0, 0, a->sway, a->swirl }, 1, a->fog, a->high, 0,
                      a->fogSize, (s16)(a->fogSpeed ? a->fogSpeed : -1), (s16)(a->stir ? a->stir : -1), (s16)(a->large ? a->large : -1), 0 };
    static const u8 grains[AIR_GRAINS] = { VAPOUR_NOTHING, VAPOUR_SNOW, VAPOUR_DUST, VAPOUR_EMBERS };
    p.grains = grains[a->grains];
    p.grainCount = a->grains ? a->count : 0;
    if (a->weather == AIR_WEATHER) p.wind.every = VAPOUR_WEATHER;
    else if (a->weather == AIR_GUSTS || a->sway) {
        p.wind.every = a->every * 50;
        p.wind.gust = a->weather == AIR_GUSTS ? a->gust : 0;
    }
    own = p;
    place = &own;
}
extern "C" void vapour_stage(int level, int stage) {
    isMap = evil_air_of && evil_air_of(level, stage, &map);
    if (isMap && map.air->own) {
        level = map.level;
        stage = map.part;
    }
    lake_stage(level, stage, isMap ? &map : 0);
    beams_stage(level, stage);
    halls_stage(isMap ? 0 : level, stage);
    lampsLevel = level;
    mageSky = 0;
    storm = spell = 0;
    hiddenCount = 0;
    enabled = 0;
    now = 0;
    ground = 0;
    eventCount = 0;
    place = 0;
    if (isMap && !map.air->own) {
        OwnPlace(map.air, level, stage);
        return;
    }
    for (int i = 0; i < vapour_placeCount; i++)
        if ((!vapour_places[i].level || vapour_places[i].level == level) && (!vapour_places[i].stage || vapour_places[i].stage == stage)) place = &vapour_places[i];
    const VapourPlace *guest = vapour_guest ? vapour_guest(level, stage) : 0;
    if (!guest && vapour_guest_mode) guest = vapour_guest_mode(level, stage);
    if (guest) place = guest;
    if (!place || place->fires || place->fog) {
        const VapourPlace *other = vapour_elsewhere(level, stage);
        if (other) place = other;
    }
}

extern "C" void vapour_layer(int number, void *grid, int among) {
    Drawable *d = (Drawable *)grid;
    if (!isMap && lampsLevel == 21 && number == 2) mageSky = grid;
    lake_layer(number, grid);
    halls_layer(number, grid);
    if (among && d->z < BEFORE_KLAYMEN && (!ground || d->z >= ground->z)) {
        ground = d;
        groundLayer = number;
    }
    int own = number;
    if (isMap && number < map.layers) number = map.from[number];
    beams_layer(isMap && !map.air->own ? 0xFF : number, own, grid);
    if (place && number < 32 && (place->hide >> number & 1) && hiddenCount < MAX_HIDDEN) hidden[hiddenCount++] = grid;
}

extern "C" void vapour_look(VapourGround *out) {
    GameState *g = g_pGameState;
    out->x = g->attributeArea.x;
    out->y = g->attributeArea.y;
    out->w = g->attributeArea.w;
    out->h = g->attributeArea.h;
    out->kinds = g->attributes;
    out->startX = g->spawnPoint.x;
    out->startY = g->spawnPoint.y;
    out->art = 0;
    if (ground) {
        LayerDef *d = g->level.Layer(groundLayer);
        out->artX = d->area.l;
        out->artY = d->area.t;
        out->artW = d->area.r;
        out->artH = d->area.b;
        out->art = g->level.Tilemap(groundLayer);
    }
}
extern "C" int vapour_height(int kind, int x) { return g_pGameState->SlopeHeight(kind, x); }

extern "C" int vapour_hides(void *grid) {
    if (lake_hides(grid) || beams_hides(grid) || halls_hides(grid)) return 1;
    if (enabled)
        for (int i = 0; i < hiddenCount; i++) if (hidden[i] == grid) return 1;
    return 0;
}

/* What happens once: how much air it sends down, which goes to both sides on the ground, and
 * how fast it blows away on all sides. */
extern "C" void evil_vapour_event(const EvilEvent *e) {
    int down = 0, burst = 0;
    if (!enabled || !place->among || eventCount == MAX_EVENTS) return;
    switch (e->what) {
    case EVIL_LAND: down = 4 + e->count; burst = 2 + e->count / 2; break;
    case EVIL_JUMP: case EVIL_BOUNCE: down = 8; break;
    case EVIL_HURT: burst = 5; break;
    case EVIL_ENEMY_BEATEN: burst = 8; break;
    case EVIL_USED:
        if (e->kind == EVIL_PHART_HEAD) burst = 8;
        if (e->kind == EVIL_UNIVERSE_ENEMA) burst = 18;
        break;
    default: break;
    }
    if (!down && !burst) return;
    Puff *p = &events[eventCount++];
    p->x = e->x;
    p->y = e->y - (down ? 10 : 20);
    p->dx = p->dy = 0;
    p->flap = down;
    p->burst = burst;
}

extern "C" const VapourField *vapour_air() { return enabled && now && place->among ? &fog : 0; }

extern "C" void vapour_begin(void *world) {
    GameState *g = g_pGameState;
    storm = mageSky && g && g == world && !g->demo && !g->deathShown && g->level.tileHeader && mage_storm_wanted();
    if (storm && !g->paused && spell) --spell;
    if (g && g == world && g->deathShown) {         /* only he is there, on black */
        enabled = rains = lamps = eventCount = 0;
        now = 0;
        vapour_collect = 0;
        return;
    }
    enabled = place && g && g == world && !evil_demo_plain(g->demo) && g->level.tileHeader;
    if (enabled) {
        fog.burning = place->fires && vapour_fire_wanted();
        fog.foggy = place->fog && vapour_fog_wanted(place->level);
        enabled = fog.burning || fog.foggy || ((place->grains == VAPOUR_MOTES || place->grains == VAPOUR_FINE) && beams_here()) || (place->grains == VAPOUR_POLLEN && vapour_also_wanted()) || (place == &own ? place->grains && vapour_also_wanted() : place->flakes ? vapour_also_wanted() : !place->fires && !place->fog && vapour_wanted(place->among));
        if (!g->paused) fog.liftCount = place->among ? lake_lifts(fog.lifts, &fog.liftWide) : 0;
        enabled |= fog.liftCount > 0;
    }
    rains = g && g == world && !g->paused && lake_rains();
    if (rains) lake_dry();
    lamps = g && g == world && g->level.tileHeader && lamps_begin(lampsLevel, g->frame, g->paused);
    int beams = g && g == world && beams_here();
    if (beams && !g->paused) beams_begin();
    vapour_collect = (enabled || rains || lamps || beams || storm) && !(g && g->paused);
    if (!enabled) {
        eventCount = 0;
        now = 0;
        return;
    }
    if (g->paused) return;
    if (vapour_test_counters() && (g->frame & 31) == 0)
        for (int i = HUD_CLAY; i <= HUD_WILLIES; i++) g->hud->Send(EV_COUNTER, i, 0);
    last = now;
    now = now == tracks ? tracks + 1 : tracks;
    now->count = 0;
    if (g->frame != fog.time + 1) last = 0;
    fog.time = g->frame;
    camX = g->camX;
    camY = g->camY;
    int pace = place->pace && !place->among ? place->pace : 100;
    fog.x = camX * pace / 100;
    fog.y = camY * pace / 100;
    fog.clock = pace == 100 ? fog.time << 8 : fog.clock + pace * 256 / 100;
    int lit = !place->fog || fog.foggy;
    fog.r = lit ? place->r : 0;
    fog.g = lit ? place->g : 0;
    fog.b = lit ? place->b : 0;
    fog.place = place;
    fog.lit[0] = g->tint[0];
    fog.lit[1] = g->tint[1];
    fog.lit[2] = g->tint[2];
    fog.windX = fog.windY = 0;
    if (place->among) vapour_wind(&place->wind, g->frame, &fog.windX, &fog.windY);
    fog.fireCount = 0;
    fog.insideCount = 0;
    fog.count = 0;
    for (int i = 0; i < eventCount; i++) {
        Puff *p = &fog.puffs[fog.count++];
        *p = events[i];
        p->x -= camX;
        p->y -= camY;
    }
    eventCount = 0;
}

/* Is it really there? Its own place says so: it is one in the level, as it is or with a scale. The HUD, a pickup on its way
 * to its counter, and Klaymen when he dies in the middle of the picture add the camera to theirs, each in
 * its own way, also in mods. */
static int Sideways(Entity *e) { return e->parallax == 0x10000 && (!e->xform || e->xform == (CoordFn)&Placed::ScaleX); }
static int InLevel(Entity *e) {
    if (!Sideways(e) || e->parallaxY != 0x10000) return 0;
    if (e->yform && e->yform != (CoordFn)&Placed::ScaleY) return 0;
    for (int i = 0; i < vapour_shownCount; i++) if (vapour_shown[i] == e->spriteId) return 0;
    return 1;
}

/* A flame stands still, but not the air above it. The Boiler's large jets go up and down with the screen, which they fill. */
static void Burns(Entity *e) {
    if (!Sideways(e)) return;
    for (int i = 0; i < vapour_fireCount; i++) {
        const VapourFire *f = &vapour_fires[i];
        if (f->sprite != e->spriteId || e->frame < f->first || e->frame > f->last || fog.fireCount == MAX_FIRES) continue;
        int left = e->flipX ? -e->box.l - e->box.r : e->box.l, top = e->flipY ? -e->box.t - e->box.b : e->box.t;
        Fire *to = &fog.fires[fog.fireCount++];
        to->x = e->WorldX() - camX + (left * (e->scaleX >> 8) >> 8);
        to->y = e->WorldY() - camY + (top * (e->scaleY >> 8) >> 8);
        to->w = e->box.r * (e->scaleX >> 8) >> 8;
        to->h = e->box.b * (e->scaleY >> 8) >> 8;
        to->heat = f->heat;
        to->soot = f->soot;
        to->up = f->up;
        to->part = f->part;
    }
}

/* Where on the screen its picture is. */
static void Place(Entity *e) {
    int left = e->flipX ? -e->box.l - e->box.r : e->box.l, top = e->flipY ? -e->box.t - e->box.b : e->box.t;
    int x = e->WorldX() - g_pGameState->camX + (left * (e->scaleX >> 8) >> 8), y = e->WorldY() - g_pGameState->camY + (top * (e->scaleY >> 8) >> 8);
    int w = e->box.r * (e->scaleX >> 8) >> 8, h = e->box.b * (e->scaleY >> 8) >> 8;
    if (rains) lake_body(x, y, w, h);
    if (!enabled) return;
    for (int i = 0; i < fog.liftCount && fog.insideCount < MAX_INSIDE; i++) {
        if (x > fog.lifts[i] + 2 * fog.liftWide + 12 || x + w < fog.lifts[i] - 2 * fog.liftWide - 12 || w < 6 || h < 6 || w > 120 || h > 120) continue;
        Inside &in = fog.inside[fog.insideCount++];
        in.x = x;
        in.y = y;
        in.w = w;
        in.h = h;
    }
}

extern "C" void vapour_sprite(void *entity) {
    Entity *e = (Entity *)entity;
    if (storm && e->spriteId == SPR_BOSS_WIZARD_ATTACK_LIGHTNING_01 && e->frame < 15) {
        spell = 24;
        int left = e->flipX ? -e->box.l - e->box.r : e->box.l;
        spellX = e->WorldX() + ((left + e->box.r / 2) * (e->scaleX >> 8) >> 8);
        spellY = e->WorldY() + ((e->box.t + e->box.b / 2) * (e->scaleY >> 8) >> 8);
    }
    int inLevel = InLevel(e);
    if (inLevel && (rains || (enabled && fog.liftCount))) Place(e);
    if (lamps && (inLevel || (e->spriteId == SPR_OBJECT_FIRE_WALL && Sideways(e)))) lamps_see(e);    /* that one goes up and down with the screen */
    if (inLevel && beams_here()) beams_see(e);
    if (!enabled || !now) return;
    if (fog.burning) Burns(e);
    if (!inLevel) return;
    const VapourCue *cue = 0;
    for (int c = 0; c < place->cueCount; c++) if (place->cues[c].sprite == e->spriteId) cue = &place->cues[c];
    if ((cue && cue->frame == VAPOUR_CALM) || now->count == MAX_TRACKS || fog.count == MAX_PUFFS) return;
    Track *t = &now->list[now->count++];
    t->owner = e;
    t->x = e->WorldX();
    t->y = e->WorldY();
    t->frame = e->frame;
    t->top = e->box.t;
    if (!last) return;
    for (int i = 0; i < last->count; i++) {
        Track *old = &last->list[i];
        if (old->owner != e) continue;
        int dx = t->x - old->x, dy = t->y - old->y;
        if (dx < -24 || dx > 24 || dy < -24 || dy > 24) return;
        /* Only on entry, even when a picture is held for several steps. */
        int flap = 0;
        if (cue && t->frame != old->frame && (cue->frame == VAPOUR_DROPS ? t->top > old->top + 3 : t->frame == cue->frame))
            flap = cue->down;
        if (!flap && !dx && !dy) return;
        Puff *p = &fog.puffs[fog.count++];
        p->x = t->x - camX;
        p->y = t->y - camY + (((e->box.t + e->box.b / 2) * e->baseScaleY) >> 16);
        if (flap) p->y -= (cue->lift * e->baseScaleY) >> 16;
        p->dx = dx;
        p->dy = dy;
        p->flap = flap;
        p->burst = 0;
        return;
    }
}

extern "C" int vapour_depth(void *world) {
    vapour_collect = 0;
    return enabled && world == g_pGameState && now ? place->depth : 0;
}

/* Behind Klaymen, and before the ground: what is queued first is drawn last. */
extern "C" void vapour_before(void *grid) {
    if (grid && grid == ground) lake_ground();
    halls_draw(grid);
    if (storm && grid == mageSky) {
        GameState *g = g_pGameState;
        mage_draw(g->paused ? g->pausedFrame : g->frame, spell, spellX - g->camX, spellY - g->camY,
                  SCREEN->frame->ot, SCREEN->buffer);
    }
    if (!enabled || !now || grid != ground || !place->among) return;
    groundDrawn = 1;
    vapour_front(&fog, SCREEN->frame->ot, SCREEN->buffer);
}

extern "C" void vapour_lit(void *world, void *item) {
    if (world == g_pGameState) lake_tone(item);
    if (world == g_pGameState) lake_front(item);
    if (world == g_pGameState) beams_before(item, ground);
    if (lamps && world == g_pGameState) lamps_before(item, ground);
}

extern "C" void vapour_draw() {
    /* While he is made of clay again the level is not there, and so is its air. */
    if (place->among && !groundDrawn) return;
    groundDrawn = 0;
    vapour_render(&fog, SCREEN->frame->ot, SCREEN->buffer);
}
