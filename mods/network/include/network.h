/* =============================================================================
 * network.h  --  lobbies, chat, and watching each other play
 * =============================================================================
 *   pc/net_link.c      evil-net (net/peer): starts it, and carries lines there and back
 *   pc/network_pc.c    lobbies: what it says, the page in the menu, and what is seen while playing
 *   pc/share_pc.c     maps and runs from player to player
 *   pc/ranks_pc.c      the ranked leaderboard: another evil-net, which only talks to a server
 *
 * Nothing here touches the game, or waits for the network.
 * ========================================================================== */
#ifndef MOD_NETWORK_H
#define MOD_NETWORK_H
#include <stddef.h>

typedef struct Link Link;
extern Link *const g_linkLobbies, *const g_linkRanks;
/* option: --relay or --ranks, and its value; none if that is empty. 0 = there is no evil-net, or it does not start. */
int  link_start(Link *l, const char *key, const char *option, const char *value);
void link_stop(Link *l);
int  link_up(const Link *l);
void link_say(Link *l, const char *form, ...) __attribute__((format(printf, 2, 3)));
const char *link_line(Link *l);             /* the next line from it, or 0 */
void link_flush(Link *l);                   /* once in each step */

/* ---- network_pc.c, for both pages ---- */
typedef struct NetworkOwn {                 /* network.txt */
    char name[25], relay[200], server[200];
} NetworkOwn;
NetworkOwn *network_own(void);
void network_write_own(void);
void network_named(void);                   /* the name has changed */
const char *network_file(const char *name); /* beside the settings; 0 = nothing is kept in this game */
void network_capitals(char *out, size_t size, const char *in);
void network_place(int level, int stage, char *out, unsigned size);     /* the name of a stage */
void network_race(const char *run, const char *who, char *said, size_t size);       /* it runs beside the player from now on */
int  network_pasted(char *out, size_t size);    /* what was copied elsewhere */

/* ---- share_pc.c ---- */
void share_look(void);                      /* what one could offer, anew */
int  share_can(void);                       /* there is something */
int  share_move(int by);
void share_offer(void);
void share_said(int yes);                   /* evil-net does offer it now, or nothing */
void share_own_text(char *right, unsigned size);
void share_own_note(char *out, unsigned size);
void share_alone(void);
void share_left(int number);
const char *share_heard(const char *text, int *number);     /* what there is to say about it, or 0 */
int  share_has(int number);
void share_text(int number, char *left, char *right, unsigned size);
int  share_can_take(int number);
void share_note(int number, char *out, unsigned size);
int  share_take(int number, int race, const char *who);
void share_not(void);
const char *share_fetched(void);
int  share_watch(int go);                   /* for g_titleWatch */
int  share_test(int run);

/* ---- ranks_pc.c ---- */
int  run_name(const char *file, int *level, int *stage, char *rules);   /* a quickest run of mods/replays; rules: 96 */
unsigned run_steps(const char *file);
extern const struct TitleExtra g_ranksPage;
void ranks_init(void);
void ranks_loop(void);
void ranks_quit(void);
void ranks_named(void);
int  ranks_watch(int go);                   /* for g_titleWatch: a run has come that was asked for */
extern int g_ranksSend;                     /* the setting */
#endif
