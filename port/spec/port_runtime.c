/* =============================================================================
 * port_runtime.c  --  PC-port runtime services (TARGET_PC)
 * =============================================================================
 * The log, and what is said when the program cannot go on.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

#include "port_runtime.h"
#include "port_hooks.h"
#include "host_options.h"
#include "log_file.h"

#include <signal.h>
#include <string.h>
#include <SDL2/SDL.h>

PortHooks g_portHooks;       /* see port_hooks.h */

void port_log(const char *fmt, ...) {
    char line[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fprintf(stderr, "[port] %s\n", line);
    log_file_line(line);
}

/* A box waits until somebody closes it, so it is only for a player at a desktop: not for a test or
 * a job (host_options_keeps), nor where SDL draws to nowhere or there is no desktop. */
static int player_can_see(void) {
    const char *driver = SDL_GetCurrentVideoDriver();       /* none yet: the one asked for */
    if (!driver) driver = getenv("SDL_VIDEODRIVER");
    if (!host_options_keeps() || getenv("PORT_FAST")) return 0;
    if (driver && (strstr(driver, "offscreen") || strstr(driver, "dummy"))) return 0;
#if defined(__linux__)
    {
        const char *x11 = getenv("DISPLAY"), *wayland = getenv("WAYLAND_DISPLAY");
        if (!(x11 && *x11) && !(wayland && *wayland)) return 0;
    }
#endif
    return 1;
}

/* Whoever started the program from a desktop does not see stderr. Works before SDL_Init too. */
static void show_box(const char *plain, const char *technical) {
    static int once;                /* an error while it is open does not open another */
    const char *log = log_file_name();
    char text[4096];
    if (once || !player_can_see()) return;
    once = 1;
    /* SDL turns these into an event that nobody reads now: Ctrl+C and timeout would do nothing. */
    signal(SIGINT, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    port_spu_set_paused(1);         /* or the last notes sound until it is closed */
    snprintf(text, sizeof(text), log ? "%s\n\n%s\n\nWhat happened before is in the file\n%s" : "%s\n\n%s", plain, technical, log);
    /* With the game's window as its parent it is not hidden behind a fullscreen picture. */
    if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Skullmonkeys", text, SDL_GL_GetCurrentWindow()) != 0) {
        port_log("no message box: %s", SDL_GetError());
    }
}

void port_fail(const char *plain, const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    port_log("%s", line);
    port_log("%s", plain);
    show_box(plain, line);
}

void port_panic(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    port_log("PANIC: %s", line);
    show_box("Something went wrong in the game, and it has to stop.\n"
             "If it happens again, please report it with the line below at\n"
             "https://github.com/alam0rt/evil-engine/issues", line);
    abort();
}
