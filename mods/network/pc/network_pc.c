/* network_pc.c  --  lobbies: the page in the menu, what is said, and another player's game. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>

#include "evil.h"
#include "network.h"
#include "port_files.h"
#include "port_runtime.h"
#include "port_version.h"
#include "replay.h"
#include "title.h"

enum { NAME = 24, TITLE = 40, TEXT = 100, MEMBERS = 16, LOBBIES = 8, CHAT = 8, SHOWN = 8 * 50 };
typedef struct Member { int number, allows, level, stage, muted; char version[64], name[NAME + 1]; } Member;
typedef struct Found { char id[65], title[TITLE + 1]; int members; } Found;
typedef struct Said { char text[NAME + TEXT + 4]; int left; } Said;    /* left: steps that it is still shown while playing */

static int s_allow, s_chats = 1;            /* the settings */
static int s_watchers;                      /* so many watch us */
static NetworkOwn s_own;
static Member s_members[MEMBERS];
static int s_memberCount, s_me = -1;        /* s_me: our number; -1 = in no lobby */
static Found s_found[LOBBIES];
static int s_foundCount;
static char s_title[TITLE + 1], s_invite[1000];
static Said s_chat[CHAT];
static int s_chatCount;
static char s_status[120];                  /* under the page */
static int s_watched = -1, s_joining;
static char s_watchedName[NAME + 1];
static int s_watchReady;                    /* it was asked for from the menu */

/* ---- what is kept: network.txt beside the settings ---- */
const char *network_file(const char *name) {
    static char path[1200];
    const char *test = getenv("PORT_NETWORK");      /* a folder */
    if (test) snprintf(path, sizeof(path), "%s/%s", test, name);
    else if (host_options_dir()[0]) snprintf(path, sizeof(path), "%s%s", host_options_dir(), name);
    else return 0;
    return path;
}
void network_capitals(char *out, size_t size, const char *in) {
    size_t n = 0;
    for (; *in && n < size - 1; in++) {
        int c = port_title_letter((unsigned char)*in);
        out[n++] = (char)(c ? c : '?');
    }
    out[n] = 0;
}
static void read_own(void) {
    static int done;
    const char *path = network_file("network.txt");
    char line[sizeof(s_own.relay) + 7];
    FILE *f;
    if (done++) return;
    if (path && (f = fopen(path, "r"))) {
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (!strncmp(line, "name ", 5)) network_capitals(s_own.name, sizeof(s_own.name), line + 5);
            if (!strncmp(line, "server ", 7)) snprintf(s_own.server, sizeof(s_own.server), "%.199s", line + 7);
            if (!strncmp(line, "relay ", 6)) snprintf(s_own.relay, sizeof(s_own.relay), "%.199s", line + 6);
        }
        fclose(f);
    }
    if (!s_own.name[0]) snprintf(s_own.name, sizeof(s_own.name), "KLAYMEN");
}
void network_write_own(void) {
    const char *path = network_file("network.txt");
    FILE *f;
    if (!path) return;
    folder_make_for(path);
    if (!(f = fopen(path, "w"))) return;
    fprintf(f, "name %s\n", s_own.name);
    if (s_own.relay[0]) fprintf(f, "relay %s\n", s_own.relay);
    if (s_own.server[0]) fprintf(f, "server %s\n", s_own.server);
    fclose(f);
}
NetworkOwn *network_own(void) {
    read_own();
    return &s_own;
}
void network_named(void) {
    network_write_own();
    link_say(g_linkLobbies, "name %s", s_own.name);
    ranks_named();
}

/* ---- what evil-net says ---- */
static void say_status(const char *t) { network_capitals(s_status, sizeof(s_status), t); }
static Member *member_of(int number) {
    int i;
    for (i = 0; i < s_memberCount; i++) if (s_members[i].number == number) return &s_members[i];
    return 0;
}
static void chat_line(const char *who, const char *text) {
    Said *s;
    if (!s_chats) return;
    if (s_chatCount == CHAT) memmove(s_chat, s_chat + 1, sizeof(s_chat[0]) * (size_t)--s_chatCount);
    s = &s_chat[s_chatCount++];
    snprintf(s->text, sizeof(s->text), "%s%s%s", who, who[0] ? ": " : "", text);
    s->left = SHOWN;
}
static void alone(void) {
    s_watchers = 0;
    share_alone();
    s_memberCount = 0;
    s_me = -1;
    s_joining = 0;
    s_invite[0] = 0;
    s_title[0] = 0;
}
static void member_line(const char *text) {
    Member m = { 0 }, *old;
    int at = 0;
    if (sscanf(text, "%d %d %d %d %63s %n", &m.number, &m.allows, &m.level, &m.stage, m.version, &at) < 5 || !at) return;
    network_capitals(m.name, sizeof(m.name), text + at);
    if (!(old = member_of(m.number))) {
        char hello[NAME + 24];
        if (s_memberCount == MEMBERS) return;
        old = &s_members[s_memberCount++];
        snprintf(hello, sizeof(hello), "%s IS HERE", m.name);
        if (m.number != s_me && !s_joining) chat_line("", hello);
    }
    *old = m;
    if (m.number == s_me) s_joining = 0;    /* the last of those who were there */
}
static void left_line(int number) {
    Member *m = member_of(number);
    char text[NAME + 16];
    if (!m) return;
    snprintf(text, sizeof(text), "%s LEFT", m->name);
    chat_line("", text);
    share_left(number);
    *m = s_members[--s_memberCount];
}
static void found_line(const char *text, int gone) {
    Found f = { 0 };
    int at = 0, i;
    if (sscanf(text, "%64s %d %n", f.id, &f.members, &at) < (gone ? 1 : 2)) return;
    for (i = 0; i < s_foundCount && strcmp(s_found[i].id, f.id); i++) { }
    if (gone) {
        if (i < s_foundCount) s_found[i] = s_found[--s_foundCount];
        return;
    }
    network_capitals(f.title, sizeof(f.title), text + at);
    if (i == s_foundCount && s_foundCount++ == LOBBIES) s_foundCount = i = LOBBIES - 1;
    s_found[i] = f;
}
static void unwatch(void) {
    s_watched = -1;
    s_watchReady = 0;
    link_say(g_linkLobbies, "unwatch");
}
static void heard(const char *line) {
    const char *rest = strchr(line, ' ');
    char what[16];
    int n = 0;
    rest = rest ? rest + 1 : "";
    if (sscanf(line, "%15s", what) != 1) return;
    if (strcmp(what, "run") && getenv("PORT_NET_TEST")) port_log("network: %s", line);
    if (!strcmp(what, "run")) replay_live_line(rest);
    else if (!strcmp(what, "begin") || !strcmp(what, "end")) replay_live_line(what);
    else if (!strcmp(what, "unwatched")) {
        s_watched = -1;
        replay_live_over();
    } else if (!strcmp(what, "found")) found_line(rest, 0);
    else if (!strcmp(what, "gone")) found_line(rest, 1);
    else if (!strcmp(what, "member")) member_line(rest);
    else if (!strcmp(what, "left")) left_line(atoi(rest));
    else if (!strcmp(what, "muted")) {
        Member *m = member_of(atoi(rest));
        if (m && strchr(rest, ' ')) m->muted = atoi(strchr(rest, ' '));
    } else if (!strcmp(what, "watched")) {
        n = atoi(rest);
        if (n > s_watchers) chat_line("", n == 1 ? "SOMEBODY WATCHES YOU" : "ONE MORE WATCHES YOU");
        s_watchers = n;
    }
    else if (!strcmp(what, "invite")) snprintf(s_invite, sizeof(s_invite), "%s", rest);
    else if (!strcmp(what, "no")) {
        share_not();
        say_status(rest);
    } else if (!strcmp(what, "fetched")) say_status(share_fetched());
    else if (!strcmp(what, "offer")) {
        const char *said = share_heard(rest, &n);
        const Member *m = member_of(n);
        if (n == s_me) share_said(said != 0);
        else if (said && m && !s_joining) {
            char text[NAME + TITLE + 24];
            snprintf(text, sizeof(text), "%s %s", m->name, said);
            chat_line("", text);
        }
    }
    else if (!strcmp(what, "alone")) {
        alone();
        if (s_watched >= 0) replay_live_over();
        s_watched = -1;
    }
    else if (!strcmp(what, "online")) say_status("the relay is there");
    else if (!strcmp(what, "lobby") && sscanf(rest, "%d %n", &s_me, &n) >= 1) {
        network_capitals(s_title, sizeof(s_title), rest + n);
        s_memberCount = s_chatCount = 0;
        s_status[0] = 0;
        s_joining = 1;
        share_look();
    } else if (!strcmp(what, "chat") && sscanf(rest, "%*d %n", &n) >= 0 && n) {
        const Member *m = member_of(atoi(rest));
        char text[TEXT + 1];
        network_capitals(text, sizeof(text), rest + n);
        if (m) chat_line(m->name, text);
    }
}

static void live(const char *line) {
    if (!strcmp(line, "begin") || !strcmp(line, "end")) link_say(g_linkLobbies, "%s", line);
    else link_say(g_linkLobbies, "run %s", line);
}
static int go_online(void) {
    static char key[1200];
    if (link_up(g_linkLobbies)) return 1;
    read_own();
    if (!network_file("network.key")) return 0;
    snprintf(key, sizeof(key), "%s", network_file("network.key"));
    folder_make_for(key);
    alone();
    s_foundCount = s_chatCount = 0;
    s_status[0] = 0;
    if (!link_start(g_linkLobbies, key, "--relay", s_own.relay)) return 0;
    link_say(g_linkLobbies, "version %s", PORT_VERSION);
    link_say(g_linkLobbies, "name %s", s_own.name);
    link_say(g_linkLobbies, "allow %d", s_allow);
    return 1;
}
static void go_offline(void) {
    g_replayLive = 0;
    if (s_watched >= 0) replay_live_over();
    s_watched = -1;
    link_stop(g_linkLobbies);
    alone();
    s_foundCount = 0;
}
/* For tests: PORT_NET_TEST=host:FILE opens a lobby and writes the invitation there, watch:FILE goes to it and watches the host.
 * map:FILE and run:FILE are hosts that offer one, take:FILE takes what the host offers, and
 * race:FILE races it. */
static void watch_member(const Member *m);
static void test(void) {
    static const char *does;
    static int state;
    const char *file;
    char line[1000] = "";
    FILE *f;
    if (!does && !(does = getenv("PORT_NET_TEST"))) does = "";
    if (!(file = strchr(does, ':'))) return;
    file++;
    if (state == 0 && go_online()) {
        if (does[0] != 'w' && does[0] != 't' && strncmp(does, "race", 4)) link_say(g_linkLobbies, "host THE PIT");
        state = 1;
    } else if (state == 1 && does[0] != 'w' && does[0] != 't' && strncmp(does, "race", 4) && s_invite[0] && (f = fopen(file, "w"))) {
        fprintf(f, "%s\n", s_invite);
        fclose(f);
        if (does[0] != 'h' && !share_test(does[0] == 'r')) port_log("network: there is nothing to offer");
        state = 2;
    } else if (state == 1 && (does[0] == 'w' || does[0] == 't' || !strncmp(does, "race", 4)) && (f = fopen(file, "r"))) {
        if (fgets(line, sizeof(line), f) && strchr(line, '\n')) {
            link_say(g_linkLobbies, "join %.*s", (int)strcspn(line, "\n"), line);
            state = 2;
        }
        fclose(f);
    } else if (state == 2 && does[0] == 'w' && member_of(0) && member_of(0)->allows) {
        watch_member(member_of(0));
        state = 3;
    } else if (state == 2 && (does[0] == 't' || !strncmp(does, "race", 4)) && share_has(0)) state = share_take(0, does[0] == 'r', "ANN") ? 3 : 2;
}
/* In each step, outside of the game. The own run only leaves the game while somebody could watch it. */
static void loop(void) {
    static int allowed = -1, up;
    const char *line;
    int i, wanted;
    ranks_loop();
    test();
    if (!link_up(g_linkLobbies) && !up) return;
    while ((line = link_line(g_linkLobbies))) heard(line);
    if (up && !link_up(g_linkLobbies)) {                 /* it has ended by itself */
        go_offline();
        say_status("the network program has stopped");
    }
    up = link_up(g_linkLobbies);
    if (!s_chats) s_chatCount = 0;
    if (allowed != s_allow) link_say(g_linkLobbies, "allow %d", allowed = s_allow);
    wanted = up && s_me >= 0 && s_allow;
    if (wanted && !g_replayLive) {
        g_replayLive = live;
        replay_live_begin();
    } else if (!wanted && g_replayLive) {
        g_replayLive = 0;
        link_say(g_linkLobbies, "end");
    }
    for (i = 0; i < s_chatCount; i++) if (s_chat[i].left) s_chat[i].left--;
    link_flush(g_linkLobbies);
}

/* ---- the page ---- */
enum Row { R_NAME, R_ALLOW, R_RANKED, R_HOST, R_FOUND, R_PASTE, R_RELAY, R_SAY, R_MEMBER, R_GET, R_SHARE, R_CHAT, R_COPY, R_LEAVE, R_OFFLINE, R_BACK };
typedef struct PageRow { unsigned char what, i; } PageRow;
static PageRow s_rows[2 * MEMBERS + LOBBIES + 11];
static int s_rowCount;
static char s_text[TEXT + 1];
static int s_writes;                        /* the row that is written, + 1 */
static void add(int what, int i) { s_rows[s_rowCount++] = (PageRow){ (unsigned char)what, (unsigned char)i }; }
static int rows(void) {
    int i;
    s_rowCount = 0;
    if (!link_up(g_linkLobbies)) {
        add(R_BACK, 0);
        return s_rowCount;
    }
    if (s_me < 0) {
        add(R_NAME, 0);
        add(R_ALLOW, 0);
        if (g_titleExtra[TITLE_RANKED]->can()) add(R_RANKED, 0);
        add(R_HOST, 0);
        for (i = 0; i < s_foundCount; i++) add(R_FOUND, i);
        add(R_PASTE, 0);
        add(R_RELAY, 0);
        add(R_OFFLINE, 0);
    } else {
        add(R_SAY, 0);
        for (i = 0; i < s_memberCount; i++) {
            add(R_MEMBER, i);
            if (s_members[i].number != s_me && share_has(s_members[i].number)) add(R_GET, i);
        }
        if (share_can()) add(R_SHARE, 0);
        add(R_ALLOW, 0);
        add(R_CHAT, 0);
        if (g_titleExtra[TITLE_RANKED]->can()) add(R_RANKED, 0);
        if (s_invite[0]) add(R_COPY, 0);
        add(R_LEAVE, 0);
    }
    add(R_BACK, 0);
    return s_rowCount;
}
static PageRow row_at(int row) {
    int n = rows();
    return s_rows[row < n ? row : n - 1];
}
static int can_open(void) { return host_options_dir()[0] || getenv("PORT_NETWORK"); }
static void opened(void) {
    s_status[0] = 0;
    if (!go_online()) say_status("evil-net is not beside the game");
    if (s_me >= 0) share_look();
}
static int can_choose(int row) {
    PageRow r = row_at(row);
    if (r.what == R_GET) return share_can_take(s_members[r.i].number);
    return r.what != R_MEMBER || s_members[r.i].number != s_me;
}
void network_place(int level, int stage, char *out, unsigned size) {
    int i;
    if (level) for (i = 0; i < g_titleLevelCount; i++) if (g_titleLevels[i].number == level) {
        snprintf(out, size, g_titleLevels[i].parts > 1 ? "%s %d" : "%s", g_titleLevels[i].name, stage);
        return;
    }
    snprintf(out, size, "-");
}
void network_race(const char *run, const char *who, char *said, size_t size) {
    char where[40];
    int level, stage;
    if (!replay_rival(run, who, &level, &stage)) { snprintf(said, size, "THAT RUN CANNOT BE RACED"); return; }
    network_place(level, stage, where, sizeof(where));
    snprintf(said, size, "PLAY %s: %s RUNS BESIDE YOU", where, who);
}
static void row_text(int row, char *left, char *right, unsigned size) {
    static const char *const k[] = { "NAME", "OTHERS MAY WATCH ME", "RANKED", "HOST A LOBBY", "", "JOIN BY INVITATION", "RELAY", "SAY", "", "", "SHARE", "CHAT", "COPY THE INVITATION", "LEAVE THE LOBBY", "GO OFFLINE", "BACK" };
    PageRow r = row_at(row);
    snprintf(left, size, "%s", k[r.what]);
    switch (r.what) {
    case R_NAME: snprintf(right, size, "%s%s", s_writes == R_NAME + 1 ? s_text : s_own.name, s_writes == R_NAME + 1 ? "-" : ""); break;
    case R_ALLOW:
        if (s_allow && s_watchers) snprintf(right, size, s_watchers == 1 ? "%d WATCHES" : "%d WATCH", s_watchers);
        else snprintf(right, size, s_allow ? "YES" : "NO");
        break;
    case R_CHAT: snprintf(right, size, s_chats ? "YES" : "NO"); break;
    case R_SHARE: share_own_text(right, size); break;
    case R_GET: share_text(s_members[r.i].number, left, right, size); break;
    case R_RELAY: snprintf(right, size, s_own.relay[0] ? "SET" : "NONE"); break;
    case R_FOUND:
        snprintf(left, size, "%s", s_found[r.i].title);
        snprintf(right, size, s_found[r.i].members == 1 ? "%d PLAYER" : "%d PLAYERS", s_found[r.i].members);
        break;
    case R_SAY: if (s_writes == R_SAY + 1) snprintf(left, size, "SAY: %s-", strlen(s_text) > 30 ? s_text + strlen(s_text) - 30 : s_text); break;
    case R_MEMBER:
        snprintf(left, size, "%s", s_members[r.i].name);
        if (s_members[r.i].muted) snprintf(right, size, "MUTED");
        else network_place(s_members[r.i].level, s_members[r.i].stage, right, size);
        break;
    }
}
static void row_note(int row, char *out, unsigned size) {
    PageRow r = row_at(row);
    if (s_status[0]) { snprintf(out, size, "%s", s_status); return; }
    switch (r.what) {
    case R_NAME: snprintf(out, size, s_writes ? "ENTER WHEN IT IS DONE" : "WHAT THE OTHERS CALL YOU, ALSO IN THE RANKED TABLES"); break;
    case R_ALLOW: snprintf(out, size, "ONLY THOSE IN THE SAME LOBBY, FROM THE START OF THE STAGE ON"); break;
    case R_RANKED: snprintf(out, size, "%s", g_titleExtra[TITLE_RANKED]->help); break;
    case R_HOST: snprintf(out, size, "THE OTHERS IN THIS NETWORK SEE IT HERE"); break;
    case R_FOUND: snprintf(out, size, "JOIN"); break;
    case R_PASTE: snprintf(out, size, "COPY THE LINE THAT THE HOST HAS SENT YOU, THEN CHOOSE THIS"); break;
    case R_RELAY: snprintf(out, size, s_own.relay[0] ? "CHOOSE THIS TO USE NONE ANY MORE" : "FOR PLAYERS ELSEWHERE. COPY ITS ADDRESS, THEN CHOOSE THIS"); break;
    case R_SAY: snprintf(out, size, s_writes ? "ENTER TO SEND IT, ESCAPE TO KEEP IT" : s_chats ? "" : "CHAT IS TURNED OFF"); break;
    case R_CHAT: snprintf(out, size, "NO: NOTHING THAT ANYBODY SAYS IS SHOWN"); break;
    case R_MEMBER:
        if (s_members[r.i].number == s_me) snprintf(out, size, "THAT IS YOU");
        else snprintf(out, size, "%s. LEFT, RIGHT: %s", !s_members[r.i].allows ? "NOT TO BE WATCHED" : g_titlePaused ? "WATCH FROM THE MAIN MENU" :
                      strcmp(s_members[r.i].version, PORT_VERSION) ? "WATCH, BUT THEIR GAME IS ANOTHER VERSION" : "WATCH", s_members[r.i].muted ? "HEAR THEM AGAIN" : "MUTE");
        break;
    case R_GET: share_note(s_members[r.i].number, out, size); break;
    case R_SHARE: share_own_note(out, size); break;
    case R_COPY: snprintf(out, size, "FOR SOMEBODY ELSEWHERE. IT HAS THE ADDRESS OF THIS COMPUTER IN IT"); break;
    case R_OFFLINE: snprintf(out, size, "NOBODY IN THIS NETWORK SEES YOU ANY MORE"); break;
    }
}
static void toggle(const int *which) {
    const PortSetting *s;
    int i;
    for (i = 0; (s = host_setting(i)); i++) if (s->value == which) host_setting_move(s, *which ? -1 : 1);
}
static int row_move(int row, int by) {
    if (row_at(row).what == R_SHARE) {
        s_status[0] = 0;
        return share_move(by);
    }
    if (row_at(row).what == R_GET) {
        const Member *m = &s_members[row_at(row).i];
        if (!share_take(m->number, 1, m->name)) return 0;
        say_status("ASKING");
        return 1;
    }
    if (row_at(row).what == R_MEMBER) {
        const Member *m = &s_members[row_at(row).i];
        if (m->number == s_me) return 0;
        s_status[0] = 0;
        link_say(g_linkLobbies, "mute %d %d", m->number, !m->muted);
        return 1;
    }
    if (row_at(row).what != R_ALLOW && row_at(row).what != R_CHAT) return 0;
    toggle(row_at(row).what == R_CHAT ? &s_chats : &s_allow);
    return 1;
}
static void written(int ok) {
    int what = s_writes - 1;
    s_writes = 0;
    if (!ok || !s_text[0]) return;
    if (what == R_NAME) {
        snprintf(s_own.name, sizeof(s_own.name), "%s", s_text);
        network_named();
    } else {
        link_say(g_linkLobbies, "say %s", s_text);
        s_text[0] = 0;
    }
}
static int writing(unsigned pressed) { return s_writes && port_title_writing(pressed); }
/* What was copied elsewhere; at most a line without spaces. */
int network_pasted(char *out, size_t size) {
    char *t = SDL_GetClipboardText();
    out[0] = 0;
    if (t) {
        const char *from = t + strspn(t, " \r\n\t");
        size_t n = strcspn(from, " \r\n\t");
        if (n < size) memcpy(out, from, n), out[n] = 0;
    }
    SDL_free(t);
    return out[0] != 0;
}
static void watch_member(const Member *m) {
    s_watched = m->number;
    s_watchReady = 1;
    snprintf(s_watchedName, sizeof(s_watchedName), "%s", m->name);
    link_say(g_linkLobbies, "watch %d", s_watched);
    say_status(m->level ? "ASKING" : "IT BEGINS WHEN THEY PLAY");
}
static const char *row_choose(int row) {
    PageRow r = row_at(row);
    char line[1000];
    s_status[0] = 0;
    switch (r.what) {
    case R_BACK: return "";
    case R_NAME:
    case R_SAY:
        if (r.what == R_SAY && !s_chats) break;
        if (r.what == R_NAME) snprintf(s_text, sizeof(s_text), "%s", s_own.name);
        s_writes = r.what + 1;
        port_title_write(s_text, r.what == R_NAME ? NAME : TEXT, written);
        break;
    case R_ALLOW: toggle(&s_allow); break;
    case R_CHAT: toggle(&s_chats); break;
    case R_RANKED: port_title_open(TITLE_RANKED); break;
    case R_HOST: link_say(g_linkLobbies, "host %s'S LOBBY", s_own.name); break;
    case R_FOUND:
        link_say(g_linkLobbies, "join %s", s_found[r.i].id);
        say_status("ASKING");
        break;
    case R_PASTE:
        if (!network_pasted(line, sizeof(line))) say_status("nothing has been copied");
        else {
            link_say(g_linkLobbies, "join %s", line);
            say_status("ASKING");
        }
        break;
    case R_RELAY:
        if (s_own.relay[0]) s_own.relay[0] = 0;
        else if (!network_pasted(line, sizeof(line)) || strncmp(line, "http", 4) || strlen(line) >= sizeof(s_own.relay)) {
            say_status("copy its address first: https://...");
            break;
        } else memcpy(s_own.relay, line, strlen(line) + 1);
        network_write_own();
        go_offline();                       /* it is only read when the program starts */
        go_online();
        break;
    case R_MEMBER:
        if (s_members[r.i].allows && !g_titlePaused) watch_member(&s_members[r.i]);
        break;
    case R_GET: say_status(share_take(s_members[r.i].number, 0, "") ? "ASKING" : "one after the other"); break;
    case R_SHARE: share_offer(); break;
    case R_COPY: say_status(SDL_SetClipboardText(s_invite) ? "it cannot be copied" : "copied. send it to them"); break;
    case R_LEAVE: link_say(g_linkLobbies, "leave"); break;
    case R_OFFLINE:
        go_offline();
        return "OFFLINE";
    }
    return 0;
}
/* 1 = still to be read over the game; how many lines from the bottom. */
static void draw_chat(const TitlePage *p, int x, int line, int always) {
    int i;
    for (i = s_chatCount - 1; i >= 0 && line > p->row; i--) {
        if (!always && !s_chat[i].left) break;
        port_title_page_text(x, line, s_chat[i].text, always ? 0.7f : s_chat[i].left < 50 ? (float)s_chat[i].left / 50 : 1);
        line -= p->row;
    }
}
static void page_draw(void) {
    TitlePage p;
    if (s_me < 0 || !port_title_over_begin(&p)) return;
    port_title_page_text(p.x, p.row * 3 / 2, s_title, 1);
    draw_chat(&p, p.x, p.row * 3 / 2 + p.row * (s_chatCount < 4 ? s_chatCount : 4), 1);
    port_title_page_end();
}
static const TitleExtra k_page = { "NETWORK", "LOBBIES, CHAT, WATCHING OTHERS, AND WHO IS THE QUICKEST", can_open, opened, rows, can_choose, row_text, row_note, row_move, writing, page_draw, row_choose };

/* ---- another player's game ---- */
static int watch(int go) {
    if (ranks_watch(go) || share_watch(go)) return 1;
    if (!s_watchReady || !replay_live_ready()) return 0;
    if (!go) return 1;
    s_status[0] = 0;
    return replay_live_show();
}
static void watch_left(void) {
    unwatch();
}
static void watch_words(char *out, unsigned size) {
    snprintf(out, size, replay_live_waits() ? "WAITING FOR %s" : evil_skims() ? "CATCHING UP WITH %s" : "WATCHING %s", s_watchedName);
}
static void draw(void) {
    TitlePage p;
    if (g_titlePaused || g_titleTouring || !s_chatCount || !s_chat[s_chatCount - 1].left || !port_title_over_begin(&p)) return;
    draw_chat(&p, p.row, p.h - p.row, 0);
    port_title_page_end();
}

static void quit(void) {
    go_offline();
    ranks_quit();
}
static void init(void) {
    g_titleExtra[TITLE_NETWORK] = &k_page;
    ranks_init();
    g_titleWatch = watch;
    g_replayLiveLeft = watch_left;
    g_replayLiveWords = watch_words;
}
static const PortSetting k_settings[] = {
    { "spectate", &s_allow, 0, 1, "in a lobby: the other members may watch you play", SETTING_GAME, "OTHERS MAY WATCH ME", "IN A LOBBY: ITS MEMBERS SEE YOUR GAME" },
    { "chat", &s_chats, 0, 1, "in a lobby: what the others say is shown", SETTING_GAME, "CHAT", "IN A LOBBY: WHAT THE OTHERS SAY" },
    { "ranked", &g_ranksSend, 0, 1, "with a server set on the page RANKED: your quickest runs are sent there, with your name",
      SETTING_GAME, "SEND MY RUNS", "TO THE SERVER OF THE PAGE RANKED, WITH YOUR NAME" },
};
const EvilMod evil_network = {
    .name = "network", .settings = k_settings, .settingCount = 3, .init = init, .loop = loop, .draw_over = draw, .quit = quit,
};
