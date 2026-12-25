/* =============================================================================
 * assets.h  --  what the game gets when it asks for something on the disc
 * =============================================================================
 * The game asks for a part of a stage or of a level by its number, and for a sprite by its 32-bit
 * one. What the disc has goes through the layers of the mods, from the lowest to the highest, and
 * each may put something else in its place; so the highest that has something wins.
 *
 *     disc (each language as port/spec/language.c mixes them)
 *     EVIL_FROM_MOD        made by a mod's code
 *     EVIL_FROM_FOLDER     the player's files, and mods that are only data
 *     EVIL_FROM_MAP        a map that is not on the disc
 *     EVIL_FROM_EDITOR     a changed stage
 *
 * A mod lists its layers in EvilMod.layers. Of the same height, a later mod is higher.
 *
 * What a layer gives has the form it has on the disc, and is its own memory: never the game's
 * heap, or there is less room in it and the game goes differently. It has to stay until the next
 * stage is loaded, a sprite for ever: the game keeps pointers into it.
 *
 * A stage is loaded in two halves into the same memory: first the tiles, which go to video memory
 * at once, then the map. The layers are asked after each.
 *
 * PORT_LOG_ASSETS=1 logs who gave what.
 * ========================================================================== */
#ifndef EVIL_ASSETS_H
#define EVIL_ASSETS_H
#ifdef __cplusplus
extern "C" {
#endif

enum { EVIL_FROM_MOD, EVIL_FROM_FOLDER, EVIL_FROM_MAP, EVIL_FROM_EDITOR };

enum {                              /* what the disc calls them; src/cxx/level_data.cc */
    EVIL_TILE_HEADER = 100, EVIL_TEXTURE_PAGES = 101, EVIL_TILEMAPS = 200, EVIL_LAYERS = 201,
    EVIL_TILE_PIXELS = 300, EVIL_TILE_PALETTES = 301, EVIL_TILE_FLAGS = 302, EVIL_MOVING_TILES = 303,
    EVIL_PALETTES = 400, EVIL_PALETTE_MOTION = 401, EVIL_GROUND = 500, EVIL_OBJECTS = 501, EVIL_ZONES = 502,
    EVIL_SWITCH_MAPS = 503, EVIL_PATHS = 504, EVIL_SPRITES = 600, EVIL_SOUNDS = 601, EVIL_SOUND_SETTINGS = 602,
    EVIL_DEMO = 700
};

typedef struct EvilPlace {
    const char *id;                 /* of the level, "SCIE" */
    int level, stage;               /* its number; the stage from 1, or 0 for what all of its stages use */
    int map;                        /* 1 = the half with the map is there, 0 = the one with the tiles */
} EvilPlace;

typedef struct EvilAsset { void *data; unsigned size; } EvilAsset;      /* size: only for 600, 601 and 700 */

typedef struct EvilLayer {
    const char *name;               /* for the log */
    int height;                     /* EVIL_FROM_... */
    /* Something is being loaded: does the layer have anything for it? Only then is asset() called, right after. */
    int (*place)(const EvilPlace *at);
    /* What there is so far (data = 0: nothing). 1 = it was changed, also to nothing. In the order of
     * game/assets.cc, the settings of the sounds before the sounds. */
    int (*asset)(int number, EvilAsset *a);
    /* The same for a sprite; 0 = nothing from here. below = 0: the level has none of this number. The game goes
     * by that when it chooses what to do, so what is only for the looks does not add any. */
    void *(*sprite)(unsigned id, void *below);
} EvilLayer;

/* ---- between ../patches.py, game/assets.cc and pc/assets.c ------------------ */
void  evil_level_loaded(void *levelData);
void  evil_stage_loaded(void *levelData);
void *evil_sprite(unsigned id);
void *evil_disc_sprite(unsigned id);        /* the game's own search */
int   evil_place(const EvilPlace *at);      /* 1 = some layer has something */
void  evil_asset(int number, EvilAsset *a);

#ifdef __cplusplus
}
#endif
#endif
