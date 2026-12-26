/* own_files_pc.c  --  the setting, the layer, and when to look for new files. */
#include <SDL2/SDL.h>
#include <stdlib.h>

#include "disc_assets.h"
#include "evil.h"
#include "own_files.h"
#include "port_hal.h"
#include "port_runtime.h"

static int s_on = 1;
int own_on(void) { return s_on && !evil_classic(); }

static int s_sounds, s_tiles;
static int place(const EvilPlace *at) {
    if (!at->stage) own_folders_read();     /* a level begins: is there anything new? */
    if (!own_on() || !own_folder_count()) return 0;
    own_sounds_place(at->stage);
    s_tiles = own_tiles_place(at);
    return 1;
}
static int asset(int number, EvilAsset *a) { return own_sounds_asset(number, a) || (s_tiles && own_tiles_asset(number, a)); }
static const EvilLayer k_files = { "own files", EVIL_FROM_FOLDER, place, asset, own_sprite };
static const EvilLayer *const k_layers[] = { &k_files, 0 };

static const char *find(const char *kind, const char *name) { return own_on() ? own_find_file(kind, name) : 0; }
static void init(void) { g_evilFindFile = find; }

static void loop(void) {
    static Uint32 last;
    static int begun;
    if (!begun) {
        begun = 1;
        if (g_portJob == PORT_JOB_EXPORT) {
            g_portJobResult = !own_export(g_portJobFile, g_portJobFrom);
            port_pad_request_quit();
            return;
        }
        own_folders_read();
    }
    g_ownSaved = 0;
    if (SDL_GetTicks() - last < 250 || !own_on()) return;
    last = SDL_GetTicks();
    own_sprites_look();
}

static const PortSetting k_settings[] = {
    { "own_files", &s_on, 0, 1, "pictures, sounds and tiles from the folders assets and mods beside this file, instead of the disc's",
      SETTING_PICTURE, "OWN PICTURES AND SOUNDS", "FROM THE FOLDERS ASSETS AND MODS. COUNTS FROM THE NEXT STAGE ON", .looks = 1, .locked = evil_classic },
};
const EvilMod evil_own_files = { .name = "own-files", .settings = k_settings, .settingCount = 1, .init = init, .loop = loop, .layers = k_layers, .drop = own_take_pack };
