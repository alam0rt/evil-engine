/* =============================================================================
 * splits_pc.c  --  speedrun timers: a block to read, and LiveSplit's own server
 * =============================================================================
 * LiveSplit listens on TCP port 16834 once its owner has started the server there
 * (Control -> Start TCP Server), and takes a command in each line. It is only spoken to
 * with the setting on, and answers are not read. Nothing here waits: a timer that hangs
 * must never hold up the game.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "evil.h"
#include "play.h"
#include "port_runtime.h"
#include "splits.h"
#include "disc_assets.h"

SplitsBlock g_splits = { "SKULLMONKEYS-RUN", sizeof(SplitsBlock) };

enum { OFF, EACH_STAGE, EACH_LEVEL };
enum { ICON_ROOM = 17, LEVELS = 32 };       /* the 1970's: a way round inside of another level */
static int s_live;
static int s_new;                           /* a new game, before its first stage */
static int s_timed;                         /* LiveSplit's timer was started for this game */
static unsigned s_seen;                     /* a bit for each level of this game */

/* ---- LiveSplit --------------------------------------------------------------- */
#if defined(_WIN32)
/* NOT WRITTEN: nobody has built this there yet. */
static void hang_up(void) { }
static int  call(void) { return 0; }
static void flush(void) { }
static void say(const char *line) { (void)line; }
static int  s_out = -1;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

static int s_out = -1, s_through;           /* through: the call was answered */
static char s_lines[2000];
static size_t s_waiting;

static void hang_up(void) {
    if (s_out >= 0) close(s_out);
    s_out = -1;
    s_waiting = 0;
    s_through = 0;
}
static void lost(int why) {
    port_log("splits: LiveSplit: %s", strerror(why));
    evil_tell("LIVESPLIT DOES NOT ANSWER: START ITS TCP SERVER");
    hang_up();
}
static void flush(void) {
    struct pollfd p = { s_out, POLLOUT, 0 };
    ssize_t n;
    if (s_out < 0 || poll(&p, 1, 0) <= 0) return;
    if (!s_through) {
        int why = 0;
        socklen_t size = sizeof(why);
        if (getsockopt(s_out, SOL_SOCKET, SO_ERROR, &why, &size) < 0) why = errno;
        if (why) { lost(why); return; }
        s_through = 1;
        port_log("splits: LiveSplit is there");
    }
    if (!s_waiting) return;
    n = send(s_out, s_lines, s_waiting, MSG_NOSIGNAL);
    if (n < 0) {
        if (errno != EAGAIN && errno != EINTR) lost(errno);
        return;
    }
    memmove(s_lines, s_lines + n, s_waiting -= (size_t)n);
}
static void say(const char *line) {
    size_t n = strlen(line);
    if (s_out < 0) return;
    if (s_waiting + n + 2 > sizeof(s_lines)) { lost(ETIMEDOUT); return; }
    memcpy(s_lines + s_waiting, line, n);
    memcpy(s_lines + s_waiting + n, "\r\n", 2);
    s_waiting += n + 2;
}
/* PORT_LIVESPLIT=port, for tests. Always this computer. */
static int call(void) {
    struct sockaddr_in to = { .sin_family = AF_INET };
    const char *port = getenv("PORT_LIVESPLIT");
    to.sin_port = htons((unsigned short)(port ? atoi(port) : 16834));
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    hang_up();
    if ((s_out = socket(AF_INET, SOCK_STREAM, 0)) < 0) return 0;
    fcntl(s_out, F_SETFD, FD_CLOEXEC);
    fcntl(s_out, F_SETFL, O_NONBLOCK);
    if (connect(s_out, (struct sockaddr *)&to, sizeof(to)) < 0 && errno != EINPROGRESS) { lost(errno); return 0; }
    return 1;
}
#endif

static void say_time(void) {
    unsigned steps = g_splits.gameSteps, seconds = steps / 50;
    char line[64];
    snprintf(line, sizeof(line), "setgametime %u:%02u:%02u.%02u", seconds / 3600, seconds / 60 % 60, seconds % 60, steps % 50 * 2);
    say(line);
}
static void split(void) {
    if (!s_timed) return;
    say_time();
    say("split");
}

/* ---- what happens ------------------------------------------------------------ */
static void begin(int loaded) {
    g_splits.gameSteps = g_splits.stagesDone = g_splits.deaths = g_splits.stageSteps = 0;
    g_splits.loaded = (unsigned)loaded;
    g_splits.state = SPLITS_BETWEEN;
    s_seen = 0;
    s_timed = 0;
    s_new = !loaded;
}
/* What kind of game it is, is known only now. */
static void first_stage(void) {
    s_new = 0;
    if (evil_play_kind() == EVIL_PLAY_CUSTOM) return;
    g_splits.games++;
    if (!s_live || !call()) return;
    s_timed = 1;
    say("reset");
    say("starttimer");
    say("alwayspausegametime");              /* it only goes on when it is told to */
    say_time();
}

static void event(const EvilEvent *e) {
    if (e->watched) return;
    switch (e->what) {
    case EVIL_GAME_NEW: begin(0); break;
    case EVIL_GAME_LOADED: begin(1); break;
    case EVIL_GAME_FINISHED:
        if (s_live == EACH_LEVEL) split();
        else if (s_timed) say_time();
        g_splits.state = SPLITS_FINISHED;
        s_timed = 0;
        break;
    case EVIL_STAGE_START:
        g_splits.state = SPLITS_PLAYING;
        if (e->again) break;
        if (s_new) first_stage();
        g_splits.kind = evil_play_kind() <= EVIL_PLAY_CUSTOM ? (unsigned)evil_play_kind() : 0;
        g_splits.level = (unsigned)e->kind;
        g_splits.stage = (unsigned)e->count;
        g_splits.stageSteps = 0;
        if (e->kind >= 0 && e->kind < LEVELS && e->kind != ICON_ROOM && !(s_seen >> e->kind & 1)) {
            if (s_seen && s_live == EACH_LEVEL) split();
            s_seen |= 1u << e->kind;
        }
        break;
    case EVIL_STAGE_LEFT:
        g_splits.state = e->again ? SPLITS_MENU : SPLITS_BETWEEN;
        if (e->again) break;
        g_splits.stagesDone++;
        if (s_live == EACH_STAGE) split();
        break;
    case EVIL_STEP:
        if (g_splits.state != SPLITS_PLAYING) break;
        g_splits.stageSteps++;
        if (++g_splits.gameSteps % 5 == 0 && s_timed) say_time();
        break;
    case EVIL_DIED: g_splits.deaths++; break;
    default: break;
    }
}

static void loop(void) { flush(); }
static void quit(void) { flush(); hang_up(); }

static void live_text(char *out, unsigned size) { snprintf(out, size, "%s", s_live == EACH_STAGE ? "EACH STAGE" : s_live == EACH_LEVEL ? "EACH LEVEL" : "OFF"); }
static const PortSetting k_settings[] = {
    { "livesplit", &s_live, 0, 2, "New Game starts the timer of LiveSplit on this computer: 1 = a split after each stage, 2 = after each level",
      SETTING_GAME, "LIVESPLIT", "NEW GAME STARTS ITS TIMER. START ITS TCP SERVER FIRST", .text = live_text },
};

const EvilMod evil_splits = { .name = "splits", .settings = k_settings, .settingCount = 1, .loop = loop, .quit = quit, .event = event };
