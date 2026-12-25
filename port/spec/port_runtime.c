/* =============================================================================
 * port_runtime.c  --  PC-port runtime services (TARGET_PC)
 * =============================================================================
 * The bottom of the SPEC/HAL stack: logging, panic, and port_stub(). Every
 * still-unimplemented function (generated weak stub in _autostubs.c, or an
 * aborting HAL body in hal_stubs.c) funnels through port_stub(), which prints
 * the offending symbol and aborts. As real bodies land, the funnel narrows.
 * ========================================================================== */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>

#include "port_runtime.h"
#include "port_hooks.h"
#include "host_options.h"
#include "log_file.h"

#if defined(PORT_HAVE_SDL2)
#  include <signal.h>
#  include <string.h>
#  include <SDL2/SDL.h>
#endif

PortHooks g_portHooks;       /* see port_hooks.h */

/* Set to 1 to keep running (return a zeroed value) instead of aborting on the
 * first unimplemented call. Useful for surveying how far boot gets. */
int g_port_stub_nonfatal = 0;

/* PORT_STUBS_NONFATAL=1: log-and-continue instead of panicking on stubbed
 * functions. Diagnostic mode -- state may corrupt downstream; never rely on
 * behaviour observed under it. */
static void __attribute__((constructor)) port_stub_mode_init(void) {
    const char *v = getenv("PORT_STUBS_NONFATAL");
    if (v && *v && *v != '0') {
        g_port_stub_nonfatal = 1;
    }
}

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
#if defined(PORT_HAVE_SDL2)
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
#else
    return 0;
#endif
}

/* Whoever started the program from a desktop does not see stderr. Works before SDL_Init too. */
static void show_box(const char *plain, const char *technical) {
#if defined(PORT_HAVE_SDL2)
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
#else
    (void)plain; (void)technical; (void)player_can_see;
#endif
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

void port_stub(const char *fn) {
    if (g_port_stub_nonfatal) {
        static const char *last = 0;
        if (fn != last) {           /* de-dup consecutive spam */
            port_log("unimplemented: %s() [continuing]", fn);
            last = fn;
        }
        return;
    }
    port_panic("unimplemented function reached: %s()", fn);
}

/* Weak game-boot entry. host_main() calls this after bringing up the window.
 * Phase 0: aborts on the first HAL call (no game code wired yet). Phase 2: the
 * functional-C boot loop (converted PSX `main`) provides a strong override. */
__attribute__((weak)) int port_game_main(void) {
    port_stub("port_game_main (game boot not yet wired -- Phase 2)");
    return 1;
}

