/* share_pc.c  --  maps and runs from player to player: what one offers to the lobby, and what the others do.
 *
 * evil-net keeps the file that is offered and gives it to the members who ask for it. What comes from another player was looked
 * at there; a map is then read and written again as any from a stranger (map_import), a run is only shown. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "maps.h"
#include "network.h"
#include "port_files.h"
#include "port_runtime.h"
#include "replay.h"
#include "title.h"

enum { MAPS = 200, RUNS = 300, OFFERS = 16, TITLE = 40, NAME = 24 };
typedef struct Own { char path[1200], title[TITLE + 1]; int map; } Own;
typedef struct Offer { int number, map; char title[TITLE + 1]; } Offer;
static Own *s_own;                          /* what could be offered: maps, then runs */
static int s_ownCount, s_pick, s_offered;   /* 0 = nothing, else one more than its place in the list */
static int s_asked;                         /* that is to be offered; it is when evil-net says so */
static char s_offeredPath[1200];
static Offer s_offers[OFFERS];
static int s_offerCount;
static int s_fetching, s_runReady;          /* s_fetching: 1 = a run, 2 = a map, 3 = a run to race */
static char s_rivalName[NAME + 1];

static const char *fetched_file(void) { return network_file("shared.part"); }

/* ---- one's own ---- */
static void add(const char *path, const char *title, int map) {
    Own *o = &s_own[s_ownCount];
    if (strchr(path, '\t') || snprintf(o->path, sizeof(o->path), "%s", path) >= (int)sizeof(o->path)) return;
    network_capitals(o->title, sizeof(o->title), title);
    o->map = map;
    s_ownCount++;
}
static int by_title(const void *a, const void *b) { return strcmp(((const Own *)a)->title, ((const Own *)b)->title); }
void share_look(void) {
    MapEntry *maps = malloc(sizeof(*maps) * MAPS);
    const char *file;
    char at[1200] = "";
    Folder *d;
    int i, count;
    if (!s_own) s_own = malloc(sizeof(*s_own) * (MAPS + RUNS));
    if (s_pick > 0 && s_pick <= s_ownCount) strcpy(at, s_own[s_pick - 1].path);
    s_ownCount = s_pick = s_offered = s_asked = 0;
    count = map_folder() ? map_list(maps, MAPS) : 0;
    for (i = 0; i < count; i++) add(maps[i].path, maps[i].title, 1);
    free(maps);
    count = s_ownCount;
    if (replay_folder()[0] && (d = folder_open(replay_folder()))) {
        while ((file = folder_next(d)) && s_ownCount < count + RUNS) {
            char path[1300], title[TITLE + 1], rules[96], where[32] = "?";
            int level, stage;
            unsigned steps;
            if (!run_name(file, &level, &stage, rules) || !(steps = run_steps(file))) continue;
            network_place(level, stage, where, sizeof(where));
            snprintf(title, sizeof(title), "%s %u.%02u%s", where, steps / 50, steps % 50 * 2, strcmp(rules, "klassic") ? "" : " KLASSIC");
            snprintf(path, sizeof(path), "%s%s", replay_folder(), file);
            add(path, title, 0);
        }
        folder_close(d);
    }
    qsort(s_own + count, (size_t)(s_ownCount - count), sizeof(*s_own), by_title);
    for (i = 0; i < s_ownCount; i++) {
        if (!strcmp(s_own[i].path, at)) s_pick = i + 1;
        if (!strcmp(s_own[i].path, s_offeredPath)) s_offered = i + 1;
    }
}
int share_can(void) { return s_ownCount > 0; }
int share_move(int by) {
    int was = s_pick;
    s_pick = (s_pick + (by < 0 ? s_ownCount : 1)) % (s_ownCount + 1);
    return s_pick != was;
}
void share_offer(void) {
    if (s_pick == s_offered) return;
    s_asked = s_pick;
    s_offeredPath[0] = 0;
    if (!s_pick) { link_say(g_linkLobbies, "offer"); return; }
    strcpy(s_offeredPath, s_own[s_pick - 1].path);
    link_say(g_linkLobbies, "offer %s %s\t%s", s_own[s_pick - 1].map ? "map" : "run", s_offeredPath, s_own[s_pick - 1].title);
}
void share_own_text(char *right, unsigned size) {
    if (!s_pick) snprintf(right, size, "NOTHING");
    else snprintf(right, size, "%.26s", s_own[s_pick - 1].title);
}
void share_own_note(char *out, unsigned size) {
    if (s_pick != s_offered) snprintf(out, size, s_pick ? "%s: OFFER THIS %s TO THE LOBBY" : "OFFER NOTHING ANY MORE", s_pick ? s_own[s_pick - 1].title : "", s_pick && s_own[s_pick - 1].map ? "MAP" : "RUN");
    else snprintf(out, size, s_pick ? "THE OTHERS CAN TAKE IT NOW" : "LEFT AND RIGHT: YOUR MAPS AND YOUR QUICKEST RUNS");
}

void share_said(int yes) { s_offered = yes ? s_asked : 0; }

/* ---- the others' ---- */
void share_alone(void) {
    s_offerCount = s_fetching = s_offered = s_asked = 0;
    s_offeredPath[0] = 0;
}
void share_left(int number) {
    int i;
    for (i = 0; i < s_offerCount; i++) if (s_offers[i].number == number) { s_offers[i] = s_offers[--s_offerCount]; return; }
}
const char *share_heard(const char *text, int *number) {    /* what there is to say about it, or 0 */
    static char said[TITLE + 24];
    char kind[8];
    int at = 0;
    Offer *o;
    if (sscanf(text, "%d %7s %*d %n", number, kind, &at) < 2) return 0;
    share_left(*number);
    if (!at || s_offerCount == OFFERS) return 0;
    o = &s_offers[s_offerCount++];
    o->number = *number;
    o->map = !strcmp(kind, "map");
    network_capitals(o->title, sizeof(o->title), text + at);
    snprintf(said, sizeof(said), "OFFERS A %s: %s", o->map ? "MAP" : "RUN", o->title);
    return said;
}
static Offer *offer_of(int number) {
    int i;
    for (i = 0; i < s_offerCount; i++) if (s_offers[i].number == number) return &s_offers[i];
    return 0;
}
int share_has(int number) { return offer_of(number) != 0; }
void share_text(int number, char *left, char *right, unsigned size) {
    const Offer *o = offer_of(number);
    if (!o) return;
    snprintf(left, size, "- %.32s", o->title);
    snprintf(right, size, o->map ? "MAP" : "RUN");
}
int share_can_take(int number) {
    const Offer *o = offer_of(number);
    return o && (o->map || !g_titlePaused);
}
void share_note(int number, char *out, unsigned size) {
    const Offer *o = offer_of(number);
    snprintf(out, size, "%s: %s", o ? o->title : "", !o ? "" : o->map ? "PUT IT AMONG YOUR MAPS" : g_titlePaused ? "WATCH IT FROM THE MAIN MENU" : "WATCH IT. LEFT, RIGHT: RACE IT");
}
int share_take(int number, int race, const char *who) {
    const Offer *o = offer_of(number);
    if (!o || (race && o->map) || s_fetching || !fetched_file()) return 0;
    s_fetching = o->map ? 2 : race ? 3 : 1;
    snprintf(s_rivalName, sizeof(s_rivalName), "%s", who);
    link_say(g_linkLobbies, "fetch %d %s", number, fetched_file());
    return 1;
}
void share_not(void) { s_fetching = 0; }    /* evil-net said no to something */

static int same_files(const char *a, const char *b) {
    FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
    int same = f && g, c = 0;
    while (same && c != EOF) same = (c = getc(f)) == getc(g);
    if (f) fclose(f);
    if (g) fclose(g);
    return same;
}
static const char *take_map(void) {
    static char said[160];
    char path[1200] = "", why[200] = "";
    MapEntry *maps, now;
    int i, count, had = 0;
    if (!map_import(fetched_file(), path, sizeof(path), why, sizeof(why))) {
        snprintf(said, sizeof(said), "it cannot be used: %.120s", why);
        return said;
    }
    port_log("network: a map was taken: %s", path);
    maps = malloc(sizeof(*maps) * MAPS);
    count = map_peek(path, &now) ? map_list(maps, MAPS) : 0;
    for (i = 0; i < count && !had; i++) had = !strcmp(maps[i].key, now.key) && strcmp(maps[i].path, path) && same_files(maps[i].path, path);
    free(maps);
    if (had) {
        file_delete(path);
        return "you have that map already";
    }
    share_look();
    return "you have it: map maker, maps";
}
const char *share_fetched(void) {           /* what to say then */
    int what = s_fetching;
    const char *said = "";
    s_fetching = 0;
    if (what == 1) s_runReady = 1;
    if (what == 3) {
        static char race[120];
        network_race(fetched_file(), s_rivalName, race, sizeof(race));
        said = race;
    }
    if (what == 2) {
        said = take_map();
        file_delete(fetched_file());
    }
    return said;
}
int share_watch(int go) {
    if (!s_runReady) return 0;
    if (!go) return 1;
    s_runReady = 0;
    return replay_show(fetched_file());
}
/* For tests. */
int share_test(int run) {
    int i;
    share_look();
    for (i = 0; i < s_ownCount && s_own[i].map == run; i++) { }
    if (i == s_ownCount) return 0;
    s_pick = i + 1;
    share_offer();
    return 1;
}
