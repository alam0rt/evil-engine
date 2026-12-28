/* =============================================================================
 * network.h  --  lobbies, chat, and watching each other play
 * =============================================================================
 *   pc/net_link.c      evil-net (net/peer): starts it, and carries lines there and back
 *   pc/network_pc.c    what it says, the page in the menu, and what is seen while playing
 *
 * Nothing here touches the game, or waits for the network.
 * ========================================================================== */
#ifndef MOD_NETWORK_H
#define MOD_NETWORK_H

int  link_start(const char *key, const char *relay);    /* 0 = there is no evil-net, or it does not start */
void link_stop(void);
int  link_up(void);
void link_say(const char *form, ...) __attribute__((format(printf, 1, 2)));
const char *link_line(void);                /* the next line from it, or 0 */
void link_flush(void);                      /* once in each step */
#endif
