/* =============================================================================
 * folders.c  --  which folders there are, and what is in them
 * =============================================================================
 *     <settings folder>/mods/<name>/     mods that are only files, in the order of their names
 *     <settings folder>/assets/          the player's own, over all of those
 * PORT_ASSETS names another folder with these two in it; without it, tests use none.
 * ========================================================================== */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

#include "crc32.h"
#include "disc_assets.h"
#include "evil.h"
#include "formats.h"
#include "own_files.h"
#include "port_runtime.h"

enum { MOST_FOLDERS = 64, MOST_ENTRIES = 20000, NAME = 100 };
static struct { char path[1400], name[NAME]; } s_folders[MOST_FOLDERS];
static int s_count;
/* Everything with a number, "sprites" and "sounds"; later folders come later. */
typedef struct Entry { char kind[8]; unsigned id; int folder; char name[NAME]; } Entry;
static Entry *s_entries;
static int s_entryCount;

static const char *root(void) {
    static char dir[1024];
    const char *env = getenv("PORT_ASSETS");
    if (env && *env) return env;
    if (host_options_scripted()) return NULL;
    snprintf(dir, sizeof(dir), "%s", host_options_dir());
    if (dir[0]) dir[strlen(dir) - 1] = 0;
    return dir[0] ? dir : NULL;
}
static int is_folder(const char *path) { struct stat s; return stat(path, &s) == 0 && S_ISDIR(s.st_mode); }

unsigned own_stamp(const char *path) {
    struct stat s;
    unsigned v;
    if (stat(path, &s) != 0) return 0;
    v = (unsigned)s.st_mtime * 2654435761u ^ (unsigned)s.st_size * 40503u;
#ifdef __linux__
    v ^= (unsigned)s.st_mtim.tv_nsec * 31u;
#endif
    return v ? v : 1;
}

static int by_name(const void *a, const void *b) { return strcasecmp(a, b); }
static void look(const char *kind, int folder) {
    char path[1800];
    DIR *d;
    struct dirent *e;
    snprintf(path, sizeof(path), "%s/%s", s_folders[folder].path, kind);
    if (!(d = opendir(path))) return;
    while ((e = readdir(d))) {
        char digits[9], *end;
        unsigned id;
        int i;
        const char *dot = strrchr(e->d_name, '.');
        if (e->d_name[0] == '.' || strlen(e->d_name) >= NAME) continue;
        if (!strcmp(kind, "sounds") && (!dot || strcasecmp(dot, ".wav"))) continue;
        snprintf(digits, sizeof(digits), "%.8s", e->d_name);
        id = (unsigned)strtoul(digits, &end, 16);
        if (end != digits + 8 || !id) {
            snprintf(path, sizeof(path), "%s/%s/%s", s_folders[folder].path, kind, e->d_name);
            own_say(path, "has to begin with the eight digits of its number");
            continue;
        }
        if (s_entryCount == MOST_ENTRIES) break;
        for (i = 0; i < s_entryCount; i++) {
            if (s_entries[i].id != id || strcmp(s_entries[i].kind, kind) || s_entries[i].folder == folder) continue;
            snprintf(path, sizeof(path), "%s/%s", kind, e->d_name);
            {
                char why[WHY];
                snprintf(why, sizeof(why), "is in %.30s and in %.30s: the one of %.30s is used", own_folder_name(s_entries[i].folder), own_folder_name(folder), own_folder_name(folder));
                own_say(path, why);
            }
        }
        snprintf(s_entries[s_entryCount].kind, sizeof(s_entries[0].kind), "%s", kind);
        snprintf(s_entries[s_entryCount].name, NAME, "%.99s", e->d_name);
        s_entries[s_entryCount].id = id;
        s_entries[s_entryCount++].folder = folder;
    }
    closedir(d);
}

void own_folders_read(void) {
    const char *top = root();
    static char names[MOST_FOLDERS][NAME];
    char path[1300];
    DIR *d;
    struct dirent *e;
    int i, n = 0;
    s_count = s_entryCount = 0;
    if (!s_entries) s_entries = malloc(MOST_ENTRIES * sizeof(Entry));
    if (!top || !s_entries) return;
    snprintf(path, sizeof(path), "%s/mods", top);
    if ((d = opendir(path))) {
        while ((e = readdir(d)) && n < MOST_FOLDERS - 1) {
            if (strlen(e->d_name) >= NAME || !name_is_harmless(e->d_name)) continue;
            snprintf(path, sizeof(path), "%s/mods/%.99s", top, e->d_name);
            if (is_folder(path)) snprintf(names[n++], NAME, "%.99s", e->d_name);
        }
        closedir(d);
    }
    qsort(names, (size_t)n, NAME, by_name);
    for (i = 0; i < n; i++) {
        snprintf(s_folders[s_count].path, sizeof(s_folders[0].path), "%s/mods/%.99s", top, names[i]);
        snprintf(s_folders[s_count++].name, NAME, "%.99s", names[i]);
    }
    snprintf(path, sizeof(path), "%s/assets", top);
    if (is_folder(path)) {
        snprintf(s_folders[s_count].path, sizeof(s_folders[0].path), "%s", path);
        snprintf(s_folders[s_count++].name, NAME, "assets");
    }
    for (i = 0; i < s_count; i++) {
        look("sprites", i);
        look("sounds", i);
    }
}
int own_folder_count(void) { return s_count; }
const char *own_folder(int i) { return s_folders[i].path; }
const char *own_folder_name(int i) { return s_folders[i].name; }

const char *own_find(const char *kind, unsigned id) {
    static char path[1600];
    int i;
    for (i = s_entryCount - 1; i >= 0; i--) if (s_entries[i].id == id && !strcmp(s_entries[i].kind, kind)) {
        snprintf(path, sizeof(path), "%s/%s/%s", s_folders[s_entries[i].folder].path, kind, s_entries[i].name);
        return path;
    }
    return 0;
}
const char *own_find_file(const char *kind, const char *name) {
    static char path[1600];
    struct stat s;
    int i;
    for (i = s_count - 1; i >= 0; i--) {
        snprintf(path, sizeof(path), "%s/%s/%s", s_folders[i].path, kind, name);
        if (stat(path, &s) == 0 && S_ISREG(s.st_mode)) return path;
    }
    return 0;
}

const char *own_find_sheet(const char *stage, unsigned mark) {
    static char path[1800];
    size_t n = strlen(stage);
    int i;
    for (i = s_count - 1; i >= 0; i--) {
        DIR *d;
        struct dirent *e;
        int found = 0;
        snprintf(path, sizeof(path), "%s/tiles", s_folders[i].path);
        if (!(d = opendir(path))) continue;
        while (!found && (e = readdir(d))) {
            const char *rest = e->d_name + n;
            unsigned is = 0;
            int used = 0;
            if (strncasecmp(e->d_name, stage, n)) continue;
            if (*rest == ' ' && sscanf(rest, " %8x%n", &is, &used) == 1) rest += used;
            if (strcasecmp(rest, ".png") || (mark && is && is != mark)) continue;
            snprintf(path, sizeof(path), "%s/tiles/%s", s_folders[i].path, e->d_name);
            found = 1;
        }
        closedir(d);
        if (found) return path;
    }
    return 0;
}

void own_say(const char *path, const char *why) {
    static unsigned said[256];
    static int count;
    unsigned sum = crc32_of((const U8 *)path, strlen(path)) * 31u + crc32_of((const U8 *)why, strlen(why));
    int i;
    for (i = 0; i < count && i < 256; i++) if (said[i] == sum) return;
    said[count++ % 256] = sum;
    port_log("own files: %s %s", path, why);
}

/* ---- a mod in one file ------------------------------------------------------------ */

typedef struct Pack { char to[1100]; const char *top; } Pack;
static int make_folders(char *path, size_t from) {
    char *p;
    for (p = path + from; *p; p++) if (*p == '/') {
        *p = 0;
        if (!is_folder(path) && mkdir(path, 0755) != 0) { *p = '/'; return 0; }
        *p = '/';
    }
    return 1;
}
/* Nothing but what is read here comes out of it, whatever else is in there. */
static int wanted(const char *name) {
    const char *dot = strrchr(name, '.');
    return dot && (!strcasecmp(dot, ".png") || !strcasecmp(dot, ".wav") || !strcasecmp(dot, ".txt") || !strcasecmp(dot, ".md"));
}
static int is_kind(const char *s, size_t n) {
    static const char *const k[] = { "sprites", "sounds", "tiles", "stages" };
    int i;
    for (i = 0; i < 4; i++) if (strlen(k[i]) == n && !strncmp(s, k[i], n)) return 1;
    return 0;
}
/* All in one folder of any name? Then that is left out. */
static int s_any;                           /* something for here is in it */
static int find_top(void *with, const char *name, const U8 *data, size_t size) {
    char *top = with;
    const char *next = strchr(name, '/'), *end = next ? strchr(next + 1, '/') : NULL;
    if (next) s_any |= is_kind(name, (size_t)(next - name)) || (end && is_kind(next + 1, (size_t)(end - next - 1)));
    size_t n = next ? (size_t)(next - name) : 0;
    (void)data;
    (void)size;
    if (top[0] == 1) return 1;
    if (!n || n >= NAME || (top[0] && (strncmp(top, name, n) || top[n]))) top[0] = 1;
    else { memcpy(top, name, n); top[n] = 0; }
    return 1;
}
static int put(void *with, const char *name, const U8 *data, size_t size) {
    Pack *p = with;
    char path[1400];
    size_t n = strlen(p->top);
    if (n) name += n + 1;
    if (!wanted(name)) return 1;
    snprintf(path, sizeof(path), "%s/%s", p->to, name);
    return make_folders(path, strlen(p->to)) && file_write(path, data, size);
}

int own_take_pack(const char *path) {
    const char *top = root(), *name = strrchr(path, '/'), *dot, *back = strrchr(path, '\\');
    char why[WHY] = "", in[NAME + 1] = "", mod[NAME];
    Pack p;
    size_t size;
    U8 *file;
    int files;
    if (!name || (back && back > name)) name = back;
    name = name ? name + 1 : path;
    dot = strrchr(name, '.');
    if (!dot || strcasecmp(dot, ".zip")) return 0;
    snprintf(mod, sizeof(mod), "%.*s", (int)(dot - name), name);
    if (!(file = file_read(path, ZIP_BYTES, &size))) {
        return 0;                           /* too large for a mod: maybe a disc image */
    }
    s_any = 0;
    if (zip_each(file, size, find_top, in, why) && !why[0]) {
        p.top = in[0] == 1 || is_kind(in, strlen(in)) ? "" : in;
        if (!s_any) {                       /* nothing for here: the port says what it can take */
            free(file);
            return 0;
        }
        if (!top || !name_is_harmless(mod) || strchr(mod, '/')) snprintf(why, sizeof(why), "has a name that is not good for a folder");
        else {
            snprintf(p.to, sizeof(p.to), "%s/mods/%s/", top, mod);
            if (!make_folders(p.to, strlen(top) + 1)) snprintf(why, sizeof(why), "cannot be unpacked to %.100s", p.to);
            else {
                DIR *d = opendir(p.to);
                struct dirent *e;
                int full = 0;
                while (d && (e = readdir(d))) full |= e->d_name[0] != '.';
                if (d) closedir(d);
                p.to[strlen(p.to) - 1] = 0;
                if (full) snprintf(why, sizeof(why), "is not unpacked: there is a mod of that name. Remove mods/%.60s first", mod);
                else if ((files = zip_each(file, size, put, &p, why))) evil_tell("%s IS A MOD NOW, FROM THE NEXT LEVEL ON (%d FILES)", mod, files);
            }
        }
    }
    if (why[0]) evil_tell("%s %s", name, why);
    free(file);
    return 1;
}
