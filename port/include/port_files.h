/* =============================================================================
 * port_files.h  --  folders, and writing files so that nothing is lost
 * =============================================================================
 * For whatever is the player's: settings, saves, records, replays, stages. Knows
 * neither the game nor SDL. See spec/files.c.
 * ========================================================================== */
#ifndef PORT_FILES_H
#define PORT_FILES_H
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- writing ----------------------------------------------------------------
 *     SafeFile s;
 *     FILE *f = safe_open(&s, path, "w");
 *     if (!f) return 0;
 *     fprintf(f, ...);                 no need to look whether it worked
 *     return safe_close(&s);
 *
 * What is written goes into path.new, which takes the place of path when all of it is on the disk. If
 * anything fails, path stays as it was, path.new is removed, and the log says why.
 * With "a" it is added to the end of the file itself, which is cut off there again if that fails. */
enum { FILE_PATH = 1400 };
typedef struct SafeFile {
    FILE *f;
    char path[FILE_PATH], part[FILE_PATH + 8];
    int  adds, was_there;
    long size;                              /* before something was added      */
} SafeFile;
FILE *safe_open(SafeFile *s, const char *path, const char *mode);   /* 0 = it cannot, and the log says why */
int   safe_close(SafeFile *s);              /* 1 = it is all there             */
void  safe_drop(SafeFile *s);               /* instead: path stays as it was   */

/* These two say nothing in the log; errno has the reason. */
int   file_replace(const char *from, const char *to);   /* renames, also over a file that is there */
int   file_delete(const char *path);        /* 1 = there is none (any more). Never a folder */

/* ---- looking ---------------------------------------------------------------- */
typedef enum FileKind { FILE_NONE, FILE_PLAIN, FILE_FOLDER, FILE_OTHER } FileKind;
typedef struct FileLook { unsigned long long size; unsigned time, nano; } FileLook;    /* when it was changed */
FileKind file_look(const char *path, FileLook *look);   /* look may be 0       */

/* ---- folders ---------------------------------------------------------------- */
int folder_make(const char *path);          /* and those it is in. 1 = it is there now, else errno */
int folder_make_for(const char *path);      /* the one that this file is to be in */

typedef struct Folder Folder;
Folder     *folder_open(const char *path);  /* 0 = there is none               */
const char *folder_next(Folder *d);         /* a name, in any order, without . and ..; 0 after the last */
void        folder_close(Folder *d);        /* also of 0                       */

#ifdef __cplusplus
}
#endif

#endif /* PORT_FILES_H */
