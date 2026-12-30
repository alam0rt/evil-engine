/* Maps that are not on the disc, see include/own_stage.h. */
#include "game.hh"
#include "assets.h"
#include "own_stage.h"

extern "C" char *getenv(const char *);
extern "C" int atoi(const char *);

enum { MOST = 4 };
static const OwnStage *stages[MOST];
static s32 count;
static const OwnStage *here;

extern "C" void own_remember(const OwnStage *s) { if (count < MOST) stages[count++] = s; }
static const OwnStage *Playing(LevelData *level) { return here && level->Level() == here->number ? here : 0; }
/* After it the game goes on to a level of the disc, without own_seek(). */
extern "C" int own_stage_here() { return g_pGameState && Playing(&g_pGameState->level) ? here->number : 0; }

extern "C" void own_seek(u8 *level, u8 *oneBack, u8 *withMovie) {
    here = 0;
    for (s32 i = 0; i < count; i++) {
        if (stages[i]->number != *level) continue;
        if (stages[i]->data()) here = stages[i];
        *level = stages[i]->host;           /* without its film and loading picture */
        *oneBack = *withMovie = 0;
        return;
    }
}
extern "C" int own_level(int level) { return here && level == here->host ? here->number : level; }
extern "C" char *own_id(int level, char *id) { return here && level == here->host ? (char *)here->id : id; }
extern "C" void own_song(u8 *level, int *stage) {
    for (s32 i = 0; i < count; i++) if (stages[i]->number == *level) {
        *level = stages[i]->songLevel;
        *stage = stages[i]->songStage;
        return;
    }
}

/* The layer with their data. */
static const OwnData *s_data;
extern "C" int own_place(const EvilPlace *at) {
    s_data = at->stage && here && at->level == here->number ? here->data() : 0;
    return s_data != 0;
}
extern "C" int own_asset(int number, EvilAsset *a) {
    switch (number) {
    case EVIL_TILE_HEADER: a->data = s_data->header; break;
    case EVIL_TILEMAPS: a->data = s_data->tilemaps; break;
    case EVIL_LAYERS: a->data = s_data->layers; break;
    case EVIL_GROUND: a->data = s_data->kinds; break;
    case EVIL_OBJECTS: a->data = s_data->objects; break;
    case EVIL_ZONES: a->data = s_data->zones; break;
    case EVIL_TILE_PIXELS: a->data = s_data->pixels; break;
    case EVIL_TILE_PALETTES: a->data = s_data->tilePalettes; break;
    case EVIL_TILE_FLAGS: a->data = s_data->tileFlags; break;
    case EVIL_PALETTES: a->data = s_data->palettes; break;
    case EVIL_PALETTE_MOTION: a->data = s_data->paletteMotion; break;
    case EVIL_SPRITES: a->data = s_data->sprites; break;
    case EVIL_MOVING_TILES: a->data = 0; break;
    case EVIL_PATHS: a->data = s_data->walls; break;
    case EVIL_SWITCH_MAPS: a->data = s_data->paths; break;
    case EVIL_TEXTURE_PAGES:
        if (!s_data->pages) return 0;
        a->data = s_data->pages;
        break;
    case EVIL_SOUND_SETTINGS:
        if (!s_data->sounds) return 0;
        a->data = s_data->soundSettings;
        break;
    case EVIL_SOUNDS:
        if (!s_data->sounds) return 0;
        a->data = s_data->sounds;
        a->size = s_data->soundsSize;
        break;
    default: return 0;
    }
    return 1;
}
extern "C" void own_begun() {
    /* PORT_SEED=1: every level begins with the same chance, to compare a map with its stage. */
    if (const char *seed = getenv("PORT_SEED")) srand(atoi(seed));
    const OwnStage *s = Playing(&g_pGameState->level);
    if (s && s->begun) s->begun();
}
