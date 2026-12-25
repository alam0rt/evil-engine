/* =============================================================================
 * own_files.h  --  pictures, sounds and tiles from folders instead of the disc
 * =============================================================================
 * README.md says how the folders look. Each folder is a layer over the disc (assets.h). Only what
 * the disc has there can be replaced, with the same size: nothing here may change how the game plays.
 * ========================================================================== */
#ifndef OWN_FILES_H
#define OWN_FILES_H
#ifdef __cplusplus
extern "C" {
#endif

/* ---- for patches.py and game/own_saved.cc ----------------------------------- */
extern int g_ownSaved;                      /* in this step there are new pictures in the memory of a sprite */
int  own_saved(const void *pixels);         /* ... of this one? */
void own_saved_shared(unsigned id);         /* the sprites that are kept in video memory: put it there again */

/* ---- folders.c ---------------------------------------------------------------- */
int  own_on(void);
void own_folders_read(void);                /* looks again what there is */
int  own_folder_count(void);                /* the last one goes first */
const char *own_folder(int i);
const char *own_folder_name(int i);         /* for messages */
/* The file or folder of an asset, "sprites" and its number: from the highest folder that has it; 0 = none. */
const char *own_find(const char *kind, unsigned id);
/* tiles/SCIE-1.png, or with the mark of these tiles behind it: from the highest folder that has it. mark = 0: any */
const char *own_find_sheet(const char *stage, unsigned mark);
/* "stages", "SCIE-1.txt", likewise */
const char *own_find_file(const char *kind, const char *name);
void own_say(const char *path, const char *why);    /* why a file is left out; each only once */
/* Changes when a file does; 0 = not there. */
unsigned own_stamp(const char *path);
int  own_take_pack(const char *path);       /* a ZIP that was dropped: 1 = it was one */

/* ---- the assets --------------------------------------------------------------- */
struct EvilPlace;
struct EvilAsset;
void *own_sprite(unsigned id, void *below);
void  own_sprites_look(void);               /* were pictures saved? a few times a second */
int   own_tiles_place(const struct EvilPlace *at);
int   own_tiles_asset(int number, struct EvilAsset *a);
void  own_sounds_place(int stage);
int   own_sounds_asset(int number, struct EvilAsset *a);
int   own_export(const char *to, const char *from);     /* all that is on the disc, or on one of the library; 0 = could not */
extern int g_ownRelease;                    /* the disc it is reading; -1 = the one that is played */
const char *own_asset_name(unsigned id);    /* or 0 */

#ifdef __cplusplus
}
#endif
#endif
