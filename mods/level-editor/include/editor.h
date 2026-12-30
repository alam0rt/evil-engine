/* editor.h  --  the level editor (F8). See mods/README.md. */
#ifndef PORT_EDITOR_H
#define PORT_EDITOR_H
#ifdef __cplusplus
extern "C" {
#endif

/* editor.c: runs until the player goes back to the game or closes the window. */
void port_editor_run(void);
int  port_editor_started(int level, int stage);     /* 1 = this one was the last that it started */
void port_editor_maps(const char *path);
/* game/editor_game.cc: the map of map_use, as a custom game */
void port_map_start(void);
/* Keeps changes that were not saved when the program ends. */
void port_editor_rescue(void);

/* game/editor_game.cc */
int  port_editor_where(char *id, int *stage, int *x, int *y);
void port_editor_start(int number, int stage);
int  port_editor_slope(int kind, int x);        /* how high the ground is in a tile */
void port_list_objects(void);

/* object_list.c, made by tools/gen_object_catalog.py */
typedef struct ObjectKind {
    unsigned short type;
    unsigned char layer, channel;
    int group;                                  /* -1 = any */
    unsigned sprite;                            /* 0 = none seen */
    short l, t, r, b;                           /* where it is made, about its position */
    const char *name;
} ObjectKind;
/* Every sprite that a kind of thing asks for (object_sprites.c), for maps where its level has none of them. */
typedef struct ObjectSprite { unsigned char layer; unsigned short type; unsigned sprite; } ObjectSprite;
extern const ObjectSprite g_objectSprites[];
extern const int g_objectSpriteCount;

struct StageObject;
const ObjectKind *object_kind(const struct StageObject *o);      /* editor.c; or 0 */
extern const ObjectKind g_objectKinds[];
extern const int g_objectKindCount;
int  kind_count(void);                          /* those, and what the modes add: play_mode.h */
const ObjectKind *kind_at(int i);

#ifdef __cplusplus
}
#endif
#endif
