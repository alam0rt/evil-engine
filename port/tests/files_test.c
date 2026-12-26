/* cc -Iport/include port/tests/files_test.c -o /tmp/t && /tmp/t
 * Writing files in all the ways it can fail: the old file has to be there afterwards, and nothing else. */
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/resource.h>

#include "../spec/files.c"

static int failed;
static char said[2000];                 /* what the log has of the last try */
void port_log(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(said, sizeof(said), fmt, ap);
    va_end(ap);
}
#define CHECK(what) do { if (!(what)) { printf("files: line %d: %s (the log: %s)\n", __LINE__, #what, said); failed = 1; } } while (0)

static int count(const char *path) {
    Folder *d = folder_open(path);
    int n = 0;
    if (!d) return -1;
    while (folder_next(d)) n++;
    folder_close(d);
    return n;
}
static int holds(const char *path, const char *text) {
    char now[200];
    size_t n;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    n = fread(now, 1, sizeof(now), f);
    fclose(f);
    return n == strlen(text) && !memcmp(now, text, n);
}
static int write_text(const char *path, const char *mode, const char *text, int times) {
    SafeFile s;
    FILE *f = safe_open(&s, path, mode);
    said[0] = 0;
    if (!f) return 0;
    while (times--) fputs(text, f);
    return safe_close(&s);
}
/* As on a full disk: a file cannot be longer than that. */
static void most(rlim_t bytes) {
    struct rlimit r;
    getrlimit(RLIMIT_FSIZE, &r);
    r.rlim_cur = bytes < r.rlim_max ? bytes : r.rlim_max;
    setrlimit(RLIMIT_FSIZE, &r);
}

int main(void) {
    char top[] = "/tmp/files_test-XXXXXX", old[100], path[200], deep[200], name[2000];
    struct rlimit before;
    FileLook look;
    SafeFile s;
    int fd;
    signal(SIGXFSZ, SIG_IGN);
    getrlimit(RLIMIT_FSIZE, &before);
    if (!mkdtemp(top)) return 1;
    snprintf(old, sizeof(old), "%s/old", top);

    /* As it should be. */
    CHECK(write_text(old, "w", "one\n", 1) && holds(old, "one\n") && count(top) == 1);
    CHECK(write_text(old, "wb", "two\n", 2) && holds(old, "two\ntwo\n") && count(top) == 1);
    CHECK(write_text(old, "a", "more\n", 1) && holds(old, "two\ntwo\nmore\n") && count(top) == 1);
    CHECK(write_text(old, "w", "old\n", 1) && holds(old, "old\n"));
    CHECK(file_look(old, &look) == FILE_PLAIN && look.size == 4 && look.time);
    CHECK(safe_open(&s, old, "w") != NULL && fputs("never mind", s.f) >= 0);
    safe_drop(&s);
    CHECK(holds(old, "old\n") && count(top) == 1);

    /* What a program that was ended left behind does not matter. */
    snprintf(path, sizeof(path), "%s.new", old);
    fd = open(path, O_WRONLY | O_CREAT, 0666);
    CHECK(fd >= 0 && write(fd, "half of something else", 22) == 22 && close(fd) == 0);
    CHECK(write_text(old, "w", "old\n", 1) && holds(old, "old\n") && count(top) == 1);

    /* Full: a little is only found out at the end, much while it is written, and when it is added. */
    most(6);
    CHECK(!write_text(old, "w", "new\n", 2) && strstr(said, strerror(EFBIG)) && holds(old, "old\n") && count(top) == 1);
    CHECK(!write_text(old, "w", "new\n", 100000) && strstr(said, old) && holds(old, "old\n") && count(top) == 1);
    CHECK(!write_text(old, "a", "new\n", 1) && strstr(said, strerror(EFBIG)) && holds(old, "old\n"));
    CHECK(!write_text(old, "a", "new\n", 100000) && holds(old, "old\n"));
    snprintf(path, sizeof(path), "%s/first", top);
    CHECK(!write_text(path, "w", "new\n", 2) && !write_text(path, "a", "new\n", 2) && count(top) == 1);
    setrlimit(RLIMIT_FSIZE, &before);
    CHECK(write_text(old, "a", "new\n", 1) && holds(old, "old\nnew\n"));
    CHECK(write_text(old, "w", "old\n", 1));

    /* Folders. */
    snprintf(deep, sizeof(deep), "%s/a//b/c/", top);
    CHECK(folder_make(deep) && folder_make(deep) && file_look(deep, NULL) == FILE_FOLDER && count(deep) == 0 && count(top) == 2);
    snprintf(path, sizeof(path), "%s/d/e/file", top);
    CHECK(folder_make_for(path) && file_look(path, NULL) == FILE_NONE && write_text(path, "w", "x", 1) && count(top) == 3);
    CHECK(folder_make("/") && folder_make(".") && folder_make_for("file") && folder_make_for("/file"));
    CHECK(!folder_make("") && !folder_make(old) && errno == ENOTDIR);
    snprintf(path, sizeof(path), "%s/in it", old);
    CHECK(!folder_make(path) && errno == ENOTDIR && holds(old, "old\n"));
    CHECK(count(path) == -1 && !folder_open(old));

    /* A folder where the file should be; and one that is not there. */
    snprintf(path, sizeof(path), "%s/a", top);
    CHECK(!write_text(path, "w", "new", 1) && strstr(said, strerror(EISDIR)) && file_look(path, NULL) == FILE_FOLDER && count(top) == 3);
    CHECK(!write_text(path, "a", "new", 1) && !file_delete(path) && file_look(path, NULL) == FILE_FOLDER && count(path) == 1);
    snprintf(path, sizeof(path), "%s/none/file", top);
    CHECK(!write_text(path, "w", "new", 1) && !write_text(path, "a", "new", 1));
    memset(name, 'x', sizeof(name) - 1);
    name[sizeof(name) - 1] = 0;
    CHECK(!write_text(name, "w", "new", 1) && !folder_make_for(name));

    /* Nothing may be written there. Whoever is root may. */
    if (geteuid() == 0) puts("files: as root, so without a folder that cannot be written to");
    else {
        chmod(top, 0555);
        CHECK(!safe_open(&s, old, "w") && strstr(said, strerror(EACCES)) && !safe_close(&s));
        CHECK(!file_delete(old) && holds(old, "old\n") && count(top) == 3);
        snprintf(path, sizeof(path), "%s/x/y", top);
        CHECK(!folder_make(path) && errno == EACCES);
        chmod(top, 0755);
    }

    /* Over another one, and away with it. */
    snprintf(path, sizeof(path), "%s/d/e/file", top);
    CHECK(file_replace(old, path) && holds(path, "old\n") && file_look(old, NULL) == FILE_NONE);
    CHECK(file_delete(path) && file_delete(path));
    {
        static const char *const k[] = { "d/e", "d", "a/b/c", "a/b", "a", "" };
        unsigned i;
        for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
            snprintf(path, sizeof(path), "%s/%s", top, k[i]);
            CHECK(rmdir(path) == 0);
        }
    }
    if (!failed) puts("files: ok");
    return failed;
}
