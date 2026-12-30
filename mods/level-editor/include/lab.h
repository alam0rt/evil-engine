/* =============================================================================
 * lab.h  --  what can Klaymen do? The game is asked.
 * =============================================================================
 * Nothing about his jumps is written down here or anywhere in the editor. A second copy of the program, without a
 * window (--measure MAP), loads a stage that is made for it: the same level, so the same size, sprites and gravity, with
 * a ledge, ceilings, a pole and one of each thing of the map. There the game itself moves him, and each step is noted.
 * With another gravity, a mod that is part of the rules, or a thing that throws him higher, other numbers come out.
 *
 * game/lab.cc plays, pc/lab_pc.c makes the stage and reads what is said, pc/reach.c uses it on a map.
 * ========================================================================== */
#ifndef LAB_H
#define LAB_H
#ifdef __cplusplus
extern "C" {
#endif

enum { LAB_STEPS = 220, LAB_THINGS = 40, LAB_LIFTS = 6, LAB_BOUNCES = 3, LAB_TALLEST = 90 };     /* a shaft higher than that throws him out no faster */
/* Where he is in each step after he left the ground, in pixels of the map. x: with the button for that side held all the
 * time, so it is as far as he gets; he can always be nearer. After the last step it goes on like in that one. */
typedef struct LabArc { int count; short x[LAB_STEPS], y[LAB_STEPS]; } LabArc;
enum { LAB_NOTHING, LAB_BOUNCES_HIM, LAB_CARRIES_HIM, LAB_TAKES_HIM };       /* the last: an exit */
/* As he is; small; with the yellow bird, that he can glide with. */
enum { LAB_PLAIN, LAB_SMALL, LAB_BIRD, LAB_FORMS };
typedef struct LabThing {
    int layer, type, how;
    int lasting;                            /* it threw him up twice in a row */
    short l, r, y, deep;                    /* where his feet met it, about its place; and so far below that it still does */
    int turns;                              /* into that he turns with it: LAB_SMALL (from small back again), LAB_BIRD */
    int gives;                              /* he has something after it that he had not: */
    short gl, gr, gy;                       /* so far beside it, and with his feet there he is just high enough */
    LabArc up[LAB_BOUNCES];                 /* just so; with jump pressed in time; the third in a row like that */
} LabThing;
typedef struct Lab {
    int ok;
    char base[5];
    int part;
    LabArc walk, step;                      /* a jump and a fall without the run button */
    LabArc run, tap, fall, bump, pole;      /* a jump with run held; one let go at once; off a ledge; after his head hit something */
    int liftCount, liftRows[LAB_LIFTS];     /* thrown out of a shaft so many tiles high */
    LabArc lift[LAB_LIFTS];
    int late, lateWalk;                     /* jump pressed at the end of a floor: so far past it he still takes off, with and without the run button */
    int grabDeep;                           /* and with his feet so far below the ledge */
    int head, body, grab, sink;             /* his feet to his head; the lowest passage; so far beside a ledge he still gets on it; so far below a thin floor's top too */
    unsigned char solid[256], deadly[256];  /* of the tile kinds */
    int thingCount;
    LabThing thing[LAB_THINGS];
    struct Lab *as[LAB_FORMS];              /* the same in another form; 0 = nothing here makes him so */
} Lab;

/* ---- the plan, from lab_pc.c to lab.cc: where what is, in pixels ---- */
enum { TRY_RUN, TRY_TAP, TRY_FALL, TRY_WALK, TRY_STEP, TRY_LATE, TRY_BUMP, TRY_BODY, TRY_GRAB, TRY_SINK, TRY_POLE, TRY_LIFT, TRY_THING, TRY_EXIT };
typedef struct LabPlace { int what, x, y, edge, arg, hovers; } LabPlace;     /* edge: where the floor ends, or a ceiling's lower side; hovers: a thing with no floor below it */
enum { LAB_PLACES = 80 };
extern LabPlace g_labPlaces[LAB_PLACES];
extern int g_labPlaceCount;
extern int g_labOn, g_labForm;
void lab_step(void);                        /* game/lab.cc: before each step of the game */

struct Stage;
int  lab_begin(const char *path);           /* --measure: makes the stage and starts it */
const Lab *lab_of(const struct Stage *map); /* asks if it is not known yet, which takes a few seconds; 0 = that does not work here */
const LabThing *lab_thing(const Lab *lab, int layer, int type);
#ifdef __cplusplus
}
#endif
#endif
