/* =============================================================================
 * budget.h  --  where the time of a step and of a picture goes
 * =============================================================================
 * PORT_BUDGET=FILE writes there, at the end, what each part took: the mean, the middle one, the 99th of 100 and
 * the worst. A step is due every 20 ms, and a monitor of 144 Hz wants a picture every 6.9. tools/check_budget.py
 * holds them against what each part is allowed.
 *
 *     BUDGET(BUDGET_AIR);      the rest of this block belongs to that part, and to no other
 * ========================================================================== */
#ifndef PORT_BUDGET_H
#define PORT_BUDGET_H
#ifdef __cplusplus
extern "C" {
#endif
typedef enum BudgetPart {
    BUDGET_OTHER,       /* the pad, sound, waiting: not reported                    */
    BUDGET_GAME,        /* the game's own step, and its lists of packets            */
    BUDGET_FLUID,       /* moving air and water, grains and flakes                  */
    BUDGET_EFFECTS,     /* packets of the effects                                   */
    BUDGET_DRAW,        /* a picture: from packets to OpenGL                        */
    BUDGET_SHOW,        /* a picture: scaled, and what lies over it                 */
    BUDGET_PARTS
} BudgetPart;
extern int g_budget;            /* 1 = it is measured */
int  port_budget_enter(int part);       /* what it was */
void port_budget_start(void);
void port_budget_step(void);            /* a step is over */
void port_budget_picture(void);         /* a picture is ready to be shown */
void port_budget_gpu(int begin);        /* what the graphics card is given between 1 and 0 */
const char *port_budget_draws(const char *name);        /* what is drawn next; what it was */
void port_budget_end(void);
static inline void budget_leave(int *was) { if (g_budget) port_budget_enter(*was); }
#define BUDGET(part) __attribute__((cleanup(budget_leave), unused)) int budgetWas = g_budget ? port_budget_enter(part) : 0
#ifdef __cplusplus
}
#endif
#endif
