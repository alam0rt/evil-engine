/* =============================================================================
 * log_file.h  --  what the program says, kept in a file for the player to send
 * ========================================================================== */
#ifndef LOG_FILE_H
#define LOG_FILE_H

/* Once, before anything is logged, when it is known whether this is a test or a job: those keep no
 * file, unless PORT_LOG_FILE names one. From here on a crash is described in it too. */
void log_file_open(const char *version);
/* Does nothing without a file. Names of the player are taken out. */
void log_file_line(const char *line);
/* Where it is, for the player to read ("~/..."), or 0 if nothing is written. */
const char *log_file_name(void);

#endif
