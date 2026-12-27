/* =============================================================================
 * log_file.c  --  what the program says, kept in a file for the player to send
 * =============================================================================
 * skullmonkeys.log beside the settings, and skullmonkeys.old.log of the run
 * before. Each line is written at once, so a crash loses none. A crash adds
 * where it was: README.md says how to turn that into names of functions.
 * ========================================================================== */
#ifndef _GNU_SOURCE
#  define _GNU_SOURCE       /* the names of the registers */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "host_options.h"
#include "log_file.h"
#include "port_files.h"
#include "port_hooks.h"

#if defined(__linux__)
#include <execinfo.h>
#include <fcntl.h>
#include <link.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

/* A line in every frame must not fill the disk. The beginning stays, as it says what this computer
 * is; what comes after it starts again each time the file is full. */
enum { KEPT = 256 * 1024, FULL = 1024 * 1024 };

static int  s_file = -1;
static long s_size, s_kept;
static char s_shown[1100], s_repeat[1100];      /* the log; the run that ended in a crash */
static time_t s_start;
static const char *s_version;

/* ---- names of the player -------------------------------------------------- */
static int in_name(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || c == '.' || (c & 0x80);
}

static int starts(const char *s, const char *with, size_t n) {
    return n && strncmp(s, with, n) == 0 && !in_name(s[n]);
}

/* The home folder becomes "~". Its name is in other paths too: /run/media/NAME/stick, /var/home/NAME. */
static void without_names(const char *in, char *out, size_t size) {
    const char *home = getenv("HOME"), *user = getenv("USER");
    size_t homes, users, n = 0;
    char before = 0;
    if (!home) home = "";
    for (homes = strlen(home); homes && home[homes - 1] == '/'; ) homes--;
    if (user && *user) users = strlen(user);
    else {
        for (user = home + homes; user > home && user[-1] != '/'; ) user--;
        users = home + homes - user;
    }
    while (*in && n + 8 < size) {
        size_t skip = 0;
        const char *put = "";
        if (!in_name(before) && starts(in, home, homes)) {
            skip = homes;
            put = "~";
        } else if (before == '/' && starts(in, user, users)) {
            skip = users;
            put = "(user)";
        }
        before = in[skip ? skip - 1 : 0];
        if (skip) n += snprintf(out + n, size - n, "%s", put);
        else out[n++] = *in;
        in += skip ? skip : 1;
    }
    out[n] = 0;
}

/* ---- a crash --------------------------------------------------------------
 * Only what a signal handler may call: no printf, no malloc, no stdio. */
#if defined(__i386__)
#  define REG_AT    REG_EIP
#  define REG_STACK REG_ESP
#elif defined(__x86_64__)
#  define REG_AT    REG_RIP
#  define REG_STACK REG_RSP
#endif
#if defined(REG_AT) && !defined(PORT_SANITIZED)         /* the sanitizers have their own */
enum { MOST_CALLS = 64, OWN_CALLS = 8 };
static const struct { int number; const char *name; } k_signals[] = {
    { SIGSEGV, "SIGSEGV" }, { SIGBUS, "SIGBUS" }, { SIGFPE, "SIGFPE" }, { SIGILL, "SIGILL" }, { SIGABRT, "SIGABRT" },
};
enum { SIGNALS = sizeof(k_signals) / sizeof(k_signals[0]) };
static struct sigaction s_before[SIGNALS];
static volatile sig_atomic_t s_signal;
static void *s_calls[MOST_CALLS + OWN_CALLS];
static char s_maps[256 * 1024];             /* /proc/self/maps; a graphics driver makes it long */
static char s_line[256];
static unsigned s_used;
static char s_build[41];                    /* the linker's number for this very program, which its symbols have too */

extern const char __executable_start[], etext[], _start[];      /* from the linker; where the program starts */

static void put(const char *s, size_t n) {
    while (n-- && s_used < sizeof(s_line)) s_line[s_used++] = *s++;
}

static void put_text(const char *s) { put(s, strlen(s)); }

static void put_number(unsigned long v, unsigned base) {
    char digits[24];
    int i = sizeof(digits);
    do digits[--i] = "0123456789abcdef"[v % base]; while ((v /= base) != 0);
    put(digits + i, sizeof(digits) - i);
}

static void put_line(void) {
    put("\n", 1);
    if (write(s_file, s_line, s_used) < 0) { /* there is nobody to tell */ }
    s_used = 0;
}

static unsigned long hex(const char **p) {
    unsigned long v = 0;
    for (;; (*p)++) {
        if (**p >= '0' && **p <= '9') v = v * 16 + (**p - '0');
        else if (**p >= 'a' && **p <= 'f') v = v * 16 + (**p - 'a' + 10);
        else return v;
    }
}

static void read_maps(void) {
    int f = open("/proc/self/maps", O_RDONLY | O_CLOEXEC);
    size_t used = 0;
    ssize_t n;
    if (f < 0) return;
    while (used < sizeof(s_maps) - 1 && (n = read(f, s_maps + used, sizeof(s_maps) - 1 - used)) > 0) used += n;
    s_maps[used] = 0;
    close(f);
}

static int find_build(struct dl_phdr_info *info, size_t size, void *unused) {
    int i;
    (void)size; (void)unused;
    for (i = 0; i < info->dlpi_phnum; i++) {
        const char *p = (const char *)info->dlpi_addr + info->dlpi_phdr[i].p_vaddr, *end = p + info->dlpi_phdr[i].p_memsz;
        if (info->dlpi_phdr[i].p_type != PT_NOTE) continue;
        while (p + sizeof(ElfW(Nhdr)) <= end) {
            const ElfW(Nhdr) *note = (const ElfW(Nhdr) *)p;
            const unsigned char *id = (const unsigned char *)(note + 1) + ((note->n_namesz + 3) & ~3u);
            unsigned k;
            if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4 && !memcmp(note + 1, "GNU", 4)) {
                for (k = 0; k < note->n_descsz && k < sizeof(s_build) / 2; k++) snprintf(s_build + 2 * k, 3, "%02x", id[k]);
                return 1;
            }
            p = (const char *)id + ((note->n_descsz + 3) & ~3u);
        }
    }
    return 1;                               /* the program is the first, and the libraries do not matter */
}

typedef struct Map { unsigned long from, to; const char *path; size_t length; } Map;

/* One line of it; path is "" for memory without a file. */
static const char *read_map(const char *p, Map *m) {
    const char *end = p + strcspn(p, "\n");
    m->path = p + strcspn(p, "/[\n");
    m->length = end - m->path;
    m->from = hex(&p);
    if (*p == '-') p++;
    m->to = hex(&p);
    return *end ? end + 1 : end;
}

static int in_program(unsigned long at) {
    return at >= (unsigned long)__executable_start && at < (unsigned long)etext;
}

/* Counted from where its file begins, as addr2line wants it. Of the file only the name, not the folder. */
static void put_place(unsigned long at) {
    unsigned long base = 0;
    const char *p, *file = "";
    size_t length = 0, i, name = 0;
    Map m;
    if (in_program(at)) {
        put_text("skullmonkeys+0x");
        put_number(at - (unsigned long)__executable_start, 16);
        return;
    }
    for (p = s_maps; *p; ) {
        p = read_map(p, &m);
        if (m.length && (m.length != length || strncmp(m.path, file, length))) {
            file = m.path;
            length = m.length;
            base = m.from;
        }
        if (at < m.from || at >= m.to) continue;
        if (!m.length) break;
        for (i = 0; i < length; i++) if (file[i] == '/') name = i + 1;
        put(file + name, length - name);
        put_text("+0x");
        put_number(at - base, 16);
        return;
    }
    put_text("0x");
    put_number(at, 16);
}

/* Some graphics drivers do not describe their stack, or it was written over, and the list ends early. Then whatever on the
 * stack looks like a place in the program: the calls are among it, and what was left from earlier ones. */
static void put_guesses(unsigned long sp) {
    const char *p;
    int n = 0;
    Map m;
    sp &= ~(sizeof(sp) - 1);
    for (p = s_maps; *p; ) {
        p = read_map(p, &m);
        if (sp < m.from || sp >= m.to) continue;
        for (; sp < m.to && n < MOST_CALLS; sp += sizeof(sp)) {
            unsigned long at = *(unsigned long *)sp;
            if (!in_program(at)) continue;
            put_text("  perhaps by ");
            put_place(at - 1);
            put_line();
            n++;
        }
        return;
    }
}

/* Something below waits for a lock that the crash left behind: end as if it had not. */
static void too_long(int number) {
    sigset_t set;
    (void)number;
    sigemptyset(&set);
    sigaddset(&set, s_signal);
    raise(s_signal);
    sigprocmask(SIG_UNBLOCK, &set, 0);
}

/* In pieces of a few KB, or a long run would be a hundred thousand calls to the system. */
static char s_run[4096];
static size_t s_runUsed;
static int s_runFile = -1, s_runBad;

static void run_flush(void) {
    size_t at = 0;
    while (at < s_runUsed) {
        ssize_t n = write(s_runFile, s_run + at, s_runUsed - at);
        if (n <= 0) { s_runBad = 1; break; }
        at += n;
    }
    s_runUsed = 0;
}

static void run_put(const char *text, size_t n) {
    if (s_runFile < 0 && !s_runBad) {       /* only when there is something */
        s_runFile = open(s_repeat, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        s_runBad = s_runFile < 0;
    }
    while (n-- && !s_runBad) {
        s_run[s_runUsed++] = *text++;
        if (s_runUsed == sizeof(s_run)) run_flush();
    }
}

static void write_run(void) {
    if (!g_portHooks.crashed || !g_portHooks.crashed(run_put)) return;
    if (!s_runBad) run_flush();
    if (s_runFile >= 0) close(s_runFile);
    put_text(s_runBad ? "  the run could not be written" : "  the run up to here is in the .crash.replay file beside this one");
    put_line();
}

static void crashed(int number, siginfo_t *info, void *context) {
    greg_t *regs = ((ucontext_t *)context)->uc_mcontext.gregs;
    greg_t ip = regs[REG_AT], sp = regs[REG_STACK];
    struct sigaction late = { .sa_handler = too_long };
    int i, n, first, called, whole = 0;

    /* First, so that a mistake in here ends the program instead of coming back. */
    s_signal = number;
    for (i = 0; i < SIGNALS; i++) sigaction(k_signals[i].number, &s_before[i], 0);
    sigaction(SIGALRM, &late, 0);
    alarm(5);

    put_line();
    put_text("CRASH: signal ");
    put_number(number, 10);
    for (i = 0; i < SIGNALS; i++) if (k_signals[i].number == number) {
        put_text(" ");
        put_text(k_signals[i].name);
    }
    if (info->si_code > 0) {
        put_text(", address 0x");
        put_number((unsigned long)info->si_addr, 16);
    } else {
        put_text(", sent by a program");         /* abort() does that too */
    }
    put_text(", after ");
    put_number(time(0) - s_start, 10);
    put_text(" s, version ");
    put_text(s_version);
    if (s_build[0]) {
        put_text(", build ");
        put_text(s_build);
    }
    put_line();
    read_maps();
    put_text("  at ");
    put_place(ip);
    put_line();

    /* A call to where no code is: nothing describes that place, so go on from where it would return to. */
    called = number == SIGSEGV && info->si_code > 0 && (unsigned long)info->si_addr == (unsigned long)ip;
    if (called) {
        regs[REG_AT] = *(greg_t *)sp - 1;
        regs[REG_STACK] = sp + sizeof(greg_t);
    }
    n = backtrace(s_calls, MOST_CALLS + OWN_CALLS);
    /* The handler's own calls come first, and are left out. */
    for (first = 0; first < n && (greg_t)s_calls[first] != regs[REG_AT]; ) first++;
    if (!called) first++;                   /* is there already */
    regs[REG_AT] = ip;
    regs[REG_STACK] = sp;
    for (i = first; i < n; i++) {
        /* In the call, not after it: that may be the next function. The one from above is so already. */
        unsigned long at = (unsigned long)s_calls[i] - !(called && i == first);
        if (at - (unsigned long)_start < 64) whole = 1;     /* nothing called that one */
        put_text("  by ");
        put_place(at);
        put_line();
    }
    if (!whole && n < MOST_CALLS + OWN_CALLS) put_guesses(sp);
    put_text(n == MOST_CALLS + OWN_CALLS ? "  and more" : "  end");
    put_line();
    write_run();                            /* last, as it reads much of what may be broken */
    alarm(0);
    /* Now the program ends as it would have without this, for core dumps, debuggers and scripts: what
     * failed is tried again, and what was sent is sent again. It arrives when this returns. */
    if (info->si_code <= 0) raise(number);
}

static void watch_for_crashes(void) {
    static char stack[64 * 1024] __attribute__((aligned(16)));     /* the usual one may be what is full */
    stack_t other = { .ss_sp = stack, .ss_size = sizeof(stack) };
    struct sigaction action = { .sa_sigaction = crashed, .sa_flags = SA_SIGINFO | SA_ONSTACK };
    int i;
    /* The first time it loads a library, which is not for a signal handler. */
    backtrace(s_calls, 1);
    dl_iterate_phdr(find_build, 0);
    sigaltstack(&other, 0);
    sigemptyset(&action.sa_mask);
    for (i = 0; i < SIGNALS; i++) sigaction(k_signals[i].number, &action, &s_before[i]);
}
#else
static void watch_for_crashes(void) { }
#endif

/* ---- the file ------------------------------------------------------------- */
static void add(const char *text) {
    size_t n = strlen(text);
    if (s_size + (long)n > FULL) {
        static const char k_gap[] = "(the file was full: lines are missing here)\n";
        if (ftruncate(s_file, s_kept) != 0) return;
        s_size = s_kept;
        add(k_gap);
    }
    if (write(s_file, text, n) == (ssize_t)n) s_size += n;
    if (s_size < KEPT) s_kept = s_size;
}

void log_file_open(const char *version) {
    const char *named = getenv("PORT_LOG_FILE");
    char path[1100], old[1100], when[64];
    if (named && *named) {
        snprintf(path, sizeof(path), "%s", named);
        snprintf(s_repeat, sizeof(s_repeat), "%s.crash.replay", named);
    } else {
        /* PORT_FAST: a test as well */
        if (!host_options_keeps() || getenv("PORT_FAST") || !host_options_dir()[0]) return;
        snprintf(path, sizeof(path), "%sskullmonkeys.log", host_options_dir());
        snprintf(s_repeat, sizeof(s_repeat), "%sskullmonkeys.crash.replay", host_options_dir());
        snprintf(old, sizeof(old), "%sskullmonkeys.old.log", host_options_dir());
        file_replace(path, old);    /* there is none the first time */
    }
    s_file = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0600);
    if (s_file < 0) return;
    without_names(path, s_shown, sizeof(s_shown));
    s_size = s_kept = 0;
    s_version = version;
    s_start = time(0);
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M UTC\n", gmtime(&s_start));
    add(when);
    watch_for_crashes();
}

void log_file_line(const char *line) {
    char text[2100];
    if (s_file < 0) return;
    without_names(line, text, sizeof(text) - 1);
    strcat(text, "\n");
    add(text);
}

const char *log_file_name(void) { return s_file < 0 ? 0 : s_shown; }

#else   /* not written for other systems yet */
void log_file_open(const char *version) { (void)version; }
void log_file_line(const char *line) { (void)line; }
const char *log_file_name(void) { return 0; }
#endif
