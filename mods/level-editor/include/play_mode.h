/* =============================================================================
 * play_mode.h  --  other ways to play a map
 * =============================================================================
 * Usually a map is played like the level it is made of: on foot, or with Finn. "map play shooter"
 * in its file says something else. Each such mode is one PlayMode, which its mod adds in a constructor; the
 * editor then offers it, checks its maps and makes some by chance. What happens in the game is up to the mod: own_play()
 * says which one is played (mods/modes has the hook where the player is made).
 *
 * A map with a mode is format 2. A version that knows no modes, or not this one, says so and does not open it.
 * ========================================================================== */
#ifndef PLAY_MODE_H
#define PLAY_MODE_H
#ifdef __cplusplus
extern "C" {
#endif

enum { PLAY_WORD = 12, PLAY_MODES = 8, PLAY_THING = 100, PLAY_TREAT = 150 };  /* things of a mode are in layer 3, from PLAY_THING on; from PLAY_TREAT on they do him good */
struct Stage;
struct MapRecipe;
struct ObjectKind;
typedef void (*PlaySay)(int how, int x, int y, const char *text);       /* MAP_WRONG .., a tile or -1, in capitals */
typedef struct PlayMode {
    const char *word;                       /* in the file: small letters, shorter than PLAY_WORD */
    const char *name;                       /* for the player */
    const char *base;                       /* the only level its maps can be made of, or 0 */
    int  width, height;                     /* a map of it, to begin with */
    const struct ObjectKind *kinds;         /* what only it has */
    int  kindCount;
    void (*check)(const struct Stage *map, PlaySay say);    /* instead of the usual one */
    struct Stage *(*make)(const struct MapRecipe *r);       /* by chance */
} PlayMode;
void play_mode_add(const PlayMode *m);      /* it has to stay */
int  play_mode_count(void);
const PlayMode *play_mode_at(int i);
const PlayMode *play_mode_named(const char *word);    /* 0 = there is none of that name */
const PlayMode *play_mode_of(const struct Stage *map);  /* 0 = like its level */
int  play_kind_mine(const struct Stage *map, int layer, int type);      /* a thing of that map's mode */

/* The mode of the map that is loaded in the game, or "". */
const char *own_play(void);

#ifdef __cplusplus
}
#endif
#endif
