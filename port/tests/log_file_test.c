/* What is in the log file, and how large it gets: port/spec/log_file.c. Crashes: tools/check_build.py. */
#define _GNU_SOURCE         /* for log_file.c, before any header */
#include <sys/stat.h>
#include "../spec/log_file.c"
#include "../spec/files.c"

static char s_dir[64], s_text[2 * FULL];
static int s_keeps, s_bad;
PortHooks g_portHooks;
void port_log(const char *fmt, ...) { (void)fmt; }
int host_options_keeps(void) { return s_keeps; }
const char *host_options_dir(void) { return s_dir; }

static const char *path(const char *name) {
    static char p[128];
    snprintf(p, sizeof(p), "%s%s", s_dir, name);
    return p;
}

static const char *text_of(const char *name) {
    FILE *f = fopen(path(name), "r");
    size_t n = f ? fread(s_text, 1, sizeof(s_text) - 1, f) : 0;
    if (f) fclose(f);
    s_text[n] = 0;
    return s_text;
}

static void check(int good, const char *what) {
    if (!good) printf("log file: %s\n", what), s_bad = 1;
}

static void names(const char *line, const char *want) {
    char out[256];
    without_names(line, out, sizeof(out));
    if (strcmp(out, want)) printf("log file: '%s' became '%s'\n", line, out), s_bad = 1;
}

int main(void) {
    int i, fits = 1;
    snprintf(s_dir, sizeof(s_dir), "/tmp/log_file_test.XXXXXX");
    if (!mkdtemp(s_dir)) return 1;
    strcat(s_dir, "/");
    unsetenv("PORT_LOG_FILE");
    unsetenv("PORT_FAST");

    setenv("HOME", "/home/ann/", 1);
    setenv("USER", "ann", 1);
    names("saves: cannot write /home/ann/a.sav", "saves: cannot write ~/a.sav");
    names("/home/ann: /home/ann", "~: ~");
    names("/home/anna/x and /home/ann.b/x", "/home/anna/x and /home/ann.b/x");
    names("/run/media/ann/disc/ann.bin", "/run/media/(user)/disc/ann.bin");
    names("/var/home/ann/x", "/var/home/(user)/x");
    unsetenv("USER");
    names("/media/ann/x", "/media/(user)/x");
    setenv("HOME", "/", 1);
    names("/a//b", "/a//b");
    unsetenv("HOME");
    names("/a//b", "/a//b");

    log_file_open("1");
    log_file_line("a test");
    check(!log_file_name() && access(path("skullmonkeys.log"), F_OK) != 0, "a test wrote one");

    s_keeps = 1;
    log_file_open("1");
    log_file_line("the first run");
    close(s_file);
    log_file_open("1");
    check(strstr(text_of("skullmonkeys.old.log"), "the first run\n") != 0, "the run before is lost");
    log_file_line("the beginning");
    for (i = 0; i < 200000; i++) {
        char line[64];
        snprintf(line, sizeof(line), "line number %d", i);
        log_file_line(line);
        if (i % 1000 == 0) {
            struct stat st;
            if (fstat(s_file, &st) != 0 || st.st_size > FULL || st.st_size != s_size) fits = 0;
        }
    }
    check(fits, "it gets too large");
    text_of("skullmonkeys.log");
    check(strstr(s_text, "the beginning\n") && strstr(s_text, "line number 100\n") && strstr(s_text, "lines are missing here")
          && strstr(s_text, "line number 199999\n"), "the beginning or the end is missing");

    remove(path("skullmonkeys.log"));
    remove(path("skullmonkeys.old.log"));
    rmdir(s_dir);
    if (!s_bad) puts("log file: good");
    return s_bad;
}
