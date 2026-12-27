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

/* A fire: from there on all sides to the edge, softly. In cells. */
typedef struct FlowFire {
    float l, t, r, b;
    float heat;                         /* the air there gets at least that hot, 1 = in a flame */
    float up;                           /* it blows up that fast, cells per step    */
    float soot;                         /* so much of it, 0 to 1                    */
    float part;                         /* of its height, from the top              */
} FlowFire;

/* How long smoke is to be seen once nothing burns: it loses that much in each step, of which there are 50 in a second,
 * and has THICK in flow.c at most. This is about 2.5 seconds; twice the number is half the time. */
#define SMOKE_GOES 0.0026f

/* Fog that lies on the floors, behind the ramparts of a castle. Each cell has so much of it while nothing happens; only
 * more or less than that is heavy or light and moves by itself. So it lies still, and what was blown away comes back. */
typedef struct FlowFog {
    float amount, high;                 /* 0 to 1 in the thickest places; how high it lies, in cells */
    float cell;                         /* how wide one is, in pixels: thick and thin places belong to the level, */
    int   left;                         /* whose corner is that many cells away */
    float weight;                       /* too much of it falls, and too little rises: faster by that much */
    float drag;                         /* air with fog in it comes to rest, or goes with the wind: so much nearer in each step */
    float back, gone;                   /* how much of what is missing comes back in a step, and goes of what is too much */
    float dry;                          /* and what heat takes of it */
} FlowFog;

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
    const FlowFire *fires;
    int   fireCount;
    float lift;                         /* hot air gets faster by that much         */
    float hang;                         /* and air with soot slower, once it is cool */
    float cool, thin;                   /* what stays of heat; what goes of soot    */
    float rest;                         /* eddies weaker than that end; 0 = they never do */
    const FlowFog *fog;                 /* 0 = there is none */
} FlowStep;

void flow_start(int w, int h, float windX, float windY);    /* no smoke, no walls    */
/* The grid goes that many cells to the right and down, and what is in it stays in its place. */
void flow_move(int right, int down);
void flow_walls(const unsigned char *solid);    /* w * h: not 0 = a wall             */
void flow_step(const FlowStep *s);
/* w * h times: speed to the right and down, smoke, curl. */
const float *flow_cells(void);
/* The same for hot air: heat, soot, 0, 0. 0 = there is none anywhere, and it costs nothing.
 * box: the cells it is in, l, t, r, b. */
const float *flow_fumes(int *box);

#endif
