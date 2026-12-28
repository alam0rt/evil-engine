/* =============================================================================
 * network.h  --  lobbies, chat, and watching each other play
 * =============================================================================
 *   pc/net_link.c      evil-net (net/peer): starts it, and carries lines there and back
 *   pc/network_pc.c    lobbies: what it says, the page in the menu, and what is seen while playing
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
int  network_pasted(char *out, size_t size);    /* what was copied elsewhere */

/* ---- ranks_pc.c ---- */
extern const struct TitleExtra g_ranksPage;
void ranks_init(void);
void ranks_loop(void);
void ranks_quit(void);
void ranks_named(void);
int  ranks_watch(int go);                   /* for g_titleWatch: a run has come that was asked for */
extern int g_ranksSend;                     /* the setting */
#endif
