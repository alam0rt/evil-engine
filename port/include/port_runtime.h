/* =============================================================================
 * port_runtime.h  --  PC-port runtime service prototypes (TARGET_PC)
 * ========================================================================== */
#ifndef PORT_RUNTIME_H
#define PORT_RUNTIME_H

#ifdef __cplusplus
extern "C" {
#endif

void port_log(const char *fmt, ...);
void port_panic(const char *fmt, ...) __attribute__((noreturn));
/* For what ends the program: the log, and a message box if a player can see it. plain says what is
 * wrong and what to do, with its own line breaks; the rest is the technical line. */
void port_fail(const char *plain, const char *fmt, ...);

/* port_boot.c: starts everything, and plays. */
int port_game_main(void);        /* 0, or 1 when there is no game */
extern const char *g_portNamedGame;     /* on the command line, or 0 */

/* Optional per-frame GameState dump for comparing the port against a PS1
 * reference trace (port/spec/port_trace.c). No-op unless PORT_TRACE_* is set. */
void port_trace_frame(void);

/* As many steps as there is time for, instead of 50 a second. */
extern int g_portHurry;
/* Asked for on the command line. The one who does it sets the result, which is the program's, and
 * then ends the program (port_pad_request_quit). */
enum { PORT_JOB_VERIFY = 1, PORT_JOB_CHECK, PORT_JOB_EXPORT, PORT_JOB_MEASURE };
int port_unseen(void);                      /* no window and no pictures: some jobs, and tests with PORT_NO_PICTURE=1 */
extern int g_portJob, g_portJobResult;
extern const char *g_portJobFile;
extern const char *g_portJobFrom;           /* the program or the check sum of a disc in the library, or 0 */

#ifdef __cplusplus
}
#endif

#endif /* PORT_RUNTIME_H */
