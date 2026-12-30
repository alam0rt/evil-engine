/* editor_ui.h  --  what editor.c shares with map_tools.c: its stage, its drawing, its mouse. */
#ifndef EDITOR_UI_H
#define EDITOR_UI_H
#include "port_gl.h"
#include "stage.h"

/* Short names here, longer ones for the linker. With (...), so that SDL's e.button stays what it is. */
#define s_now       editor_now
#define s_disc      editor_disc
#define U           editor_unit
#define s_w         editor_w
#define s_h         editor_h
#define s_x         editor_x
#define s_y         editor_y
#define s_zoom      editor_zoom
#define s_map_w     editor_map_w
#define s_map_t     editor_map_t
#define s_map_b     editor_map_b
#define in          editor_in
#define box(...) editor_box(__VA_ARGS__)
#define frame(...) editor_frame(__VA_ARGS__)
#define text(...) editor_text(__VA_ARGS__)
#define text_part(...) editor_text_part(__VA_ARGS__)
#define over(...) editor_over(__VA_ARGS__)
#define button(...) editor_button(__VA_ARGS__)
#define button_raw(...) editor_button_raw(__VA_ARGS__)
#define number_row(...) editor_number_row(__VA_ARGS__)
#define note(...) editor_note(__VA_ARGS__)
#define change(...) editor_change(__VA_ARGS__)
#define dirty(...) editor_dirty(__VA_ARGS__)
#define save(...) editor_save(__VA_ARGS__)
#define tiles_on(...) editor_tiles_on(__VA_ARGS__)
#define tiles_off(...) editor_tiles_off(__VA_ARGS__)
#define tile_quad(...) editor_tile_quad(__VA_ARGS__)
#define to_x(...) editor_to_x(__VA_ARGS__)
#define to_y(...) editor_to_y(__VA_ARGS__)

enum { WHITE = 0xFFFFFFFF, GREY = 0x9A9AA8FF, DARK = 0x16161EF0, LINE = 0x44445AFF, LIT = 0x3C6EC8FF, YELLOW = 0xFFD840FF,
       RED = 0xE04838FF, GREEN = 0x50D070FF };
enum { TOOL_TILES, TOOL_GROUND, TOOL_OBJECTS, TOOL_ZONES, TOOL_START, TOOL_PLATFORMS, TOOL_MAP, TOOL_AIR, TOOL_MAKE, TOOLS };

extern Stage *s_disc, *s_now;                   /* as on the disc (for a map: empty), and as it is now */
extern int U;                                   /* pixels for each dot of a letter */
extern int s_w, s_h, s_map_w, s_map_t, s_map_b;
extern double s_x, s_y, s_zoom;                 /* the level at the map's top left corner; pixels for each of its */
typedef struct EditorIn {
    int x, y;                                   /* in the window's pixels */
    int left, right, middle;                    /* held */
    int click, rclick, up, wheel;               /* since the last picture */
    int shift, ctrl;
} EditorIn;
extern EditorIn in;

void box(double x, double y, double w, double h, unsigned c);
void frame(double x, double y, double w, double h, double thick, unsigned c);
void text(int x, int y, unsigned c, const char *format, ...);
void text_part(int x, int y, unsigned c, const char *text, int most);
int  lines(int x, int y, int w, unsigned c, const char *said);      /* a paragraph; where it ends: map_tools.c */
void pen(double x, double y, double size, unsigned c, const char *t);       /* the title menu's letters */
int  pen_width(const char *t);
void ui_picture(unsigned id, int x, int y, int size);
int  over(int x, int y, int w, int h);
int  button(int x, int y, int w, int lit, const char *label);
int  button_raw(int x, int y, int w, int h, int lit, int hot, const char *label);
int  number_row(int x, int y, int w, const char *label, const char *value);
void note(const char *format, ...);
void change(void);                              /* before every change */
void changed_more(void);                        /* that one went on, such as a line that is drawn: no undo of its own */
int  dirty(void);
void save(void);
void tiles_on(int added);
void tiles_off(void);
void tile_quad(int cell, double x, double y, double size);
double to_x(double wx);
double to_y(double wy);

extern int editor_maps;                         /* 1 = the window with all maps is open */
enum { WINDOW_NONE, WINDOW_MAPS, WINDOW_ASK };
extern int editor_window, editor_drawing;       /* the one that is open, and the one that is being drawn */
unsigned editor_rev(void);                      /* another one after each change */
int  editor_calm(void);                         /* nothing is being changed just now: time for what takes long */
/* jumps.c */
void jumps_toggle(void);
int  jumps_shown(void);
void jumps_draw(void);                          /* over the map */
void editor_tool(int tool);
void editor_play(void);
void editor_put(Stage *made);                   /* in the place of the map there is; of the same base. Can be undone */
int  editor_look_of(char *id, size_t size);     /* whose tiles there are; which part of it */
void editor_tileset(const char *id, int part);  /* the same map with others: look.c. A stage of the game becomes a map */
void editor_open_map(Stage *map, const char *path);     /* it asks about what is not saved. path: "" = it has no file yet */
void editor_look(int tx, int ty);
void editor_whole(void);                        /* all of it on the screen */

/* ---- map_tools.c ------------------------------------------------------------- */
void maps_window(void);
void maps_show(const char *path);               /* with that one chosen; 0 = none */
void maps_dropped(const char *path);            /* a file from someone else */
void map_panel(int x, int y, int w);            /* TOOL_MAP */
void air_panel(int x, int y, int w);            /* TOOL_AIR */
void make_panel(int x, int y, int w);           /* TOOL_MAKE */
int  tileset_rows(int x, int y, int w);         /* at the top of TOOL_TILES; where it ends */
void platform_panel(int x, int y, int w);
void platform_use(int here, int tx, int ty);    /* the mouse on the map, TOOL_PLATFORMS */
void platform_drop(void);                       /* nothing is chosen any more */
int  platform_key(int key);
void canal_panel(int x, int y, int w);          /* TOOL_PLATFORMS too, in a map seen from above */
void canal_use(int here, int tx, int ty);
int  canal_key(int key);
void map_marks(void);                           /* what is wrong, on the map */
int  map_typing(void);                          /* a word is being typed: the keys are for it */
void map_type(const char *text);
int  map_type_key(int key);
#endif
