/* =============================================================================
 * host_main.c  --  PC-port process entry: SDL window + frame driver
 * =============================================================================
 * On PSX the game's frame loop is entered at the asm `main` (@0x800828B0). On
 * PC the host C runtime entry is THIS main(): it brings up the SDL window/GL
 * context, then hands control to the game boot spine via port_game_main() (port_boot.c).
 *
 * There is no build without SDL. For a run without a window: SDL_VIDEODRIVER=offscreen.
 * ========================================================================== */
#include <stdlib.h>
#include <stdio.h>

#include "port_version.h"
#include "port_runtime.h"
#include "port_hal.h"
#include "gpu_choice.h"
#include "host_options.h"
#include "log_file.h"
#include "view.h"

#include <SDL2/SDL.h>
#include "port_gl.h"

/* The PSX picture. The window is a multiple of it (window_scale). */
#define HOST_W 320
#define HOST_H 240

static SDL_Window *g_window;
static SDL_GLContext g_glctx;

/* The desktop's own mode, not a mode change: nothing else on it is disturbed. */
static void set_fullscreen(int on) {
    if (SDL_SetWindowFullscreen(g_window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        port_log("SDL_SetWindowFullscreen failed: %s", SDL_GetError());
        return;
    }
    SDL_ShowCursor(on ? SDL_DISABLE : SDL_ENABLE);
}

void port_window_toggle_fullscreen(void) {
    int on = !(SDL_GetWindowFlags(g_window) & SDL_WINDOW_FULLSCREEN_DESKTOP);
    set_fullscreen(on);
    g_host_options.fullscreen = on;
    host_options_changed();
}

void port_window_show_paused(int paused) {
    SDL_SetWindowTitle(g_window, paused ? "Skullmonkeys (PC port) - paused" : "Skullmonkeys (PC port)");
}

void port_gpu_set_vsync(int on) {
    SDL_GL_SetSwapInterval(on ? 1 : 0);
}

int port_window_refresh(void) {
    SDL_DisplayMode mode;
    const char *env = getenv("PORT_REFRESH");       /* for tests */
    if (env && atoi(env) > 0) return atoi(env);
    int display = SDL_GetWindowDisplayIndex(g_window);
    if (display < 0 || SDL_GetCurrentDisplayMode(display, &mode) != 0 || mode.refresh_rate <= 0) return 60;
    return mode.refresh_rate;
}

#if __SIZEOF_POINTER__ == 4
#  define BITS "32"
#else
#  define BITS "64"
#endif

/* The game can be played without it: say what is missing and go on. */
static void start_optional(Uint32 part, const char *what) {
    if (SDL_InitSubSystem(part) != 0) port_log("%s could not be started, going on without: %s", what, SDL_GetError());
}
/* SDL finds these while the program runs, so without them all is well but for the silence. */
static int s_soundLibrary = 1;
int port_sound_library(void) { return s_soundLibrary; }
static void start_sound(void) {
    static const char *const k_any[] = { "libpulse.so.0", "libasound.so.2" };
    unsigned i;
    start_optional(SDL_INIT_AUDIO, "sound");
    if (SDL_WasInit(SDL_INIT_AUDIO)) return;
    for (i = 0; i < 2; i++) {
        void *library = SDL_LoadObject(k_any[i]);
        if (library) { SDL_UnloadObject(library); return; }
    }
    s_soundLibrary = 0;
    port_log("sound: this system has neither %s nor %s for programs of " BITS " bits. README.md says which package has it", k_any[0], k_any[1]);
}

static const char k_no_start[] =
    "Skullmonkeys cannot use the screen of this computer.\n"
    "It is a " BITS "-bit program: please check that the " BITS "-bit system libraries are\n"
    "installed. README.md says which.";
static const char k_no_window[] =
    "Skullmonkeys cannot open its window, because OpenGL does not work.\n"
    "It is a " BITS "-bit program: please install the " BITS "-bit graphics driver too.\n"
    "README.md says how.";

static void say_chip(void) {
    enum { RENDERER = 0x1F01 };
    const unsigned char *(*get)(unsigned) = (const unsigned char *(*)(unsigned))SDL_GL_GetProcAddress("glGetString");
    const unsigned char *name = get ? get(RENDERER) : 0;
    port_log("graphics: %s", name ? (const char *)name : "?");
}

static int host_sdl_init(void) {
#if defined(__linux__) && defined(SDL_HINT_VIDEODRIVER)
    /* A native file manager's drops may never reach an Xwayland window.
     * Prefer the compositor's protocol, keeping explicit driver choices and X11 fallback. */
    if (getenv("WAYLAND_DISPLAY")) {
        SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "wayland,x11", SDL_HINT_DEFAULT);
    }
#endif
    if (port_unseen()) {                    /* also on a server, which has no screen */
        if (SDL_Init(SDL_INIT_EVENTS) != 0) return -1;
        port_gl_none();
        return 0;
    }
    if (gpu_choice_begin(g_host_options.strong_gpu)) SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "x11", SDL_HINT_DEFAULT);
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        gpu_choice_failed();
        port_fail(k_no_start, "SDL_Init failed: %s", SDL_GetError());
        return -1;
    }
    start_sound();
    start_optional(SDL_INIT_GAMECONTROLLER, "controllers");
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    if (host_options_scripted() && getenv("PORT_SCALE") && atoi(getenv("PORT_SCALE")) > 0) g_host_options.window_scale = atoi(getenv("PORT_SCALE"));     /* tests */
    g_window = SDL_CreateWindow(
        "Skullmonkeys (PC port)",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        (port_view_forced() ? port_view_forced() : g_portJob == PORT_JOB_CHECK ? HOST_H * 16 / 9 : HOST_W) * g_host_options.window_scale,
        (port_view_exact() ? 256 : HOST_H) * g_host_options.window_scale,
        SDL_WINDOW_OPENGL | (g_portJob ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN) | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!g_window) {
        gpu_choice_failed();
        port_fail(k_no_window, "SDL_CreateWindow failed: %s", SDL_GetError());
        return -1;
    }
    g_glctx = SDL_GL_CreateContext(g_window);
    if (!g_glctx) {
        gpu_choice_failed();
        port_fail(k_no_window, "SDL_GL_CreateContext failed: %s", SDL_GetError());
        return -1;
    }
    if (port_gl_load(k_no_window) != 0) {
        gpu_choice_failed();
        return -1;
    }
    say_chip();
    SDL_SetWindowMinimumSize(g_window, HOST_W, HOST_H);
    port_gpu_set_vsync(g_host_options.vsync && !g_portJob);   /* the boot loop paces to 50 Hz */
    if (g_host_options.fullscreen && !g_portJob) set_fullscreen(1);
    /* Hand the window to the GPU backend so it can present (SwapWindow). */
    port_gpu_set_window(g_window);
    port_log("SDL window + GL2.1 context up (%dx%d @%dx, %s).", HOST_W, HOST_H, g_host_options.window_scale, SDL_GetCurrentVideoDriver());
    return 0;
}

static void host_sdl_shutdown(void) {
    if (g_glctx) SDL_GL_DeleteContext(g_glctx);
    if (g_window) SDL_DestroyWindow(g_window);
    SDL_Quit();
}

/* Something to do without a player: no window, no sound, no waiting. mods/replays does it, or mods/own-files. */
static int take_job(int argc, char **argv) {
    int at = 1;
    if (argc > 1 && !strcmp(argv[1], "--verify")) {
        if (argc < 3) return 0;
        g_portJob = PORT_JOB_VERIFY;
        g_portJobFile = argv[2];
        at = 3;
    } else if (argc > 1 && !strcmp(argv[1], "--check")) {
        g_portJob = PORT_JOB_CHECK;
        at = 2;
    } else if (argc > 1 && !strcmp(argv[1], "--export")) {
        if (argc < 3) return 0;
        g_portJob = PORT_JOB_EXPORT;
        g_portJobFile = argv[2];
        at = 3;
        if (argc > 4 && !strcmp(argv[3], "--from")) {
            g_portJobFrom = argv[4];
            at = 5;
        }
    } else if (argc > 1 && !strcmp(argv[1], "--measure")) {
        if (argc < 3) return 0;
        g_portJob = PORT_JOB_MEASURE;
        g_portJobFile = argv[2];
        at = 3;
    } else if (argc > 1 && !strncmp(argv[1], "--", 2)) return 0;
    g_portNamedGame = argc > at ? argv[at] : NULL;
    if (g_portJob) {
        g_portHurry = 1;
        SDL_setenv("PORT_NO_AUDIO", "1", 1);
        SDL_setenv("PORT_LEVEL", "2", 0);       /* the menu is not needed */
    }
    return 1;
}

int main(int argc, char **argv) {
    int bad;
    if (argc == 2 && !strcmp(argv[1], "--version")) {
        puts(PORT_VERSION);
        return 0;
    }
    if (!take_job(argc, argv)) {
        fprintf(stderr, "skullmonkeys [game]\n"
                        "skullmonkeys --version\n"
                        "skullmonkeys --verify RUN [game]   play a kept run without a window; 0 = it is true, 1 = it is not, 2 = not a run\n"
                        "skullmonkeys --export FOLDER [--from SLPS-01501] [game]\n"
                        "                             write the pictures and sounds of the disc, or of that one in the library, as PNG and WAV\n"
                        "skullmonkeys --measure MAP [game]  how far he can jump in that map, and what its things do to him, for the editor\n"
                        "skullmonkeys --check [game]        do the mods that are on change the game? 0 = none does\n");
        return 2;
    }
    if (port_unseen()) g_portHurry = 1;
    log_file_open(PORT_VERSION);
    port_log("Skullmonkeys PC port %s starting.", PORT_VERSION);

    host_options_load();
    if (host_sdl_init() != 0) {
        return 1;
    }

    /* Hand off to the game boot / HAL bring-up loop. */
    bad = port_game_main();
    if (!g_portJob) host_options_save();
    if (g_portJob && !bad) bad = g_portJobResult;

    host_sdl_shutdown();
    /* On the console main never returns, so the destructors of the game's global
     * objects never run. They must not here either: the heap they free into is gone. */
    fflush(NULL);
    _Exit(bad);
}
