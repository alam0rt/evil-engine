/* =============================================================================
 * port_hooks.h  --  where something else can take part in the port
 * =============================================================================
 * All of these are empty in the plain port, which knows nothing about who fills
 * them. mods/evil-engine does, and passes them on to the mods.
 * ========================================================================== */
#ifndef PORT_HOOKS_H
#define PORT_HOOKS_H

#include <stddef.h>
#include "host_options.h"

#ifdef __cplusplus
extern "C" {
#endif

/* How far a packet is to be moved when the last picture is drawn again. */
typedef struct PacketMove {
    float x, y;                         /* the whole packet                         */
    int   points;                       /* a polygon that changes shape: how many   */
    float px[4], py[4];                 /* ... and each point, instead of x and y   */
} PacketMove;

/* The finished picture: a texture, its first row is the lowest. */
typedef struct PortPicture {
    unsigned texture;
    int w, h;                           /* its size: a whole multiple of the game's */
    int gameW, gameH;                   /* so many of the game's pixels are to be seen */
    int shownW, shownH;                 /* its size in the window                   */
} PortPicture;

typedef struct PortHooks {
    const PortSetting *(*setting)(int i);   /* more settings; 0 after the last      */
    int  (*key)(int sym);               /* an SDL key went down; 1 = it was for us  */
    int  (*wheel)(int by);              /* the wheel was turned, 1 = up; 1 = it was for us */
    void (*loop)(void);                 /* before each step, outside of the game    */
    void (*frame)(void);                /* at the start of each step                */
    int  (*show)(void);                 /* shows the step and waits; 0 = the port is to */
    void (*draw_over)(void);            /* over the finished picture                */
    /* Puts the finished picture in the window, in another way than as it is. 1 = done; 0 = the port is to. The
     * window is black, and the drawing goes to the picture's place in it. */
    int  (*finish)(const PortPicture *p);
    void (*quit)(void);
    /* A game was saved (1), or goes on from there or begins (0). slot: port_saves.h; -1 = a new game. */
    void (*game)(int saved, int slot);
    unsigned char (*mode)(void);        /* SavedGame::mode of the game that is played */
    int  (*kept)(const PortSetting *s, int *value);     /* 1 = this is what goes into the file */
    /* The renderer: a packet was queued, the list is complete, and where a packet
     * goes when `back` (1 to 0) of the last step is still to come (0 = with its layer). */
    void (*packet)(void *packet);
    void (*packets_ready)(void);
    int  (*packet_move)(void *packet, float back, PacketMove *out);
    int  (*ground_move)(float back, PacketMove *out);   /* the same for the ground Klaymen stands on */
    void (*layer_made)(void *grid);     /* a tile layer, maybe where an old one was */
    /* A shaded and textured quad whose first two corners are further from the eye:
     * how big things are there, compared with the other two (0.5 = twice as far).
     * It is drawn as such, without the console's bends. 0 = as the console does. */
    float (*quad_depth)(void *packet);
    /* On the sound thread, 44100 Hz, left and right in turn: what the game's voices sound
     * like, and then the music by itself (music = 1). It may be changed. */
    void (*sound)(short *lr, int frames, int music);
    /* 1 = where the game draws its last picture again, all of it is drawn. The console
     * leaves out what is to the right of its 256th pixel. */
    int  (*whole_echo)(void);
    /* 1 = what a see-through tile adds or takes away is left out where it is a single step of
     * colour: the artists' empty parts, which show as squares around the things in a backdrop. */
    int  (*clean_layers)(void);
    /* A file was dropped on the window. 1 = it is not a copy of the game, and was dealt with. */
    int  (*drop)(const char *path);
    /* The game has crashed: `put` writes into a file from which that can be repeated. 0 = nothing to write. In a
     * signal handler, maybe on a small stack: no memory, no stdio, nothing that waits. */
    int  (*crashed)(void (*put)(const char *text, size_t n));
} PortHooks;
extern PortHooks g_portHooks;

#ifdef __cplusplus
}
#endif
#endif
