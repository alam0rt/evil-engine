/* gpu_choice.c  --  laptops with two graphics chips: which one draws.
 *
 * The one that has the screen saves power, the other one is quicker. The drivers choose by variables that are read when they
 * are loaded, so it counts from the start of the program on. They are only set if there is a second chip: with NVIDIA's own
 * driver named where it is not, no window opens at all. In a window of Wayland that driver takes no notice of them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gpu_choice.h"
#include "port_runtime.h"

enum { CHIPS = 8 };
static const char *const k_said[] = { "DRI_PRIME", "__NV_PRIME_RENDER_OFFLOAD", "__GLX_VENDOR_LIBRARY_NAME" };
static int s_set;                           /* these are ours */
extern char **environ;

static int boot_chip(const char *card) {    /* it has the screen when the computer starts; -1 = not a chip */
    char path[80];
    FILE *f;
    int c;
    snprintf(path, sizeof(path), "/sys/class/drm/%s/device/boot_vga", card);
    if (!(f = fopen(path, "r"))) return -1;
    c = getc(f);
    fclose(f);
    return c == '1';
}
/* The driver of a chip that is not that of the screen, or "" */
static const char *second(void) {
    static char driver[40];
    static int known;
    char card[16], path[80], to[256];
    int i, first = 0;
    if (known) return driver;
    known = 1;
    for (i = 0; i < CHIPS; i++) {
        int boot;
        ssize_t n;
        const char *name;
        snprintf(card, sizeof(card), "card%d", i);
        if ((boot = boot_chip(card)) < 0) continue;
        if (boot) { first = 1; continue; }
        snprintf(path, sizeof(path), "/sys/class/drm/%s/device/driver", card);
        if (driver[0] || (n = readlink(path, to, sizeof(to) - 1)) <= 0) continue;
        to[n] = 0;
        name = strrchr(to, '/');
        snprintf(driver, sizeof(driver), "%.39s", name ? name + 1 : to);
    }
    if (!first) driver[0] = 0;
    return driver;
}
int gpu_choice_two(void) { return second()[0] != 0; }

int gpu_choice_begin(int strong) {
    unsigned i;
    if (!strong || !gpu_choice_two() || getenv("PORT_GPU_FAILED")) return 0;
    for (i = 0; i < sizeof(k_said) / sizeof(k_said[0]); i++) if (getenv(k_said[i])) return 0;     /* the player has chosen already */
    if (!strcmp(second(), "nvidia")) {
        if (!getenv("DISPLAY") || !getenv("DISPLAY")[0]) { port_log("graphics: the second chip (nvidia) needs X11, or Xwayland"); return 0; }
        setenv("__NV_PRIME_RENDER_OFFLOAD", "1", 1);
        setenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 1);
    } else setenv("DRI_PRIME", "1", 1);
    s_set = 1;
    port_log("graphics: the second chip (%s) is asked to draw", second());
    return !strcmp(second(), "nvidia");
}

void gpu_choice_failed(void) {
    char line[4096], *args[64];
    size_t n;
    int count = 0;
    char *at;
    FILE *f;
    unsigned i;
    if (!s_set || !(f = fopen("/proc/self/cmdline", "r"))) return;
    n = fread(line, 1, sizeof(line) - 1, f);
    fclose(f);
    if (n == sizeof(line) - 1) return;
    line[n] = 0;
    for (at = line; at < line + n && count < 63; at += strlen(at) + 1) args[count++] = at;
    args[count] = 0;
    for (i = 0; i < sizeof(k_said) / sizeof(k_said[0]); i++) unsetenv(k_said[i]);
    setenv("PORT_GPU_FAILED", "1", 1);
    port_log("graphics: it gives no picture. Once more with the chip of the screen.");
    fflush(NULL);
    execve("/proc/self/exe", args, environ);
}
