/* =============================================================================
 * files.c  --  see port_files.h
 * =============================================================================
 * fsync before the rename: without it some file systems have the new name on the disk
 * before what is in it, and after a power failure there is an empty file in place of the old one.
 * It takes 4 ms on an SSD, a fifth of a step (not measured on a hard disk, which is slower), so files
 * are written where the game stands still: between two stages, on the results screen, in a menu, at the end.
 * What is added while playing (a death, mods/phantoms) does not wait for the disk: only its
 * end can be lost. The folder is not synced either: then it is the old file that is
 * there, which is whole.
 * ========================================================================== */
#define _FILE_OFFSET_BITS 64            /* or a 32-bit program finds no files with large numbers */
#include <dirent.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "port_files.h"
#include "port_runtime.h"

/* What Windows has different. NOT TESTED: nobody has built this there yet. */
#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  include <direct.h>
#  include <io.h>
#  define SEPARATORS "/\\"
static int make_one(const char *path) { return _mkdir(path); }
static int to_disk(FILE *f) { return _commit(_fileno(f)); }
/* rename does not replace a file there. */
int file_replace(const char *from, const char *to) {
    if (MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING)) return 1;
    errno = EACCES;
    return 0;
}
#else
#  define SEPARATORS "/"
static int make_one(const char *path) { return mkdir(path, 0777); }     /* less what umask takes away */
static int to_disk(FILE *f) {
    /* EINVAL: a file system that cannot. */
    return fsync(fileno(f)) == 0 || errno == EINVAL ? 0 : -1;
}
int file_replace(const char *from, const char *to) { return rename(from, to) == 0; }
#endif

/* ---- looking ---------------------------------------------------------------- */

FileKind file_look(const char *path, FileLook *look) {
    struct stat s;
    if (stat(path, &s) != 0) return FILE_NONE;
    if (look) {
        look->size = (unsigned long long)s.st_size;
        look->time = (unsigned)s.st_mtime;
        look->nano = 0;
#ifdef __linux__
        look->nano = (unsigned)s.st_mtim.tv_nsec;
#endif
    }
    return S_ISREG(s.st_mode) ? FILE_PLAIN : S_ISDIR(s.st_mode) ? FILE_FOLDER : FILE_OTHER;
}

int file_delete(const char *path) { return unlink(path) == 0 || errno == ENOENT; }

/* ---- writing ---------------------------------------------------------------- */

static void cannot(const char *path, int why) {
    port_log("files: cannot write %s: %s", path, why ? strerror(why) : "not all of it could be written");
}

FILE *safe_open(SafeFile *s, const char *path, const char *mode) {
    s->f = NULL;
    s->adds = mode[0] == 'a';
    if (strlen(path) >= sizeof(s->path)) {
        cannot(path, ENAMETOOLONG);
        return NULL;
    }
    strcpy(s->path, path);
    snprintf(s->part, sizeof(s->part), "%s.new", path);
    if (s->adds) {
        FileLook now;
        s->was_there = file_look(path, &now) != FILE_NONE;
        s->size = s->was_there ? (long)now.size : 0;
    }
    s->f = fopen(s->adds ? s->path : s->part, mode);
    if (!s->f) cannot(s->adds ? s->path : s->part, errno);
    return s->f;
}

/* Takes back what was written. */
static void undo(SafeFile *s) {
    int done = 1;
    if (!s->adds) remove(s->part);
    else if (!s->was_there) remove(s->path);
    else {
        FILE *f = fopen(s->path, "r+b");
        done = f && ftruncate(fileno(f), s->size) == 0;
        if (f) fclose(f);
    }
    if (!done) port_log("files: %s has half of something at its end: %s", s->path, strerror(errno));
}

int safe_close(SafeFile *s) {
    int ok, why;
    if (!s->f) return 0;
    /* An error of before is remembered by the file, but not its reason. What could not be written is
     * tried once more here, which gives it. */
    errno = 0;
    ok = fflush(s->f) == 0 && !ferror(s->f) && (s->adds || to_disk(s->f) == 0);
    why = errno;
    if (fclose(s->f) != 0 && ok) {
        ok = 0;
        why = errno;
    }
    s->f = NULL;
    if (ok && !s->adds && !file_replace(s->part, s->path)) {
        ok = 0;
        why = errno;
    }
    if (ok) return 1;
    cannot(s->path, why);
    undo(s);
    return 0;
}

void safe_drop(SafeFile *s) {
    if (!s->f) return;
    fclose(s->f);
    s->f = NULL;
    undo(s);
}

/* ---- folders ---------------------------------------------------------------- */

/* The path without its last part, or 0 if there is no more than that. */
static int cut_last(char *path) {
    size_t n = strlen(path);
    while (n && !strchr(SEPARATORS, path[n - 1])) n--;
    while (n && strchr(SEPARATORS, path[n - 1])) n--;
    path[n] = 0;
    return n != 0;
}

int folder_make(const char *path) {
    char above[FILE_PATH];
    if (make_one(path) == 0) return 1;
    if (errno == EEXIST) {
        if (file_look(path, NULL) == FILE_FOLDER) return 1;
        errno = ENOTDIR;
        return 0;
    }
    if (errno != ENOENT) return 0;
    if (strlen(path) >= sizeof(above)) {
        errno = ENAMETOOLONG;
        return 0;
    }
    strcpy(above, path);
    while (*above && strchr(SEPARATORS, above[strlen(above) - 1])) above[strlen(above) - 1] = 0;
    if (!cut_last(above)) {
        errno = ENOENT;
        return 0;
    }
    return folder_make(above) && make_one(path) == 0;
}

int folder_make_for(const char *path) {
    char folder[FILE_PATH];
    if (strlen(path) >= sizeof(folder)) {
        errno = ENAMETOOLONG;
        return 0;
    }
    strcpy(folder, path);
    return !cut_last(folder) || folder_make(folder);    /* the current folder, or the topmost */
}

struct Folder { DIR *d; };

Folder *folder_open(const char *path) {
    Folder *d = malloc(sizeof(*d));
    if (d && !(d->d = opendir(path))) {
        free(d);
        d = NULL;
    }
    return d;
}

const char *folder_next(Folder *d) {
    struct dirent *e;
    while ((e = readdir(d->d)) != NULL) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) return e->d_name;
    return NULL;
}

void folder_close(Folder *d) {
    if (!d) return;
    closedir(d->d);
    free(d);
}
