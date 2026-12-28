/* replays_pc.c  --  keeps the runs, and plays them. See ../include/replay.h and ../README.md. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL2/SDL.h>

#include "port_version.h"
#include "evil.h"
#include "port_files.h"
#include "port_hal.h"
#include "port_hooks.h"
#include "port_runtime.h"
#include "records.h"
#include "title.h"
#include "replay.h"
#include "view.h"

#define VERSION 1

/* ---- one run ---------------------------------------------------------------- */
typedef struct Keys { unsigned steps; ReplayKeys k; } Keys;     /* the same for so many steps */
typedef struct Change { unsigned at; int view[3]; char *settings; } Change;     /* settings: 0 = the view */
typedef struct Run {
    int level, stage, kind;
    ReplayStart start;
    char *settings, rules[96];
    unsigned steps;
    Keys *keys;       int keyCount, keyRoom;
    Change *changes;  int changeCount, changeRoom;
    ReplaySums *sums; int sumCount, sumRoom;
    ReplayLook *looks; int lookCount, lookRoom;     /* after each step */
} Run;

static void *room_for_one(void *list, int count, int *room, size_t size) {
    if (count < *room) return list;
    *room = *room ? *room * 2 : 64;
    if (!(list = realloc(list, (size_t)*room * size))) abort();
    return list;
}
#define ADD(r, list, n, space) ((r)->list = room_for_one((r)->list, (r)->n, &(r)->space, sizeof(*(r)->list)), &(r)->list[(r)->n++])

static char *copy_text(const char *t) {
    size_t n = strlen(t) + 1;
    char *c = malloc(n);
    if (!c) abort();
    return memcpy(c, t, n);
}
static void empty(Run *r) {
    int i;
    for (i = 0; i < r->changeCount; i++) free(r->changes[i].settings);
    free(r->settings);
    free(r->keys);
    free(r->changes);
    free(r->sums);
    free(r->looks);
    memset(r, 0, sizeof(*r));
}

/* ---- files -------------------------------------------------------------------- *
 * Lines of words. `made` is the version of the program that wrote it. After the start: `k STEPS HELD PRESSED`, `s WHO THINGS LUCK` for each sum, and what
 * changed on the way, `view AT ...` and `set AT ...`. How he looked: `g STEPS DX DY` for each move, and
 * `p SPRITE FRAME FLIP SCALE` before it when that is another picture. */
static int same_picture(const ReplayLook *a, const ReplayLook *b) {
    return a->sprite == b->sprite && a->frame == b->frame && a->flip == b->flip && a->scale == b->scale;
}
static void read_moves(Run *r, ReplayLook *last, unsigned steps, int dx, int dy) {
    while (steps-- && (unsigned)r->lookCount < r->steps) {
        last->x = (short)(last->x + dx);
        last->y = (short)(last->y + dy);
        *ADD(r, looks, lookCount, lookRoom) = *last;
    }
}
/* Without printf and without memory of its own, because a crash writes a run too (crashed, below). */
typedef void (*PutText)(const char *text, size_t n);
static void put_text(PutText put, const char *t) { put(t, strlen(t)); }
static void put_hex(PutText put, unsigned v, int digits) {      /* at least so many */
    char out[8];
    int i = 8;
    do out[--i] = "0123456789abcdef"[v & 15]; while ((v >>= 4) || i > 8 - digits);
    put(out + i, 8 - i);
}
static void put_int(PutText put, int number) {
    char out[12];
    unsigned v = number < 0 ? 0u - (unsigned)number : (unsigned)number;
    int i = sizeof(out);
    do out[--i] = (char)('0' + v % 10); while (v /= 10);
    if (number < 0) out[--i] = '-';
    put(out + i, sizeof(out) - i);
}
/* d = a number, x = in hex, X = that with 8 digits, s = a text; anything else is itself. */
static void put_line(PutText put, const char *form, ...) {
    va_list args;
    va_start(args, form);
    for (; *form; form++) {
        if (*form != '%') { put(form, 1); continue; }
        switch (*++form) {
        case 'd': put_int(put, va_arg(args, int)); break;
        case 'x': put_hex(put, va_arg(args, unsigned), 1); break;
        case 'X': put_hex(put, va_arg(args, unsigned), 8); break;
        default:  put_text(put, va_arg(args, const char *)); break;
        }
    }
    va_end(args);
    put("\n", 1);
}
static void put_looks(PutText put, const Run *r) {
    ReplayLook last = { 0 };
    int i, n;
    for (i = 0; i < r->lookCount; i += n) {
        const ReplayLook *l = &r->looks[i];
        int dx = l->x - last.x, dy = l->y - last.y;
        if (!same_picture(l, &last)) put_line(put, "p %x %d %d %x", l->sprite, l->frame, l->flip, l->scale);
        for (n = 1; i + n < r->lookCount && same_picture(l + n, l) && l[n].x - l[n - 1].x == dx && l[n].y - l[n - 1].y == dy; n++) { }
        put_line(put, "g %d %d %d", n, dx, dy);
        last = l[n - 1];
    }
}
static void put_start(PutText put, const Run *r) {
    int i;
    put_line(put, "made %s\nstage %d %d\nkind %d\nseed %X", PORT_VERSION, r->level, r->stage, r->kind, r->start.seed);
    put_text(put, "player ");
    for (i = 0; i < REPLAY_PLAYER; i++) put_hex(put, r->start.player[i], 2);
    put_line(put, "\nbuttons %x %x %x", r->start.buttons[0], r->start.buttons[1], r->start.buttons[2]);
    put_line(put, "view 0 %d %d %d\nset 0 %s", r->start.view[0], r->start.view[1], r->start.view[2], r->settings);
}
static void put_change(PutText put, const Change *c) {
    if (c->settings) put_line(put, "set %d %s", c->at, c->settings);
    else put_line(put, "view %d %d %d %d", c->at, c->view[0], c->view[1], c->view[2]);
}
static void put_sums(PutText put, const ReplaySums *s) { put_line(put, "s %X %X %X", s->who, s->things, s->luck); }
/* last: the buttons of a step that has only begun, or 0. */
static void put_run(PutText put, const Run *r, const char *rules, const ReplayKeys *last) {
    int i;
    put_line(put, "skullmonkeys replay %d\nrules %s\nsteps %d", VERSION, rules, (int)r->steps + (last != 0));
    put_start(put, r);
    for (i = 0; i < r->changeCount; i++) put_change(put, &r->changes[i]);
    for (i = 0; i < r->keyCount; i++) put_line(put, "k %d %x %x", r->keys[i].steps, r->keys[i].k.held, r->keys[i].k.pressed);
    if (last) put_line(put, "k 1 %x %x", last->held, last->pressed);
    for (i = 0; i < r->sumCount; i++) put_sums(put, &r->sums[i]);
    if (!last) put_looks(put, r);
}
static FILE *s_out;
static void to_file(const char *text, size_t n) { fwrite(text, 1, n, s_out); }
static int write_run(const Run *r, const char *path) {
    SafeFile file;
    if (!(s_out = safe_open(&file, path, "w"))) return 0;
    put_run(to_file, r, r->rules, 0);
    return safe_close(&file);
}

static int next_line(const char **text, char *line, size_t size) {
    size_t n = strcspn(*text, "\n"), some = n < size ? n : size - 1;
    if (!**text) return 0;
    memcpy(line, *text, some);
    line[some] = 0;
    *text += n + ((*text)[n] != 0);
    return 1;
}
typedef struct Reading { ReplayLook look; unsigned steps, viewed; } Reading;       /* what the lines before have said */
static void read_line(Run *r, Reading *w, const char *line) {
    int dx, dy, n, i;
    unsigned at, a, b, c;
    n = 0;
    if (sscanf(line, "k %u %x %x", &at, &a, &b) == 3) {
        Keys *k = ADD(r, keys, keyCount, keyRoom);
        *k = (Keys){ at, { (unsigned short)a, (unsigned short)b } };
        w->steps += at;
    } else if (sscanf(line, "s %x %x %x", &a, &b, &c) == 3) *ADD(r, sums, sumCount, sumRoom) = (ReplaySums){ a, b, c };
    else if (sscanf(line, "g %u %d %d", &at, &dx, &dy) == 3) read_moves(r, &w->look, at, dx, dy);
    else if (sscanf(line, "p %x %d %d %x", &w->look.sprite, &w->look.frame, &w->look.flip, (unsigned *)&w->look.scale) == 4) { }
    else if (sscanf(line, "stage %d %d", &r->level, &r->stage) == 2 || sscanf(line, "steps %u", &r->steps) == 1
             || sscanf(line, "kind %d", &r->kind) == 1 || sscanf(line, "rules %95s", r->rules) == 1 || sscanf(line, "seed %x", &r->start.seed) == 1) { }
    else if (!strncmp(line, "player ", 7)) {
        for (i = 0; i < REPLAY_PLAYER && sscanf(line + 7 + 2 * i, "%2x", &a) == 1; i++) r->start.player[i] = (unsigned char)a;
    } else if (sscanf(line, "buttons %x %x %x", &a, &b, &c) == 3) {
        r->start.buttons[0] = (unsigned short)a;
        r->start.buttons[1] = (unsigned short)b;
        r->start.buttons[2] = (unsigned short)c;
    } else if (!strncmp(line, "view ", 5)) {
        Change v = { 0 };
        if (sscanf(line, "view %u %d %d %d", &v.at, &v.view[0], &v.view[1], &v.view[2]) != 4) return;
        for (i = 0; i < 3; i++) if (v.view[i] < 0 || v.view[i] > VIEW_ZOOM_X) v.view[i] = 0;
        if (w->viewed++) *ADD(r, changes, changeCount, changeRoom) = v;
        else memcpy(r->start.view, v.view, sizeof(v.view));
    } else if (sscanf(line, "set %u %n", &at, &n) == 1 && n) {
        if (!r->settings) r->settings = copy_text(line + n);
        else *ADD(r, changes, changeCount, changeRoom) = (Change){ at, { 0 }, copy_text(line + n) };
    }
}
static int can_play(const Run *r) {
    return r->settings && r->steps && r->level > 0 && r->level < 100 && r->stage > 0 && r->stage < 100
        && r->kind >= EVIL_PLAY_OWN && r->kind <= EVIL_PLAY_CUSTOM;
}
static int read_text(Run *r, const char *text) {
    static char line[8192];
    Reading w = { 0 };
    int version = 0;
    empty(r);
    if (!next_line(&text, line, sizeof(line)) || sscanf(line, "skullmonkeys replay %d", &version) != 1 || version != VERSION) return 0;
    while (next_line(&text, line, sizeof(line))) {
        line[strcspn(line, "\r")] = 0;
        read_line(r, &w, line);
    }
    if (can_play(r) && w.steps == r->steps) return 1;
    empty(r);
    return 0;
}
static int read_run(Run *r, const char *path) {
    FILE *f = fopen(path, "rb");
    char *text = 0;
    size_t size = 0, n = 0;
    int ok;
    empty(r);
    if (!f) return 0;
    do {
        size += 65536;
        if (!(text = realloc(text, size + 1))) abort();
        n += fread(text + n, 1, size - n, f);
    } while (n == size);
    fclose(f);
    text[n] = 0;
    ok = read_text(r, text);
    free(text);
    return ok;
}

/* ---- recording ------------------------------------------------------------------ */
static int s_on = 1, s_ghostOn;
static Run s_ghost;                         /* who runs beside him */
static int s_ghostAt, s_ghostGap;           /* its step here; how many he is later than that */
static Run s_rival;                         /* another player's, to be raced: instead of the own best one */
static char s_rivalName[32];
static int s_isRival;                       /* s_ghost is that one */
static void find_ghost(void), compare_ghost(void);
static Run s_now;                           /* the present one */
static ReplayStart s_loaded;                /* what there was when the last level was loaded */
static int s_recording, s_view[3];
static unsigned s_settings;

/* For those who watch: each line as soon as it is known. Buttons go out when others are pressed, and every few steps. */
enum { LIVE_STEPS = 5 };
void (*g_replayLive)(const char *line);
static int s_live;                          /* 1 = this run goes out */
static unsigned s_sent;                     /* its steps that have */
static void to_live(const char *text, size_t n) {
    static char line[4200];
    static size_t at;
    for (; n; n--, text++) {
        if (*text != '\n') {
            if (at < sizeof(line) - 1) line[at++] = *text;
            continue;
        }
        line[at] = 0;
        at = 0;
        g_replayLive(line);
    }
}
static void live_steps(void) {
    const ReplayKeys *k;
    if (!s_live || s_sent == s_now.steps) return;
    k = &s_now.keys[s_now.keyCount - 1].k;
    put_line(to_live, "k %d %x %x", s_now.steps - s_sent, k->held, k->pressed);
    s_sent = s_now.steps;
}
static void live_end(void) {
    if (!s_live) return;
    live_steps();
    s_live = 0;
    g_replayLive("end");
}
void replay_live_begin(void) {
    int i;
    if (s_live || !s_recording || !g_replayLive || s_now.level > 25) return;   /* the others do not have one's own maps */
    s_live = 1;
    g_replayLive("begin");
    put_start(to_live, &s_now);
    for (i = 0; i < s_now.changeCount; i++) put_change(to_live, &s_now.changes[i]);
    for (i = 0; i < s_now.keyCount; i++) put_line(to_live, "k %d %x %x", s_now.keys[i].steps, s_now.keys[i].k.held, s_now.keys[i].k.pressed);
    for (i = 0; i < s_now.sumCount; i++) put_sums(to_live, &s_now.sums[i]);
    s_sent = s_now.steps;
}
static void record_end(void) {
    s_recording = 0;
    live_end();
}

static void begin(int level, int stage) {
    static char text[4096];
    live_end();
    empty(&s_now);
    s_now.level = level;
    s_now.stage = stage;
    s_now.kind = evil_play_kind();
    s_now.start = s_loaded;
    evil_settings_text(text, sizeof(text));
    s_now.settings = copy_text(text);
    s_settings = evil_settings_sum();
    memcpy(s_view, s_loaded.view, sizeof(s_view));
    s_recording = 1;
    replay_live_begin();
}
static void note_changes(void) {
    int view[3] = { g_playMargin, g_playMarginY, g_playEdge };
    if (memcmp(view, s_view, sizeof(view))) {
        Change *c = ADD(&s_now, changes, changeCount, changeRoom);
        *c = (Change){ s_now.steps, { view[0], view[1], view[2] }, 0 };
        if (s_live) live_steps(), put_change(to_live, c);
        memcpy(s_view, view, sizeof(view));
    }
    if (evil_settings_sum() != s_settings) {
        static char text[4096];
        evil_settings_text(text, sizeof(text));
        Change *c = ADD(&s_now, changes, changeCount, changeRoom);
        *c = (Change){ s_now.steps, { 0 }, copy_text(text) };
        if (s_live) live_steps(), put_change(to_live, c);
        s_settings = evil_settings_sum();
    }
}

/* ---- the same stage once more --------------------------------------------------------- */
static int s_again;                         /* 1 = asked for, 2 = it is being loaded */
static ReplayStart s_againFrom;
/* From exactly where this run began, chance included. In a game that goes on from level to level
 * a life would come back with it, so only in the others. */
static int key(int sym) {
    if (sym != SDLK_F5) return 0;
    if (s_recording && (s_now.kind == EVIL_PLAY_CUSTOM || s_now.kind == EVIL_PLAY_OWN) && !s_again) s_again = 1;
    return 1;
}

/* ---- playing ----------------------------------------------------------------------- */
enum { NOTHING, ASKED, PLAYING };
static Run s_shown;
static int s_playing;
static unsigned s_at, s_left;               /* the step; how many more with these buttons */
static int s_key, s_change, s_differs;      /* s_differs: the step from which on it is another game, or -1 */

static void (*s_over)(int step);            /* mods are being checked, see check.c */

/* ---- another player's run, while they play it ---- *
 * The lines go to the run that is shown, or to the one after it. The steps that have not come yet are waited for. */
enum { LIVE_FIRST = 40, LIVE_FAR = 150, LIVE_NEAR = 45 };       /* so many steps before it begins; when it hurries, and until when */
static Run s_next;                          /* what they play after s_shown */
static Reading s_reading;                   /* of s_into */
static Run *s_into;                         /* 0 = nothing is coming */
static int s_watched, s_complete, s_nextComplete;       /* another player is watched; that run is all there */
static int s_waits;                         /* there is no step to show now */
static int s_ended;                         /* they are not to be watched any more */
void (*g_replayLiveLeft)(void);

static void live_forget(void) {
    if (!s_watched) return;
    s_watched = s_waits = 0;
    s_into = 0;
    empty(&s_next);
    evil_skim(0);
    if (g_replayLiveLeft) g_replayLiveLeft();
}
void replay_live_line(const char *line) {
    if (!strcmp(line, "begin")) {
        s_watched = 1;
        s_ended = 0;
        empty(&s_next);                     /* one that they have left too, before it was shown */
        s_nextComplete = 0;
        s_reading = (Reading){ 0 };
        s_into = &s_next;
    } else if (!strcmp(line, "end")) {
        if (s_into == &s_next) s_nextComplete = 1;
        else if (s_into) s_complete = 1;
        s_into = 0;
    } else if (s_into) {
        read_line(s_into, &s_reading, line);
        s_into->steps = s_reading.steps;
    }
}
void replay_live_over(void) {               /* no more will come; what is there is shown to its end */
    if (s_into) replay_live_line("end");
    s_ended = 1;
    if (s_playing == NOTHING && !replay_live_ready()) live_forget();
}
int replay_live_ready(void) {
    return s_watched && can_play(&s_next) && (s_nextComplete || s_next.steps >= LIVE_FIRST);
}
int replay_live_show(void) {
    if (s_playing != NOTHING || !replay_live_ready()) return 0;
    empty(&s_shown);
    s_shown = s_next;
    memset(&s_next, 0, sizeof(s_next));
    s_complete = s_nextComplete;
    s_nextComplete = 0;
    if (s_into) s_into = &s_shown;
    s_playing = ASKED;
    record_end();
    replay_go(s_shown.level, s_shown.stage);
    return 1;
}
int replay_live_waits(void) { return s_watched && s_waits; }
/* Whoever comes late sees what was until then quickly. */
static void live_speed(void) {
    unsigned behind = s_shown.steps - s_at;
    if (s_complete && !s_next.steps) behind = 0;
    if (behind > LIVE_FAR) evil_skim(1);
    else if (behind < LIVE_NEAR) evil_skim(0);
}

static void stop(void) {
    if (s_playing == PLAYING) {
        g_viewKept = 0;
        evil_watch_end();
        if (s_over) { }
        else if (s_differs >= 0) port_log("replay: level %d stage %d: another game from step %d on", s_shown.level, s_shown.stage, s_differs);
        else port_log("replay: level %d stage %d: the same in all %u of %u steps", s_shown.level, s_shown.stage, s_at, s_shown.steps);
    }
    s_playing = NOTHING;
}
static int play_file(const char *path) {
    if (s_playing || !read_run(&s_shown, path)) return 0;
    s_playing = ASKED;
    record_end();
    replay_go(s_shown.level, s_shown.stage);
    return 1;
}
int replay_check(const char *text, void (*over)(int step)) {
    if (s_playing || !read_text(&s_shown, text)) return 0;
    s_playing = ASKED;
    record_end();
    s_over = over;
    replay_go(s_shown.level, s_shown.stage);
    return 1;
}
static void check_over(int step) {
    void (*over)(int step) = s_over;
    stop();
    s_over = 0;
    over(step);                             /* and maybe begins the next */
}
static void apply(const int *view) {
    g_playMargin = view[0];
    g_playMarginY = view[1];
    g_playEdge = view[2];
}

static void verified(void);
int replay_begins(ReplayStart *s) {
    int i;
    if (s_playing == PLAYING && g_portJob == PORT_JOB_VERIFY) verified();   /* it goes on after the end of the stage */
    record_end();
    if (s_playing == ASKED) {
        s_playing = PLAYING;
        s_at = s_left = 0;
        s_key = s_change = 0;
        s_differs = -1;
        s_waits = 0;
        if (s_over) evil_check(check_keeps);
        else {
            evil_watch((EvilPlay)s_shown.kind, s_shown.settings);
            g_viewKept = 1;
        }
        apply(s_shown.start.view);
        *s = s_shown.start;
        return 1;
    }
    if (s_over) check_over(CHECK_STOPPED);
    if (s_playing == PLAYING) live_forget();
    stop();
    if (s_again == 2) {
        memcpy(s_againFrom.view, s->view, sizeof(s->view));     /* that is as it is now */
        *s = s_againFrom;
    }
    s_loaded = *s;
    i = s_again == 2;
    s_again = 0;
    return i;
}

static ReplayKeys s_keys;                   /* of this step */
/* For --verify: under which rules it is really played, from step to step. A run only says so. */
static char s_rules[sizeof(s_shown.rules)];
static int s_original, s_mixed;
static void note_rules(void) {
    char rules[sizeof(s_rules)];
    if (!s_at) s_original = 1;
    if (evil_unofficial()) s_original = 0;
    evil_rules(rules, sizeof(rules));
    if (!s_at) strcpy(s_rules, rules);
    else if (strcmp(rules, s_rules)) s_mixed = 1;
}
/* ... and what of it is so. */
static void verified(void) {
    const char *rules = records_key_of(s_shown.kind, s_original, s_rules);
    int test = !strcmp(s_shown.rules, "test") || !strcmp(s_shown.rules, "crash"), bad = 1;  /* a crash or a test has not worked them out */
    char time[32];
    static int said;
    if (said++) return;                     /* a step or two may still come */
    records_time(time, sizeof(time), s_at);
    printf("level %d stage %d\nrules %s\nsteps %u\ntime %s\nfinished %s\n", s_shown.level, s_shown.stage, s_mixed ? "mixed" : rules, s_at, time,
           evil_finished() ? "yes" : "no");
    if (s_differs >= 0) printf("NOT TRUE: another game from step %d on\n", s_differs);
    else if (s_at < s_shown.steps) printf("NOT TRUE: the stage was left after %u of %u steps\n", s_at, s_shown.steps);
    else if (!test && (s_mixed || strcmp(rules, s_shown.rules))) printf("NOT TRUE: it says that it was played under %s\n", s_shown.rules);
    else {
        printf("TRUE: the same in all %d sums\n", s_shown.sumCount);
        bad = 0;
    }
    fflush(stdout);
    g_portJobResult = bad;
    port_pad_request_quit();
}
int replay_next(ReplayKeys *k) {
    static int tried, restarted, job = 1;
    const char *test = tried ? 0 : getenv("PORT_REPLAY");
    tried = 1;
    if (job) {
        job = 0;
        if (g_portJob == PORT_JOB_CHECK) check_begin();
        else if (g_portJob == PORT_JOB_VERIFY && !play_file(g_portJobFile)) {
            fprintf(stderr, "%s: not a run\n", g_portJobFile);
            port_pad_request_quit();
        }
    }
    if (test && !play_file(test)) port_log("replay: cannot read %s", test);
    if (s_playing == PLAYING && s_over && (s_differs >= 0 || s_at >= s_shown.steps || k->pressed)) {
        check_over(s_differs >= 0 || s_at >= s_shown.steps ? s_differs : CHECK_STOPPED);
        return s_playing == ASKED ? 0 : -1;
    }
    if (s_playing == PLAYING && s_watched) {
        live_speed();
        /* One step stays in hand while more are to come: after a pause there has to be one. */
        s_waits = s_at + !s_complete >= s_shown.steps;
        if (s_waits && k->pressed & 0x800) return -1;       /* Start: there is nothing to pause */
        if (s_waits && s_complete && replay_live_ready()) {
            stop();
            replay_live_show();
            return 0;
        }
        if (s_waits) return s_complete && s_ended ? -1 : 2;
    }
    if (s_playing == PLAYING) {
        if (s_at >= s_shown.steps && g_portJob == PORT_JOB_VERIFY) verified();
        if (s_at >= s_shown.steps) return -1;
        for (; s_change < s_shown.changeCount && s_shown.changes[s_change].at <= s_at; s_change++) {
            const Change *c = &s_shown.changes[s_change];
            if (s_over) continue;
            if (c->settings) evil_watch_set(c->settings);
            else apply(c->view);
        }
        *k = s_shown.keys[s_key].k;
        return 1;
    }
    if (s_recording && !restarted && getenv("PORT_RECORD")) s_again = 1;     /* a test begins as the menu does it */
    if (s_again == 1 && s_recording) {
        restarted = 1;
        s_again = 2;
        s_againFrom = s_now.start;
        replay_go(s_now.level, s_now.stage);
    }
    s_keys = *k;
    if (s_recording) note_changes();
    return 0;
}

void replay_done(const ReplaySums *(*sums)(void)) {
    if (s_playing == PLAYING) {
        if (g_portJob == PORT_JOB_VERIFY) note_rules();
        if (++s_left == s_shown.keys[s_key].steps) {
            s_left = 0;
            s_key++;
        }
        if (++s_at % REPLAY_CHECK == 0 && s_differs < 0 && (int)(s_at / REPLAY_CHECK) <= s_shown.sumCount) {
            const ReplaySums *now = sums(), *then = &s_shown.sums[s_at / REPLAY_CHECK - 1];
            if (!memcmp(now, then, sizeof(*now))) return;
            s_differs = (int)s_at - REPLAY_CHECK;
            if (!s_over) port_log("replay: not the same at step %u:%s%s%s", s_at, now->who != then->who ? " Klaymen" : "",
                     now->things != then->things ? " things" : "", now->luck != then->luck ? " luck" : "");
        }
        return;
    }
    if (!s_recording) return;
    replay_look(ADD(&s_now, looks, lookCount, lookRoom));
    if (s_now.steps == 0) find_ghost();
    if (s_now.keyCount && memcmp(&s_now.keys[s_now.keyCount - 1].k, &s_keys, sizeof(s_keys))) live_steps();
    if (s_now.keyCount && !memcmp(&s_now.keys[s_now.keyCount - 1].k, &s_keys, sizeof(s_keys))) s_now.keys[s_now.keyCount - 1].steps++;
    else *ADD(&s_now, keys, keyCount, keyRoom) = (Keys){ 1, s_keys };
    if (s_ghost.lookCount) compare_ghost();
    if (++s_now.steps - s_sent >= LIVE_STEPS) live_steps();
    if (s_now.steps % REPLAY_CHECK == 0) {
        ReplaySums *now = ADD(&s_now, sums, sumCount, sumRoom);
        *now = *sums();
        if (s_live) live_steps(), put_sums(to_live, now);
    }
}

/* ---- which ones are kept --------------------------------------------------------------- */
static const char *folder(void) {
    static char dir[1100];
    const char *env = getenv("PORT_REPLAYS");
    if (dir[0]) return dir;
    if (env) snprintf(dir, sizeof(dir), "%s/", env);
    else if (host_options_keeps() && host_options_dir()[0]) snprintf(dir, sizeof(dir), "%sreplays/", host_options_dir());
    else return dir;
    folder_make(dir);
    return dir;
}
const char *replay_folder(void) { return folder(); }
int replay_show(const char *path) { return play_file(path); }
void (*g_replayKept)(const char *file);
static int file_of(char *out, size_t size, int level, int stage, const char *rules) {
    if (!folder()[0]) return 0;
    return snprintf(out, size, "%s%d-%d-%s.replay", folder(), level, stage, rules) < (int)size;
}
/* The quickest one under the rules of this run; they are known after its first step. */
static void find_ghost(void) {
    char path[1300];
    const char *test = getenv("PORT_GHOST");
    int i;
    empty(&s_ghost);
    s_ghostAt = s_ghostGap = s_isRival = 0;
    if (test) s_ghostOn = read_run(&s_ghost, test);
    else if ((s_isRival = s_rival.lookCount && s_rival.level == s_now.level && s_rival.stage == s_now.stage)) {
        s_ghost.level = s_rival.level;
        s_ghost.stage = s_rival.stage;
        for (i = 0; i < s_rival.lookCount; i++) *ADD(&s_ghost, looks, lookCount, lookRoom) = s_rival.looks[i];
    } else if (s_ghostOn && file_of(path, sizeof(path), s_now.level, s_now.stage, records_key())) read_run(&s_ghost, path);
    if (s_ghost.level != s_now.level || s_ghost.stage != s_now.stage) empty(&s_ghost);
}
int replay_rival(const char *path, const char *who, int *level, int *stage) {
    empty(&s_rival);
    if (!path || !read_run(&s_rival, path) || !s_rival.lookCount) {
        empty(&s_rival);
        return 0;
    }
    snprintf(s_rivalName, sizeof(s_rivalName), "%s", who);
    *level = s_rival.level;
    *stage = s_rival.stage;
    if (s_recording && s_now.steps) {       /* he is in a stage already: from here on, if it is that one */
        find_ghost();
        s_ghostAt = (int)s_now.steps;
    }
    port_log("replay: %s is to be raced in level %d stage %d%s", who, *level, *stage, s_isRival ? ", from now on" : "");
    return 1;
}
/* From records: the present run is the quickest under these rules. */
static void best(int level, int stage, const char *rules) {
    char path[1300];
    if (!s_on || s_now.level != level || s_now.stage != stage || !s_now.steps || !file_of(path, sizeof(path), level, stage, rules)) return;
    snprintf(s_now.rules, sizeof(s_now.rules), "%s", rules);
    if (!write_run(&s_now, path)) return;
    port_log("replay: kept level %d stage %d, %u steps", level, stage, s_now.steps);
    if (g_replayKept) g_replayKept(strrchr(path, '/') + 1);
}

static void test_write(void) {
    const char *test = getenv("PORT_RECORD");
    if (!test || !s_now.steps) return;
    snprintf(s_now.rules, sizeof(s_now.rules), "test");
    write_run(&s_now, test);
}
static void event(const EvilEvent *e) {
    if (e->watched) {
        if (e->what == EVIL_STAGE_START && !e->again && s_playing == PLAYING) replay_first();
        return;
    }
    if (e->what == EVIL_STAGE_START && !e->again && s_on) begin(e->kind, e->count);
    /* What a code does is not in the buttons. */
    if (e->what == EVIL_CODE) {
        record_end();
        empty(&s_now);
    }
    if (e->what == EVIL_STAGE_LEFT && s_recording) {
        record_end();
        test_write();
    }
}
/* The Hall of Records asks for the run of one of its rows. */
static int hall(const TitleHall *row, int play) {
    char path[1300];
    if (!row->level || !file_of(path, sizeof(path), row->level, row->stage, row->rules)) return 0;
    return play ? play_file(path) : file_look(path, 0) == FILE_PLAIN;
}
/* When the ghost was where he is now: looked for a little before and after the last such place, so that a
 * way that crosses itself does not confuse it. Away from the ghost's way the last answer stays. */
static void compare_ghost(void) {
    enum { BACK = 100, ON = 500, NEAR = 40 };
    const ReplayLook *he = &s_now.looks[s_now.lookCount - 1];
    int i, best = -1, least = NEAR * NEAR;
    for (i = s_ghostAt > BACK ? s_ghostAt - BACK : 0; i < s_ghostAt + ON && i < s_ghost.lookCount; i++) {
        int dx = s_ghost.looks[i].x - he->x, dy = s_ghost.looks[i].y - he->y, far;
        if (abs(dx) > NEAR || abs(dy) > NEAR) continue;
        far = dx * dx + dy * dy;
        if (far < least || (far == least && best >= 0 && abs(i - (int)s_now.steps) < abs(best - (int)s_now.steps))) {
            least = far;
            best = i;
        }
    }
    if (best < 0) return;
    s_ghostAt = best;
    s_ghostGap = (int)s_now.steps - best;
}
static void draw_ghost(void) {
    TitlePage p;
    char text[80], time[32];
    if (!(s_ghostOn || s_isRival) || !s_recording || !s_now.steps || g_titlePaused || !s_ghost.lookCount) return;
    if (s_now.steps <= (unsigned)s_ghost.lookCount) ghost_draw(&s_ghost.looks[s_now.steps - 1]);
    if (!port_title_over_begin(&p)) return;
    records_time(time, sizeof(time), (unsigned)abs(s_ghostGap));
    if (s_isRival) snprintf(text, sizeof(text), "%s %s %s", s_rivalName, s_ghostGap > 0 ? "IS AHEAD BY" : "IS BEHIND BY", time);
    else snprintf(text, sizeof(text), "%s %s", s_ghostGap > 0 ? "BEHIND" : "AHEAD", time);
    if (s_ghostGap) port_title_page_text((p.w - port_title_page_width(text)) / 2, p.row * 5 / 2, text, 0.8f);
    port_title_page_end();
}
void (*g_replayLiveWords)(char *out, unsigned size);
static void draw(void) {
    TitlePage p;
    char now[32], all[32], text[80];
    draw_ghost();
    if (s_over) {
        check_draw();
        return;
    }
    if (s_playing != PLAYING || g_titlePaused || !port_title_over_begin(&p)) return;
    records_time(now, sizeof(now), s_at);
    records_time(all, sizeof(all), s_shown.steps);
    snprintf(text, sizeof(text), "REPLAY %s OF %s", now, all);
    if (s_watched && g_replayLiveWords) g_replayLiveWords(text, sizeof(text));
    port_title_page_text((p.w - port_title_page_width(text)) / 2, p.row * 3 / 2, text, 1);
    if (s_differs >= 0) {
        const char *say = "NOT AS IT WAS PLAYED: ANOTHER VERSION OF THE GAME";
        port_title_page_text((p.w - port_title_page_width(say)) / 2, p.row * 5 / 2, say, 0.7f);
    }
    port_title_page_end();
}
static void quit(void) {
    if (s_recording) test_write();
    record_end();
    stop();
}
/* The present run with the step it was in, so that the crash can be had again. In a signal handler: see put_run. */
static int crashed(PutText put) {
    if (!s_recording || !s_now.settings || s_now.kind < EVIL_PLAY_OWN || s_now.kind > EVIL_PLAY_CUSTOM) return 0;
    put_run(put, &s_now, "crash", &s_keys);
    return 1;
}
static void init(void) {
    g_portHooks.crashed = crashed;
    g_recordsBest = best;
    g_titleReplay = hall;
    g_titleCheck = check_row;
}

static const PortSetting k_settings[] = {
    { "replays", &s_on, 0, 1, "with records: keep the buttons of the quickest run of each stage, in the folder replays beside this file",
      SETTING_GAME, "REPLAYS", "WITH RECORDS: KEEPS THE QUICKEST RUN OF EACH STAGE" },
    { "ghost", &s_ghostOn, 0, 1, "with replays: your quickest run of the stage is there too, as a ghost",
      SETTING_GAME, "GHOST", "WITH REPLAYS: YOUR QUICKEST RUN, BESIDE THE PRESENT ONE" },
};
const EvilMod evil_replays = {
    .name = "replays", .settings = k_settings, .settingCount = 2, .init = init, .key = key, .draw_over = draw, .event = event, .quit = quit,
};
