/* gpu_parts.h -- what gpu_gl.c lends to packets that draw themselves (OwnPacket in surface.h). */
#ifndef PORT_GPU_PARTS_H
#define PORT_GPU_PARTS_H
#include "surface.h"
#include "port_gl.h"

typedef struct GpuPlace {
    int marginX, marginY;               /* game pixels around the original picture  */
    int x, y, w, h;                     /* where the picture is drawn now           */
    GLuint fbo, picture;                /* and the texture that it draws into       */
    int haveShader, haveFbo;
    float moveX, moveY;                 /* the level's own way between two steps. Not that of the layer whose turn it is: some have a drift */
} GpuPlace;
float gpu_back(void);                   /* the picture is that much of a step before this one: 0 to 1 */
GpuPlace gpu_place(void);
GLuint field_program(const char *fragment);     /* 0 = it cannot be used            */
void bind_field(SurfaceTable *t);
void texture_edges(void);               /* the bound one: smoothed, and its border goes on for ever */
/* What has been drawn so far, as a texture as large as the picture, which is bound then. All packets share it, so it is good
 * until the next one. Only this part is new, in the window's pixels from the bottom left corner. */
void bind_scene(int x0, int y0, int x1, int y1);
void gpu_lamps(const float *at, const float *colour, int count);    /* four and three numbers each: x, y, reach, 0; colour */
void gpu_tiles_ground(int on);         /* tiles from here on have an alpha of 0.5: they are not sprites, see OF_GROUND in gpu_light.c */
void gpu_tone(int half, const unsigned char *sprites);                /* TonePacket; 0 = no longer */
void blend_for_abe(int abe, unsigned tpage);    /* (0, 0) = as everything expects it */
#endif
