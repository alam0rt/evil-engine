/* What each part of a step and a picture takes, see budget.h. One array for each part, so that sorting one touches only it. */
#include "budget.h"
#include "port_hal.h"
#include "port_runtime.h"
#include "port_gl.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MOST = 20000, GPU = BUDGET_PARTS, ROWS };
static const char *const k_names[ROWS] = { "other", "game", "fluid", "effects", "draw", "show", "gpu" };
int g_budget;
static float *s_took[ROWS];             /* microseconds */
static int s_count[ROWS];
static Uint64 s_sum[BUDGET_PARTS], s_since;
static int s_part;
static unsigned s_skip;                 /* the first pictures, which load */
/* The graphics card answers some pictures later. Its time is taken from one kind of draw to the next. */
enum { ASKED = 1024, KINDS = 24, QUEUED = 3 };
static struct Question { unsigned query; short kind, last; } s_ask[ASKED];
static unsigned s_asked, s_answered, s_shown, s_heard;
static struct Kind { const char *name; double sum; } s_kinds[KINDS];
static int s_kindCount, s_open, s_kind;

int port_budget_enter(int part) {
    Uint64 now = SDL_GetPerformanceCounter();
    int was = s_part;
    s_sum[was] += now - s_since;
    s_since = now;
    s_part = part;
    return was;
}

static void put(int row, float us) { if (s_count[row] < MOST) s_took[row][s_count[row]++] = us; }
static void part_done(int part) {
    port_budget_enter(s_part);
    put(part, (float)(s_sum[part] * 1e6 / SDL_GetPerformanceFrequency()));
    s_sum[part] = 0;
}

void port_budget_start(void) {
    int i;
    const char *name = getenv("PORT_BUDGET");
    if (!name || !*name) return;
    for (i = 0; i < ROWS; i++) if (!(s_took[i] = malloc(MOST * sizeof(float)))) return;
    if (getenv("PORT_BUDGET_SKIP")) s_skip = (unsigned)atoi(getenv("PORT_BUDGET_SKIP"));
    s_since = SDL_GetPerformanceCounter();
    g_budget = 1;
}
void port_budget_step(void) {
    if (!g_budget) return;
    part_done(BUDGET_GAME);
    part_done(BUDGET_FLUID);
    part_done(BUDGET_EFFECTS);
}
static int can_ask(void) { return pglGenQueries && pglBeginQuery && pglEndQuery && pglGetQueryObjectuiv; }
/* Takes what is there, and waits for all but the last `late` pictures. */
static void answers(unsigned late) {
    static double picture;
    while (s_answered != s_asked) {
        struct Question *q = &s_ask[s_answered % ASKED];
        unsigned there = 0, ns = 0;
        if (s_shown - s_heard <= late) {
            pglGetQueryObjectuiv(q->query, GL_QUERY_RESULT_AVAILABLE, &there);
            if (!there) return;
        }
        pglGetQueryObjectuiv(q->query, GL_QUERY_RESULT, &ns);
        picture += ns / 1000.0;
        if (s_heard >= s_skip) s_kinds[q->kind].sum += ns / 1000.0;
        s_answered++;
        if (!q->last) continue;
        put(GPU, (float)picture);
        picture = 0;
        s_heard++;
    }
}
void port_budget_picture(void) {
    if (!g_budget) return;
    part_done(BUDGET_DRAW);
    part_done(BUDGET_SHOW);
    /* Without a screen to wait for, a test would queue pictures by the hundred, and then wait for them all at once.
     * Some it may, or the card has pauses in which it lowers its clock, and no two measurements agree. */
    if (g_portHurry && can_ask()) {
        int was = port_budget_enter(BUDGET_OTHER);
        answers(QUEUED);
        port_budget_enter(was);
    }
}

static void close_question(int last) {
    if (!s_open) return;
    pglEndQuery(GL_TIME_ELAPSED);
    s_ask[s_asked++ % ASKED].last = (short)last;
    s_shown += last != 0;
    s_open = 0;
}
static void open_question(void) {
    struct Question *q = &s_ask[s_asked % ASKED];
    if (s_asked - s_answered >= ASKED) return;
    if (!q->query) pglGenQueries(1, &q->query);
    q->kind = (short)s_kind;
    pglBeginQuery(GL_TIME_ELAPSED, q->query);
    s_open = 1;
}
const char *port_budget_draws(const char *name) {
    const char *was = s_kinds[s_kind].name;
    int i;
    if (!name) name = "unnamed";
    if (!g_budget || !s_open || !strcmp(name, was)) return was;
    for (i = 0; i < s_kindCount && strcmp(s_kinds[i].name, name); i++) { }
    if (i == KINDS) return was;
    if (i == s_kindCount) s_kinds[s_kindCount++].name = name;
    close_question(0);
    s_kind = i;
    open_question();
    return was;
}
void port_budget_gpu(int begin) {
    static const char game[] = "game";
    if (!g_budget || !can_ask()) return;
    close_question(1);
    if (!s_kindCount) s_kinds[s_kindCount++].name = game;
    s_kind = 0;
    if (begin) open_question();
}

static int by_size(const void *a, const void *b) {
    float x = *(const float *)a, y = *(const float *)b;
    return (x > y) - (x < y);
}
void port_budget_end(void) {
    FILE *f;
    int row, i, skip = (int)s_skip;
    if (!g_budget || !(f = fopen(getenv("PORT_BUDGET"), "w"))) return;
    if (can_ask()) answers(0);
    if (getenv("PORT_BUDGET_EACH")) {       /* the graphics card's time of each picture, in order */
        FILE *each = fopen(getenv("PORT_BUDGET_EACH"), "w");
        for (i = 0; each && i < s_count[GPU]; i++) fprintf(each, "%.0f\n", s_took[GPU][i]);
        if (each) fclose(each);
    }
    fprintf(f, "part count mean median p99 worst worst_at\n");
    for (row = BUDGET_GAME; row < ROWS; row++) {
        float *v = s_took[row] + skip;
        int n = s_count[row] - skip, at = 0;
        double sum = 0;
        if (n <= 0) continue;
        for (i = 0; i < n; i++) { sum += v[i]; if (v[i] > v[at]) at = i; }
        qsort(v, (size_t)n, sizeof *v, by_size);
        fprintf(f, "%s %d %.0f %.0f %.0f %.0f %d\n", k_names[row], n, sum / n, v[n / 2], v[(int)((n - 1) * 0.99)], v[n - 1], at + skip);
    }
    for (i = 0; i < s_kindCount && s_heard > s_skip; i++) fprintf(f, "gpu:%s %u %.0f\n", s_kinds[i].name, s_heard - s_skip, s_kinds[i].sum / (s_heard - s_skip));
    fclose(f);
}
