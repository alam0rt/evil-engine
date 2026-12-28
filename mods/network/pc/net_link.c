/* net_link.c  --  evil-net, a program beside this one. One socket is its input and its output; when either program ends,
 * the other reads the end of it. */
#define _GNU_SOURCE
#include <errno.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <SDL2/SDL.h>

#include "network.h"
#include "port_runtime.h"

extern char **environ;
enum { MOST_WAITING = 4 << 20 };            /* a run of some hours, for somebody who comes late */
static int s_socket = -1;
static pid_t s_pid;
static char *s_out;
static size_t s_outCount, s_outRoom;
static char s_in[65536];
static size_t s_inCount, s_inAt;

int link_up(void) { return s_socket >= 0; }

static const char *program(void) {
    static char path[1200];
    const char *env = getenv("PORT_NET");
    char *base;
    if (env) return env;
    if (!(base = SDL_GetBasePath())) return "";
    snprintf(path, sizeof(path), "%sevil-net", base);
    SDL_free(base);
    return path;
}
int link_start(const char *key, const char *relay) {
    const char *name = program();
    char *args[] = { (char *)name, "--key", (char *)key, relay[0] ? "--relay" : 0, (char *)relay, 0 };
    posix_spawn_file_actions_t files;
    int ends[2], bad;
    if (link_up()) return 1;
    if (access(name, X_OK) || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends)) return 0;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, ends[1], 0);
    posix_spawn_file_actions_adddup2(&files, ends[1], 1);
    bad = posix_spawn(&s_pid, name, &files, 0, args, environ);
    posix_spawn_file_actions_destroy(&files);
    close(ends[1]);
    if (bad) {
        port_log("network: %s: %s", name, strerror(bad));
        close(ends[0]);
        return 0;
    }
    s_socket = ends[0];
    s_outCount = s_inCount = s_inAt = 0;
    port_log("network: evil-net started");
    return 1;
}
void link_stop(void) {
    if (!link_up()) return;
    link_flush();
    close(s_socket);
    s_socket = -1;
    s_outCount = 0;
    port_log("network: evil-net left");
}
/* It ends by itself a little after its input has; nobody waits for that. */
static void reap(void) {
    if (s_pid > 0 && !link_up() && waitpid(s_pid, 0, WNOHANG) != 0) s_pid = 0;
}
void link_flush(void) {
    size_t at = 0;
    reap();
    while (link_up() && at < s_outCount) {
        ssize_t n = send(s_socket, s_out + at, s_outCount - at, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (n > 0) at += (size_t)n;
        else if (n < 0 && errno == EINTR) continue;
        else break;                         /* it has no room now; if it is gone, reading says so */
    }
    if (!at) return;
    s_outCount -= at;
    memmove(s_out, s_out + at, s_outCount);
}
void link_say(const char *form, ...) {
    va_list args;
    char line[4400];
    int n;
    if (!link_up()) return;
    va_start(args, form);
    n = vsnprintf(line, sizeof(line) - 1, form, args);
    va_end(args);
    if (n < 0 || n >= (int)sizeof(line) - 1) return;
    line[n++] = '\n';
    if (s_outCount + (size_t)n > s_outRoom) {
        size_t room = s_outRoom ? s_outRoom * 2 : 65536;
        char *more = room <= MOST_WAITING ? realloc(s_out, room) : 0;
        if (!more) {
            port_log("network: evil-net does not take what it is told");
            link_stop();
            return;
        }
        s_out = more;
        s_outRoom = room;
    }
    memcpy(s_out + s_outCount, line, (size_t)n);
    s_outCount += (size_t)n;
}
const char *link_line(void) {
    for (;;) {
        char *start = s_in + s_inAt, *end = memchr(start, '\n', s_inCount - s_inAt);
        ssize_t n;
        if (end) {
            *end = 0;
            s_inAt = (size_t)(end - s_in) + 1;
            return start;
        }
        if (!link_up()) return 0;
        memmove(s_in, start, s_inCount -= s_inAt);
        s_inAt = 0;
        if (s_inCount == sizeof(s_in)) s_inCount = 0;       /* no line of ours is that long */
        n = recv(s_socket, s_in + s_inCount, sizeof(s_in) - s_inCount, MSG_DONTWAIT);
        if (n > 0) s_inCount += (size_t)n;
        else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
            link_stop();
            return 0;
        } else return 0;
    }
}
