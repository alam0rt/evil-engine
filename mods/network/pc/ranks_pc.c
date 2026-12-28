/* ranks_pc.c  --  the ranked leaderboard: one's quickest runs go to a server, which plays them again and gives them a place.
 *
 * What is sent is what mods/replays keeps: the quickest run of each stage under each rules. ranked.txt says which of them the
 * server has, so one that was finished without it is sent the next time. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "evil.h"
#include "host_options.h"
#include "network.h"
#include "port_files.h"
#include "port_runtime.h"
#include "records.h"
#include "replay.h"
#include "title.h"

enum { MOST_RUNS = 500, MOST_ROWS = 100, MOST_RULES = 12, ON_DISC = 25, WAIT = 60 * 50, SETTLE = 20, NAME = 16 };
typedef struct Kept { char file[128]; unsigned steps; int waits; } Kept;    /* waits: it is still to be sent; else the server has it */
typedef struct Entry { int place; unsigned number, stages; char checked, id[65], name[NAME + 1]; } Entry;  /* number: steps, or points */
typedef struct Spot { int level, part; } Spot;

int g_ranksSend;
static Kept s_kept[MOST_RUNS];
static int s_keptCount, s_scanned, s_waitCount;
static int s_sending = -1;                  /* that one is on its way */
static int s_pause;                         /* so many steps until the next try */
static int s_stopped;                       /* the server takes nothing from this player as things are */
static Entry s_table[MOST_ROWS];
static int s_count, s_all;                  /* s_all: the table of all stages */
static int s_asked, s_settle;               /* a table is on its way; steps until it is asked for */
static int s_reading;                       /* its lines are coming */
static char s_rules[MOST_RULES][96];
static int s_ruleCount, s_rule;
static Spot s_spots[200];
static int s_spotCount, s_spot;
static char s_status[160];
static int s_fetching, s_fetched;
static char s_text[NAME + 1];
static int s_writes;

static void say_status(const char *t) { network_capitals(s_status, sizeof(s_status), t); }

/* ---- which runs there are, and which the server has ---- */
static int name_of(const char *file, int *level, int *stage, char *rules) {     /* rules: 96 */
    size_t n;
    int at = 0;
    if (sscanf(file, "%d-%d-%n%95[a-z0-9_,+-]", level, stage, &at, rules) != 3 || !at) return 0;
    n = strlen(rules);
    return !strcmp(file + at + n, ".replay") && *level >= 1 && *level <= ON_DISC && strcmp(rules, "test") && strcmp(rules, "crash") && strcmp(rules, "mixed");
}
static unsigned steps_of(const char *file) {
    char path[1300], line[4200];
    unsigned steps = 0;
    int i;
    FILE *f;
    if (snprintf(path, sizeof(path), "%s%s", replay_folder(), file) >= (int)sizeof(path) || !(f = fopen(path, "r"))) return 0;
    for (i = 0; i < 16 && !steps && fgets(line, sizeof(line), f); i++) sscanf(line, "steps %u", &steps);
    fclose(f);
    return steps;
}
static Kept *kept_of(const char *file) {
    int i;
    for (i = 0; i < s_keptCount; i++) if (!strcmp(s_kept[i].file, file)) return &s_kept[i];
    if (s_keptCount == MOST_RUNS || strlen(file) >= sizeof(s_kept[0].file)) return 0;
    s_kept[s_keptCount] = (Kept){ 0 };
    strcpy(s_kept[s_keptCount].file, file);
    return &s_kept[s_keptCount++];
}
static void add_rules(const char *rules) {
    int i;
    for (i = 0; i < s_ruleCount; i++) if (!strcmp(s_rules[i], rules)) return;
    if (s_ruleCount < MOST_RULES) snprintf(s_rules[s_ruleCount++], sizeof(s_rules[0]), "%s", rules);
}
static void offer(const char *file) {
    char rules[96];
    int level, stage;
    unsigned steps;
    Kept *k;
    if (!name_of(file, &level, &stage, rules) || !(steps = steps_of(file)) || !(k = kept_of(file))) return;
    add_rules(rules);
    if (k->steps == steps) return;
    if (!k->waits) s_waitCount++;
    k->steps = steps;
    k->waits = 1;
}
static void write_kept(void) {
    const char *path = network_file("ranked.txt");
    SafeFile safe;
    FILE *f;
    int i;
    if (!path || !(f = safe_open(&safe, path, "w"))) return;
    fprintf(f, "server %s\n", network_own()->server);
    for (i = 0; i < s_keptCount; i++) if (!s_kept[i].waits) fprintf(f, "%u %s\n", s_kept[i].steps, s_kept[i].file);
    safe_close(&safe);
}
static void scan(void) {
    const char *path = network_file("ranked.txt"), *file;
    char line[400], name[sizeof(s_kept[0].file)];
    Folder *d;
    FILE *f = path ? fopen(path, "r") : 0;
    unsigned steps;
    if (s_scanned) return;
    s_scanned = 1;
    s_keptCount = s_waitCount = s_ruleCount = 0;
    s_sending = -1;
    add_rules("klassic");
    add_rules("reskullpted");
    if (f) {
        int same = fgets(line, sizeof(line), f) && !strncmp(line, "server ", 7);
        line[strcspn(line, "\r\n")] = 0;
        same = same && !strcmp(line + 7, network_own()->server);        /* another one has none of them */
        while (same && fgets(line, sizeof(line), f)) {
            Kept *k = sscanf(line, "%u %127s", &steps, name) == 2 ? kept_of(name) : 0;
            if (k) k->steps = steps;
        }
        fclose(f);
    }
    if (!replay_folder()[0] || !(d = folder_open(replay_folder()))) return;
    while ((file = folder_next(d))) offer(file);
    folder_close(d);
}
static void kept(const char *file) {        /* mods/replays: a new quickest one */
    if (s_scanned) offer(file);
}

/* ---- the program ---- */
static int online(void) {
    const NetworkOwn *own = network_own();
    static char key[1200];
    const char *path = network_file("network.key");
    if (link_up(g_linkRanks)) return 1;
    if (!own->server[0] || !path) return 0;
    snprintf(key, sizeof(key), "%s", path);
    folder_make_for(key);
    s_asked = s_reading = s_fetching = 0;
    s_sending = -1;
    if (!link_start(g_linkRanks, key, "--ranks", own->server)) {
        say_status("evil-net is not beside the game");
        return 0;
    }
    link_say(g_linkRanks, "name %s", own->name);
    return 1;
}
static void offline(void) {
    link_stop(g_linkRanks);
    s_asked = s_reading = s_fetching = 0;
    s_sending = -1;
}
/* What the server calls this player: evil-net leaves out the same letters. */
static void my_name(char out[NAME + 1]) {
    const char *in = network_own()->name;
    int n = 0;
    for (; *in && n < NAME; in++) if (isalnum((unsigned char)*in) || (strchr("_-.", *in)) || (*in == ' ' && n && out[n - 1] != ' ')) out[n++] = *in;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
}
static int has_name(void) {
    char name[NAME + 1];
    my_name(name);
    return strlen(name) >= 2 && strcmp(name, "KLAYMEN");    /* everybody is called that at first */
}
static void send_next(void) {
    int i;
    if (!g_ranksSend || !network_own()->server[0] || !has_name() || !network_file("ranked.txt")) return;
    scan();
    if (s_pause) s_pause--;
    if (!s_waitCount || s_sending >= 0 || s_pause || s_stopped) return;
    if (!online()) {
        s_pause = WAIT;
        return;
    }
    for (i = 0; i < s_keptCount && !s_kept[i].waits; i++) { }
    if (i == s_keptCount) return;
    s_sending = i;
    link_say(g_linkRanks, "send %s%s", replay_folder(), s_kept[i].file);
}
static void sent(const char *what, const char *why) {
    Kept *k = s_sending >= 0 ? &s_kept[s_sending] : 0;
    s_sending = -1;
    if (!k) return;
    port_log("ranked: %s: %s%s%s", k->file, what, strcmp(what, "sent") && strcmp(what, "known") ? ": " : "", strcmp(what, "sent") && strcmp(what, "known") ? why : "");
    if (!strcmp(what, "later")) {
        s_pause = WAIT;
        return;
    }
    if (!strcmp(what, "stop")) {
        s_stopped = 1;
        say_status(why);
        return;
    }
    if (steps_of(k->file) != k->steps) {    /* it was beaten while it was on its way */
        k->steps = steps_of(k->file);
        return;
    }
    k->waits = 0;
    s_waitCount--;
    if (!strcmp(what, "refused")) {         /* nor will it be another time; but the list does not say that they have it */
        say_status(why);
        return;
    }
    write_kept();
}

/* ---- the tables ---- */
static void table_line(const char *line) {
    Entry *e = &s_table[s_count];
    char checked[16];
    int at = 0;
    if (s_count == MOST_ROWS) return;
    *e = (Entry){ 0 };
    if (s_all ? sscanf(line, "player %d %u %u %n", &e->place, &e->number, &e->stages, &at) < 3
              : sscanf(line, "run %d %u %15s %*d %64s %n", &e->place, &e->number, checked, e->id, &at) < 4) return;
    e->checked = s_all ? 't' : checked[0];
    network_capitals(e->name, sizeof(e->name), line + at);
    s_count++;
}
static void ask_table(void) {
    if (!online()) return;
    s_asked = 1;
    s_all = !s_spot;
    if (s_all) link_say(g_linkRanks, "ranked %s", s_rules[s_rule]);
    else link_say(g_linkRanks, "board %d %d %s", s_spots[s_spot].level, s_spots[s_spot].part, s_rules[s_rule]);
}
static void heard(const char *line) {
    char what[16];
    const char *rest = strchr(line, ' ');
    rest = rest ? rest + 1 : "";
    if (sscanf(line, "%15s", what) != 1) return;
    if (!strcmp(what, "sent") || !strcmp(what, "known") || !strcmp(what, "later") || !strcmp(what, "refused") || !strcmp(what, "stop")) sent(what, rest);
    else if (!strcmp(what, "table")) {
        s_reading = 1;
        s_count = 0;
    } else if (!strcmp(what, "run") || !strcmp(what, "player")) {
        if (s_reading) table_line(line);
    } else if (!strcmp(what, "done")) s_reading = s_asked = 0;
    else if (!strcmp(what, "fetched")) {
        s_fetching = 0;
        s_fetched = 1;
    } else if (!strcmp(what, "no")) {
        s_asked = s_reading = s_fetching = 0;
        say_status(rest);
    }
}
void ranks_loop(void) {
    const char *line;
    int was = link_up(g_linkRanks);
    while ((line = link_line(g_linkRanks))) heard(line);
    if (was && !link_up(g_linkRanks)) {     /* it has ended by itself */
        offline();
        s_pause = WAIT;
    }
    if (s_settle && !s_asked && !--s_settle) ask_table();
    send_next();
    link_flush(g_linkRanks);
}
void ranks_quit(void) { offline(); }
void ranks_named(void) {
    s_stopped = 0;
    s_status[0] = 0;
    link_say(g_linkRanks, "name %s", network_own()->name);
}
static const char *fetched_file(void) { return network_file("ranked.replay"); }
int ranks_watch(int go) {
    if (!s_fetched) return 0;
    if (!go) return 1;
    s_fetched = 0;
    return replay_show(fetched_file());
}

/* ---- the page ---- */
enum { R_SEND, R_NAME, R_SERVER, R_SPOT, R_RULES, R_RECORD, R_FIRST };
static int can_open(void) { return network_file("ranked.txt") != 0; }
static void again(int steps) {              /* the table, when nobody moves on for so long */
    s_count = 0;
    s_settle = steps;
    s_status[0] = 0;
}
static void opened(void) {
    int i, p;
    scan();
    s_spotCount = 1;                        /* 0: all stages */
    for (i = 0; i < g_titleLevelCount; i++) for (p = 1; p <= g_titleLevels[i].parts; p++) {
        if (g_titleLevels[i].number < 1 || g_titleLevels[i].number > ON_DISC || s_spotCount == sizeof(s_spots) / sizeof(s_spots[0])) continue;
        s_spots[s_spotCount++] = (Spot){ g_titleLevels[i].number, p };
    }
    again(1);
    if (!network_own()->server[0]) s_settle = 0;
}
static int served(void) { return network_own()->server[0] != 0; }
static int rows(void) { return served() ? R_FIRST + s_count + 1 : R_SERVER + 2; }
static unsigned to_beat(void) { return s_spot && !strcmp(s_rules[s_rule], "klassic") ? records_to_beat(s_spots[s_spot].level, s_spots[s_spot].part) : 0; }
static int can_choose(int row) { return row != R_RECORD && (row < R_FIRST || row == rows() - 1 || (!s_all && !g_titlePaused)); }
static void rules_words(const char *rules, char *out, unsigned size) {
    unsigned n = 0;
    for (; *rules && n + 3 < size; rules++) {
        out[n++] = isalnum((unsigned char)*rules) || *rules == ',' ? (char)toupper((unsigned char)*rules) : ' ';
        if (*rules == ',') out[n++] = ' ';
    }
    out[n] = 0;
}
static void row_text(int row, char *left, char *right, unsigned size) {
    char time[32], mine[NAME + 1];
    const Entry *e;
    int i;
    right[0] = 0;
    if (row == rows() - 1) { snprintf(left, size, "BACK"); return; }
    switch (row) {
    case R_SEND: snprintf(left, size, "SEND MY RUNS"); snprintf(right, size, g_ranksSend ? "YES" : "NO"); return;
    case R_NAME: snprintf(left, size, "NAME"); snprintf(right, size, "%s%s", s_writes ? s_text : network_own()->name, s_writes ? "-" : ""); return;
    case R_SERVER: snprintf(left, size, "SERVER"); snprintf(right, size, served() ? "SET" : "NONE"); return;
    case R_RULES: snprintf(left, size, "RULES"); rules_words(s_rules[s_rule], right, size); return;
    case R_RECORD:
        snprintf(left, size, "SPEEDRUN");
        if (to_beat()) records_time(right, size, to_beat());
        else snprintf(right, size, "NONE");
        return;
    case R_SPOT:
        snprintf(left, size, "STAGE");
        if (!s_spot) snprintf(right, size, "ALL TOGETHER");
        else for (i = 0; i < g_titleLevelCount; i++) if (g_titleLevels[i].number == s_spots[s_spot].level)
            snprintf(right, size, g_titleLevels[i].parts > 1 ? "%s %d" : "%s", g_titleLevels[i].name, s_spots[s_spot].part);
        return;
    }
    e = &s_table[row - R_FIRST];
    my_name(mine);
    if (e->place) snprintf(left, size, "%d  %s%s", e->place, e->name, strcmp(e->name, mine) ? "" : " (YOU)");
    else snprintf(left, size, "-  %s%s", e->name, strcmp(e->name, mine) ? "" : " (YOU)");
    if (s_all) snprintf(right, size, "%u", e->number);
    else {
        records_time(time, sizeof(time), e->number);
        snprintf(right, size, "%s", time);
    }
}
static void row_note(int row, char *out, unsigned size) {
    const Entry *e;
    if (s_status[0]) { snprintf(out, size, "%s", s_status); return; }
    if (s_settle || s_asked) { snprintf(out, size, "ASKING"); return; }
    if (row == rows() - 1) return;
    switch (row) {
    case R_SEND:
        if (!g_ranksSend) snprintf(out, size, "YOUR QUICKEST RUN OF EACH STAGE: THE BUTTONS, THE SETTINGS, YOUR NAME");
        else if (!has_name()) snprintf(out, size, "CHOOSE A NAME FIRST");
        else if (s_waitCount) snprintf(out, size, s_waitCount == 1 ? "%d RUN IS STILL TO BE SENT" : "%d RUNS ARE STILL TO BE SENT", s_waitCount);
        else snprintf(out, size, "ALL OF THEM ARE THERE");
        return;
    case R_NAME: snprintf(out, size, s_writes ? "ENTER WHEN IT IS DONE" : "WHAT STANDS IN THE TABLE. 2 TO 16 LETTERS"); return;
    case R_SERVER: snprintf(out, size, served() ? "CHOOSE THIS TO USE NONE ANY MORE" : "COPY ITS ADDRESS, THEN CHOOSE THIS"); return;
    case R_SPOT: snprintf(out, size, to_beat() ? "THE TIME TO BEAT IS THAT OF A FILMED SPEEDRUN OF 2018" : s_spot ? "LEFT AND RIGHT" : "100 POINTS FOR THE QUICKEST RUN OF A STAGE, 50 FOR TWICE THE TIME"); return;
    case R_RULES: snprintf(out, size, s_count ? "ONLY WHAT WAS PLAYED UNDER THE SAME RULES IS COMPARED" : "NOBODY IS IN THIS TABLE YET"); return;
    }
    e = &s_table[row - R_FIRST];
    if (s_all) snprintf(out, size, e->stages == 1 ? "%u STAGE" : "%u STAGES", e->stages);
    else snprintf(out, size, e->checked == 't' ? "WATCH IT" : e->checked == 'o' ? "WATCH IT. NO PLACE: MADE WITH ANOTHER VERSION OF THE GAME"
                                                                           : "WATCH IT. NO PLACE YET: THE SERVER HAS NOT PLAYED IT AGAIN");
}
static void toggle(void) {
    const PortSetting *s;
    int i;
    for (i = 0; (s = host_setting(i)); i++) if (s->value == &g_ranksSend) host_setting_move(s, g_ranksSend ? -1 : 1);
    s_stopped = s_pause = 0;
}
static int row_move(int row, int by) {
    if (row == R_SEND) {
        toggle();
        return 1;
    }
    if (!served() || (row != R_SPOT && row != R_RULES)) return 0;
    if (row == R_SPOT) s_spot = (s_spot + by + s_spotCount) % s_spotCount;
    else s_rule = (s_rule + by + s_ruleCount) % s_ruleCount;
    again(SETTLE);
    return 1;
}
static void written(int ok) {
    s_writes = 0;
    if (!ok || !s_text[0]) return;
    snprintf(network_own()->name, sizeof(network_own()->name), "%s", s_text);
    network_named();
}
static int writing(unsigned pressed) { return s_writes && port_title_writing(pressed); }
static void set_server(void) {
    NetworkOwn *own = network_own();
    char line[sizeof(own->server)];
    if (own->server[0]) own->server[0] = 0;
    else if (!network_pasted(line, sizeof(line)) || strncmp(line, "http", 4)) {
        say_status("copy its address first: https://...");
        return;
    } else memcpy(own->server, line, strlen(line) + 1);
    network_write_own();
    offline();                              /* it is only read when the program starts */
    s_scanned = s_stopped = s_pause = 0;
    s_rule = s_spot = 0;
    opened();
}
static const char *row_choose(int row) {
    if (row == rows() - 1) return "";
    s_status[0] = 0;
    switch (row) {
    case R_SEND: toggle(); break;
    case R_NAME:
        s_writes = 1;
        snprintf(s_text, sizeof(s_text), "%.16s", network_own()->name);
        port_title_write(s_text, NAME, written);
        break;
    case R_SERVER: set_server(); break;
    case R_SPOT:
    case R_RULES: again(1); break;
    default:
        if (s_all || s_fetching || !online()) break;
        s_fetching = 1;
        link_say(g_linkRanks, "fetch %s %s", s_table[row - R_FIRST].id, fetched_file());
        say_status("ASKING");
    }
    return 0;
}
static void draw(void) { }
const TitleExtra g_ranksPage = { "RANKED", "WHO IS THE QUICKEST, AND THEIR RUNS", can_open, opened, rows, can_choose, row_text, row_note, row_move, writing, draw, row_choose };

void ranks_init(void) {
    g_titleExtra[TITLE_RANKED] = &g_ranksPage;
    g_replayKept = kept;
}
