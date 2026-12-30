/* editor_pc.c  --  when the editor starts. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL2/SDL.h>

#include "editor.h"
#include "evil.h"
#include "joiner.h"
#include "lab.h"
#include "maps.h"
#include "own_stage.h"
#include "port_hal.h"
#include "port_runtime.h"
#include "stage.h"
#include "title.h"

static int s_wanted;                        /* 1 = the editor, 2 = its maps */
static char s_dropped[1200];
static void maps_wanted(void) { s_wanted = 2; }
/* The stage that the editor started last, or one of its maps. */
static int edit_again(int level, int stage, int go) {
    if (evil_classic() || (level != MAP_LEVEL && !port_editor_started(level, stage))) return 0;
    if (go) s_wanted = 1;
    return 1;
}
__attribute__((constructor)) static void known(void) { g_titleMaps = maps_wanted; g_titleEdit = edit_again; g_titleMapLevel = MAP_LEVEL; evil_air_of = map_air; }
static int drop(const char *path) {
    size_t n = strlen(path);
    if (n < 5 || n >= sizeof(s_dropped) || strcmp(path + n - 4, ".smm")) return 0;
    strcpy(s_dropped, path);
    s_wanted = 2;
    return 1;
}

static int key(int sym) {
    if (sym != SDLK_F8) return 0;
    if (evil_classic()) port_log("the level editor is off in classic mode");
    else s_wanted = 1;
    return 1;
}

/* PORT_RESAVE=folder: reads all stage files and writes them there, for tests, and to bring old ones up to date. */
static void resave(const char *folder) {
    StageLevel levels[32];
    char path[1200];
    int i, k, count = stage_levels(levels, 32);
    for (i = 0; i < count; i++) for (k = 1; k <= levels[i].stages; k++) {
        const char *from = stage_file(levels[i].id, k);
        Stage *disc = from ? stage_open(i, k) : 0, *now = disc ? stage_copy(disc) : 0;
        if (!now) continue;
        snprintf(path, sizeof(path), "%s/%s-%d.txt", folder, levels[i].id, k);
        if (!stage_newer(from) && stage_load(now, from) >= 0 && stage_save(now, disc, path)) port_log("stage: wrote %s", path);
        stage_free_copy(now);
        stage_close(disc);
    }
}

static void put32(FILE *f, unsigned v) { fputc((int)(v & 255), f); fputc((int)(v >> 8 & 255), f); fputc((int)(v >> 16 & 255), f); fputc((int)(v >> 24), f); }
/* The file as on the disc, but with these in the place of what it has. */
static int bake_file(const char *path, const unsigned char *file, const void *const *now) {
    static const unsigned k_numbers[] = { 100, 200, 201, 500, 501, 502, 503, 0 };
    const unsigned char *data[64];
    unsigned number[64], size[64], count, i, k, at, n = 0;
    FILE *f;
    memcpy(&count, file, 4);
    for (i = 0; i < count && i < 63; i++) {
        memcpy(&number[n], file + 4 + i * 12, 4);
        data[n] = stage_asset(file, number[n], &size[n]);
        for (k = 0; k_numbers[k]; k++) if (k_numbers[k] == number[n] && now[k]) {
            data[n] = now[k];
            if (number[n] == 501) size[n] = ((const StageHeader *)now[0])->objects * (unsigned)sizeof(StageObject);
            if (number[n] == 502) size[n] = ((const StageHeader *)now[0])->zones * (unsigned)sizeof(StageZone);
        }
        n++;
    }
    if (!(f = fopen(path, "wb"))) return 0;
    put32(f, n);
    for (at = 4 + n * 12, i = 0; i < n; at += (size[i] + 3) & ~3u, i++) { put32(f, number[i]); put32(f, size[i]); put32(f, at); }
    for (i = 0; i < n; i++) {
        fwrite(data[i], 1, size[i], f);
        for (k = size[i]; k & 3; k++) fputc(0, f);
    }
    return !fclose(f);
}
/* PORT_BAKE=folder: the maps that are not on the disc, as they would be there, with what the editor changed: for
 * tools/psx_disc.py. A changed number of things or zones is in the sizes too. */
static void bake(const char *folder) {
    StageLevel levels[32];
    char path[1200];
    int i, count = stage_levels(levels, 32);
    for (i = 0; i < count; i++) {
        const char *from = stage_file(levels[i].id, 1);
        StageView v;
        Stage *made, *s;
        int done;
        if (levels[i].number < 26 || levels[i].number == MAP_LEVEL || !(made = stage_open(i, 1))) continue;
        s = stage_copy(made);
        if (from && !stage_newer(from)) stage_load(s, from);
        stage_view(s, &v);
        {
            const void *const now[] = { v.header, v.tilemaps, v.layers, v.kinds, v.objects, v.zones, v.paths };
            snprintf(path, sizeof(path), "%s/%s.tiles", folder, levels[i].id);
            done = bake_file(path, s->tileFile, now);
            snprintf(path, sizeof(path), "%s/%s.map", folder, levels[i].id);
            done = done && bake_file(path, s->mapFile, now);
        }
        port_log("bake: %s: %s%s", levels[i].id, done ? "written" : "cannot be written", from ? ", with its stage file" : "");
        stage_free_copy(s);
        stage_close(made);
    }
}

static void loop(void) {
    static int read;
    static unsigned at;                     /* PORT_EDIT=n: at that step, for tests */
    if (!read) {
        read = 1;
        if (getenv("PORT_EDIT")) at = (unsigned)strtoul(getenv("PORT_EDIT"), 0, 10);
    }
    if (s_wanted || (at && port_bios_vblank_count() >= at)) {
        int maps = s_wanted == 2;
        s_wanted = 0;
        at = 0;
        if (maps) port_editor_maps(s_dropped[0] ? s_dropped : 0);
        else port_editor_run();
        s_dropped[0] = 0;
        if (port_pad_quit_requested()) return;
        port_pad_poll();
    }
    if (getenv("PORT_RESAVE") && port_bios_vblank_count() >= 5) {
        resave(getenv("PORT_RESAVE"));
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_BAKE") && port_bios_vblank_count() >= 5) {
        bake(getenv("PORT_BAKE"));
        port_pad_request_quit();
        return;
    }
    if (g_portJob == PORT_JOB_MEASURE) {
        static int begun;
        if (!begun && port_bios_vblank_count() >= 5) { begun = 1; if (!lab_begin(g_portJobFile)) port_pad_request_quit(); }
        return;
    }
    if (getenv("PORT_TEST_SCENERY") && port_bios_vblank_count() >= 5) {
        map_scenery_all(getenv("PORT_TEST_SCENERY"));
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_CUTS") && port_bios_vblank_count() >= 5) {
        map_cuts_all();
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_TEST_MAPS") && port_bios_vblank_count() >= 60) {
        map_test(getenv("PORT_TEST_MAPS"));
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_TEST_REACH") && port_bios_vblank_count() >= 60) {
        map_reach_test();
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_TEST_GROUND") && port_bios_vblank_count() >= 60) {
        map_ground(getenv("PORT_TEST_GROUND"));
        port_pad_request_quit();
        return;
    }
    /* PORT_LOOK="SCIE 1 CSTL 1 file": that stage in the look of the other, as a map. */
    if (getenv("PORT_LOOK") && port_bios_vblank_count() >= 60) {
        char id[8], look[8], to[1000];
        int part, lookPart;
        if (sscanf(getenv("PORT_LOOK"), "%4s %d %4s %d %999s", id, &part, look, &lookPart, to) == 5) {
            Stage *map = map_from_stage(id, part, look, lookPart);
            port_log("look: %s", map && map_save(map, to) ? "written" : "not possible");
            stage_close(map);
        }
        port_pad_request_quit();
        return;
    }
    /* PORT_MAP=file: plays it, for tests. */
    if (getenv("PORT_MAP") && port_bios_vblank_count() >= 60 && !map_used()) {
        char why[200];
        Stage *map = map_load(getenv("PORT_MAP"), why, sizeof(why));
        port_log("map: %s", map ? "read" : why);
        if (!map) { port_pad_request_quit(); return; }
        {
            MapIssue issues[20];
            int i, n = map_check(map, issues, 20);
            for (i = 0; i < n; i++) port_log("map: at %d,%d: %s", issues[i].x, issues[i].y, issues[i].text);
        }
        map_use(map, getenv("PORT_MAP"));
        stage_close(map);
        port_map_start();
    }
    if (getenv("PORT_PLATFORMS") && port_bios_vblank_count() >= 60) {
        joiner_test(getenv("PORT_PLATFORMS"));
        port_pad_request_quit();
        return;
    }
    if (getenv("PORT_LIST_OBJECTS") && port_bios_vblank_count() >= 5) {
        port_list_objects();
        port_pad_request_quit();
    }
}

/* Each map has its own best runs. */
static const char *rule(void) {
    static char word[32];
    if (!stage_is_changed()) return 0;
    if (!stage_sum()) return "changed-stage";
    snprintf(word, sizeof(word), "changed-stage-%08x", stage_sum());
    return word;
}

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
    case EVIL_SWITCH_MAPS: a->data = s_view.paths; return s_view.paths != 0;
    }
    return 0;
}
static void *edited_sprite(unsigned id, void *below) { return below ? 0 : stage_needed_sprite(id); }
static const EvilLayer k_own = { "map", EVIL_FROM_MAP, own_place, own_asset };
static const EvilLayer k_edited = { "stage file", EVIL_FROM_EDITOR, edited_place, edited_asset, edited_sprite };
static const EvilLayer *const k_layers[] = { &k_own, &k_edited, 0 };

const EvilMod evil_level_editor = { .layers = k_layers, .name = "level-editor", .key = key, .loop = loop, .quit = port_editor_rescue, .rule = rule, .drop = drop };
