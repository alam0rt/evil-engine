/* What was loaded goes through the layers, see include/assets.h. */
#include "game.hh"
#include "assets.h"

static void Ask(int number, void **data, u32 *size) {
    EvilAsset a;
    a.data = *data;
    a.size = size ? *size : 0;
    evil_asset(number, &a);
    *data = a.data;
    if (size) *size = a.size;
}
#define ASK(number, what) Ask(number, (void **)&level->what, 0)
#define ASK_SIZED(number, what, size) Ask(number, (void **)&level->what, (u32 *)&level->size)

static u8 Begin(LevelData *level, int stage, int map) {
    EvilPlace at;
    at.id = level->Id();
    if (!at.id) return 0;                   /* a page of results: no level */
    at.level = level->Level();
    at.stage = stage;
    at.map = map;
    return evil_place(&at) != 0;
}

/* At the end of LevelData::LoadLevel: what all of its stages use. */
extern "C" void evil_level_loaded(void *data) {
    LevelData *level = (LevelData *)data;
    if (!Begin(level, 0, 0)) return;
    ASK(EVIL_SPRITES, sprites);
    ASK(EVIL_SOUND_SETTINGS, palette);
    ASK_SIZED(EVIL_SOUNDS, sounds, soundsSize);
}

/* At the end of LevelData::LoadStage, so twice for each stage. */
extern "C" void evil_stage_loaded(void *data) {
    LevelData *level = (LevelData *)data;
    if (!level->stage || !Begin(level, level->stage, level->tileHeader && level->tilemaps)) return;
    ASK(EVIL_TILE_HEADER, tileHeader);
    ASK(EVIL_TEXTURE_PAGES, texturePages);
    ASK(EVIL_TILEMAPS, tilemaps);
    ASK(EVIL_LAYERS, layers);
    ASK(EVIL_TILE_PIXELS, tilePixels);
    ASK(EVIL_TILE_PALETTES, tilePalettes);
    ASK(EVIL_TILE_FLAGS, tileFlags);
    ASK(EVIL_MOVING_TILES, movingTiles);
    ASK(EVIL_PALETTES, palettes);
    ASK(EVIL_PALETTE_MOTION, paletteAnims);
    ASK(EVIL_GROUND, tileKinds);
    ASK(EVIL_OBJECTS, objects);
    ASK(EVIL_ZONES, zones);
    ASK(EVIL_SWITCH_MAPS, switchMaps);
    ASK(EVIL_PATHS, paths);
    ASK_SIZED(EVIL_SPRITES, stageSprites, stageSpritesSize);
    ASK(EVIL_SOUND_SETTINGS, stagePalette);
    ASK_SIZED(EVIL_SOUNDS, stageSounds, stageSoundsSize);
    ASK_SIZED(EVIL_DEMO, demo, demoSize);
}
