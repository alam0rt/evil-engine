/* =============================================================================
 * flow.h  --  air that moves, with smoke in it
 * =============================================================================
 * A solver on a grid, and nothing else: it knows no screen, no level and no
 * sprite. All positions are in cells and all speeds in cells per step. What
 * leaves on one side is gone.
 *
 * Cells can be walls: no air and no smoke goes through them. And there can be a
 * wind: what the air is like far from everything, which it always goes back to.
 *
 * Everything that gives something to the air is a FlowPush: a body that moves
 * through it, a wing, and also a place that smokes, with the same push in every
 * step.
 * ========================================================================== */
#ifndef VAPOUR_FLOW_H
#define VAPOUR_FLOW_H

enum { FLOW_MAX_W = 256, FLOW_MAX_H = 160 };

typedef struct FlowPush {
    float x, y;
    float dx, dy;                       /* added to the air's speed in the middle   */
    float smoke;                        /* 0 to 1: how far it is filled up there    */
    int   radius;
    float burst;                        /* new air in each cell there: it blows away on all sides */
} FlowPush;

typedef struct FlowStep {
    float shiftX, shiftY;               /* how far the grid has moved over the air  */
    float curl;                         /* how much of the small eddies comes back  */
    float keep;                         /* of the smoke, 0 to 1                     */
    float hold;                         /* of the last step's pressure, 0 to 1: near 1
                                         * the air knows of walls further away      */
    float windX, windY;
    int   passes;                       /* for the pressure                         */
    const FlowPush *push;
    int   count;
} FlowStep;

void flow_start(int w, int h, float windX, float windY);    /* no smoke, no walls    */
/* The grid goes that many cells to the right and down, and what is in it stays in its place. */
void flow_move(int right, int down);
void flow_walls(const unsigned char *solid);    /* w * h: not 0 = a wall             */
void flow_step(const FlowStep *s);
/* w * h times: speed to the right and down, smoke, curl. */
const float *flow_cells(void);

#endif
