/* editor_pc.c  --  when the editor starts. */
#include <stdlib.h>

#include <SDL2/SDL.h>

#include "editor.h"
#include "evil.h"
#include "own_stage.h"
#include "port_hal.h"
#include "port_runtime.h"
#include "stage.h"

static int s_wanted;

static int key(int sym) {
    if (sym != SDLK_F8) return 0;
    if (evil_classic()) port_log("the level editor is off in classic mode");
    else s_wanted = 1;
    return 1;
}

static void loop(void) {
    static int read;
    static unsigned at;                     /* PORT_EDIT=n: at that step, for tests */
    if (!read) {
        read = 1;
        if (getenv("PORT_EDIT")) at = (unsigned)strtoul(getenv("PORT_EDIT"), 0, 10);
    }
    if (s_wanted || (at && port_bios_vblank_count() >= at)) {
        s_wanted = 0;
        at = 0;
        port_editor_run();
        if (port_pad_quit_requested()) return;
        port_pad_poll();
    }
    if (getenv("PORT_LIST_OBJECTS") && port_bios_vblank_count() >= 5) {
        port_list_objects();
        port_pad_request_quit();
    }
}

static const char *rule(void) { return stage_is_changed() ? "changed-stage" : 0; }

/* A stage file or the editor's own stage, over what is on the disc or a map of own_stage.h. */
static StageView s_view;
static int edited_place(const EvilPlace *at) { return at->map && stage_for_game(at->id, at->stage, &s_view); }
static int edited_asset(int number, EvilAsset *a) {
    switch (number) {
    case EVIL_TILE_HEADER: a->data = s_view.header; return 1;
    case EVIL_TILEMAPS: a->data = s_view.tilemaps; return 1;
    case EVIL_LAYERS: a->data = s_view.layers; return 1;
    case EVIL_GROUND: a->data = s_view.kinds; return 1;
    case EVIL_OBJECTS: a->data = s_view.objects; return 1;
    case EVIL_ZONES: a->data = s_view.zones; return 1;
    }
    return 0;
}
static const EvilLayer k_own = { "map", EVIL_FROM_MAP, own_place, own_asset };
static const EvilLayer k_edited = { "stage file", EVIL_FROM_EDITOR, edited_place, edited_asset };
static const EvilLayer *const k_layers[] = { &k_own, &k_edited, 0 };

const EvilMod evil_level_editor = { .layers = k_layers, .name = "level-editor", .key = key, .loop = loop, .quit = port_editor_rescue, .rule = rule };
