#ifndef VAPOUR_H
#define VAPOUR_H
#ifdef __cplusplus
extern "C" {
#endif

/* Position on screen, impulse in pixels per step. Positive y is down. */
typedef struct Puff { short x, y, dx, dy, flap; } Puff;
enum { MAX_PUFFS = 16 };

/* Origin in eighths of a game pixel, time in game steps. */
typedef struct VapourField {
    int x, y;
    unsigned time;
    unsigned char r, g, b;
    int count;
    Puff puffs[MAX_PUFFS];
} VapourField;

extern void *vapour_clouds[2];
extern int vapour_collect;
void vapour_begin(void *world);
void vapour_sprite(void *entity);
int vapour_depth(void *world);
void vapour_draw(void);
int vapour_wanted(void);
void vapour_grid(const VapourField *field, void *ot, int buffer);
void vapour_render(const VapourField *field, void *ot, int buffer);

#ifdef __cplusplus
}
#endif
#endif
