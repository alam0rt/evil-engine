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
struct Link {
    int open, socket;
    pid_t pid;
    char *out;
    size_t outCount, outRoom, inCount, inAt;
    char in[65536];
};
static struct Link s_lobbies, s_ranks;
Link *const g_linkLobbies = &s_lobbies, *const g_linkRanks = &s_ranks;

int link_up(const Link *l) { return l->open; }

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
int link_start(Link *l, const char *key, const char *option, const char *value) {
    const char *name = program();
    char *args[] = { (char *)name, "--key", (char *)key, value[0] ? (char *)option : 0, (char *)value, 0 };
    posix_spawn_file_actions_t files;
    int ends[2], bad;
    if (link_up(l)) return 1;
    if (access(name, X_OK) || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, ends)) return 0;
    posix_spawn_file_actions_init(&files);
    posix_spawn_file_actions_adddup2(&files, ends[1], 0);
    posix_spawn_file_actions_adddup2(&files, ends[1], 1);
    bad = posix_spawn(&l->pid, name, &files, 0, args, environ);
    posix_spawn_file_actions_destroy(&files);
    close(ends[1]);
    if (bad) {
        port_log("network: %s: %s", name, strerror(bad));
        close(ends[0]);
        return 0;
    }
    l->open = 1;
    l->socket = ends[0];
    l->outCount = l->inCount = l->inAt = 0;
    port_log("network: evil-net started");
    return 1;
}
void link_stop(Link *l) {
    if (!link_up(l)) return;
    link_flush(l);
    close(l->socket);
    l->open = 0;
    l->outCount = 0;
    port_log("network: evil-net left");
}
/* It ends by itself a little after its input has; nobody waits for that. */
static void reap(Link *l) {
    if (l->pid > 0 && !link_up(l) && waitpid(l->pid, 0, WNOHANG) != 0) l->pid = 0;
}
void link_flush(Link *l) {
    size_t at = 0;
    reap(l);
    while (link_up(l) && at < l->outCount) {
        ssize_t n = send(l->socket, l->out + at, l->outCount - at, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (n > 0) at += (size_t)n;
        else if (n < 0 && errno == EINTR) continue;
        else break;                         /* it has no room now; if it is gone, reading says so */
    }
    if (!at) return;
    l->outCount -= at;
    memmove(l->out, l->out + at, l->outCount);
}
void link_say(Link *l, const char *form, ...) {
    va_list args;
    char line[4400];
    int n;
    if (!link_up(l)) return;
    va_start(args, form);
    n = vsnprintf(line, sizeof(line) - 1, form, args);
    va_end(args);
    if (n < 0 || n >= (int)sizeof(line) - 1) return;
    line[n++] = '\n';
    if (l->outCount + (size_t)n > l->outRoom) {
        size_t room = l->outRoom ? l->outRoom * 2 : 65536;
        char *more = room <= MOST_WAITING ? realloc(l->out, room) : 0;
        if (!more) {
            port_log("network: evil-net does not take what it is told");
            link_stop(l);
            return;
        }
        l->out = more;
        l->outRoom = room;
    }
    memcpy(l->out + l->outCount, line, (size_t)n);
    l->outCount += (size_t)n;
}
const char *link_line(Link *l) {
    for (;;) {
        char *start = l->in + l->inAt, *end = memchr(start, '\n', l->inCount - l->inAt);
        ssize_t n;
        if (end) {
            *end = 0;
            l->inAt = (size_t)(end - l->in) + 1;
            return start;
        }
        if (!link_up(l)) return 0;
        memmove(l->in, start, l->inCount -= l->inAt);
        l->inAt = 0;
        if (l->inCount == sizeof(l->in)) l->inCount = 0;       /* no line of ours is that long */
        n = recv(l->socket, l->in + l->inCount, sizeof(l->in) - l->inCount, MSG_DONTWAIT);
        if (n > 0) l->inCount += (size_t)n;
        else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
            link_stop(l);
            return 0;
        } else return 0;
    }
}
