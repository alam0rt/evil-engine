/* Smoke on a grid, see flow.h. Each quantity has an array of its own with a border
 * of empty cells around it, so that the loops need no conditions and the compiler
 * can do several cells at once; build.cmake asks it to. */
#include <math.h>
#include <string.h>
#include "flow.h"

enum { ROW = FLOW_MAX_W + 2, CELLS = ROW * (FLOW_MAX_H + 2) };
/* What is smaller than this is nothing. Still air would otherwise fade into numbers
 * so small that the processor takes many times as long for them. */
#define NOTHING 1e-12f
#define REAL(v) (fabsf(v) < NOTHING ? 0.0f : (v))

static int W, H;
static float airX[CELLS], airY[CELLS], smoke[CELLS];            /* after a step     */
static float nextX[CELLS], nextY[CELLS], nextSmoke[CELLS];      /* while it is made */
static float curls[CELLS], squeeze[CELLS], source[CELLS], pressures[2][CELLS];
static float cells[FLOW_MAX_W * FLOW_MAX_H * 4];
/* Only while something burns, or is still warm. */
static float heatGrid[2][CELLS], sootGrid[2][CELLS], fumes[FLOW_MAX_W * FLOW_MAX_H * 4];
static float *heat = heatGrid[0], *soot = sootGrid[0];
static int painted[4];                  /* last frame's fumes in texture coordinates, independent of flow_move */
static int hot, hotBox[4];               /* where there is enough of it to be seen */
static int warm[4];                     /* outside of this box there is none at all: left, top, right, bottom */
static int origin[CELLS];                /* where the air of a cell was: the cell, */
static float fromU[CELLS], fromV[CELLS];        /* and how far to the next          */
/* 1 or 0: is there no wall in the cell; and between it and the next one to the right, and below. */
static float hollow[CELLS], openX[CELLS], openY[CELLS];
static float share[CELLS];              /* 1 / how many of the four sides are open  */
static unsigned char solid[CELLS], near[CELLS];     /* near: too close to a wall to jump */
static float windX, windY;              /* of the last step                         */
static float beds[2][CELLS], *want = beds[0];   /* the fog, while nothing happens   */
static int other_bed, fresh;            /* that has to be made anew; and there are cells that just came to the grid: */
#define FRESH -1.0f                     /* in smoke[]: here nobody has been, so all of the fog is there */
enum { REACH = 4 };                     /* cells per step, the most there is        */
static float *pressure = pressures[0], *other = pressures[1];

#define WITHIN(v) ((v) > REACH ? REACH : (v) < -REACH ? -REACH : (v))

static int at(int x, int y) { return (y + 1) * ROW + x + 1; }

static void open_up(void) {
    int i, x, y;
    other_bed = 1;
    memset(near, 0, sizeof near);
    for (y = -1; y <= H; y++) for (x = -1; x <= W; x++) hollow[at(x, y)] = !solid[at(x, y)];
    for (y = -1; y < H; y++) {
        const float *here = hollow + at(0, y), *below = here + ROW;
        float *a = openX + at(0, y), *b = openY + at(0, y);
        for (x = -1; x < W; x++) {
            a[x] = here[x] * here[x + 1];
            b[x] = here[x] * below[x];
        }
    }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        float sides;
        i = at(x, y);
        sides = openX[i] + openX[i - 1] + openY[i] + openY[i - ROW];
        share[i] = sides > 0 ? 1.0f / sides : 0.0f;
        if (!solid[i]) continue;
        near[i] = 1;
        if (hollow[i - 1] + hollow[i + 1] + hollow[i - ROW] + hollow[i + ROW] > 0) {    /* the others are behind these */
            int l = x > REACH ? x - REACH : 0, r = x + REACH < W ? x + REACH : W - 1;
            int t = y > REACH ? y - REACH : 0, b = y + REACH < H ? y + REACH : H - 1;
            for (; t <= b; t++) memset(near + at(l, t), 1, r - l + 1);
        }
    }
}

void flow_start(int w, int h, float wx, float wy) {
    int i;
    W = w;
    H = h;
    windX = wx;
    windY = wy;
    for (i = 0; i < CELLS; i++) {
        airX[i] = wx;
        airY[i] = wy;
    }
    /* All of it: what was a cell can be the border now. */
    memset(nextX, 0, sizeof nextX);
    memset(nextY, 0, sizeof nextY);
    memset(nextSmoke, 0, sizeof nextSmoke);
    memset(curls, 0, sizeof curls);
    memset(source, 0, sizeof source);
    for (i = 0; i < CELLS; i++) smoke[i] = FRESH;
    fresh = 1;
    memset(pressures, 0, sizeof pressures);
    memset(cells, 0, sizeof cells);
    memset(heatGrid, 0, sizeof heatGrid);
    memset(sootGrid, 0, sizeof sootGrid);
    if (painted[2] > painted[0]) memset(fumes, 0, sizeof fumes);
    painted[2] = 0;
    hot = 0;
    memset(solid, 0, sizeof solid);
    open_up();
}

static void shift(float *p, int right, int down, float fresh) {
    int x, y, up = down < 0;
    int left = right < 0 ? -right : 0, kept = W - (right > 0 ? right : left);
    for (y = 0; y < H; y++) {
        int to = up ? H - 1 - y : y, from = to + down;
        float *row = p + at(0, to);
        if (from < 0 || from >= H) {
            for (x = 0; x < W; x++) row[x] = fresh;
            continue;
        }
        memmove(row + left, p + at(left + right, from), kept * sizeof *p);
        for (x = 0; x < left; x++) row[x] = fresh;
        for (x = left + kept; x < W; x++) row[x] = fresh;
    }
}

void flow_move(int right, int down) {
    if (!right && !down) return;
    if (right >= W || -right >= W || down >= H || -down >= H) {
        flow_start(W, H, windX, windY);
        return;
    }
    shift(airX, right, down, windX);
    shift(airY, right, down, windY);
    shift(smoke, right, down, FRESH);
    fresh = other_bed = 1;
    shift(pressure, right, down, 0);
    if (!hot) return;
    warm[0] = warm[0] > right ? warm[0] - right : 0;
    warm[1] = warm[1] > down ? warm[1] - down : 0;
    warm[2] = warm[2] - right < W ? warm[2] - right : W;
    warm[3] = warm[3] - down < H ? warm[3] - down : H;
    shift(heat, right, down, 0);
    shift(soot, right, down, 0);
}

void flow_walls(const unsigned char *now) {
    int y, other_walls = 0;
    for (y = 0; y < H; y++, now += W) {
        if (!memcmp(solid + at(0, y), now, W)) continue;
        memcpy(solid + at(0, y), now, W);
        other_walls = 1;
    }
    if (other_walls) open_up();
}

const float *flow_cells(void) { return cells; }
const float *flow_fumes(int *box) {
    memcpy(box, hotBox, sizeof hotBox);
    return hot ? fumes : 0;
}

static float between(const float *p, float u, float v) {
    float top = p[0] + (p[1] - p[0]) * u, bottom = p[ROW] + (p[ROW + 1] - p[ROW]) * u;
    return top + v * (bottom - top);
}

/* Close to a wall the way back is walked, and ends in front of it. From a cell that is
 * only reached around a corner nothing comes. */
static float between_walls(const float *p, int from, float u, float v) {
    float a = (1 - u) * (1 - v), b = u * (1 - v), c = (1 - u) * v, d = u * v;
    if (solid[from] && solid[from + ROW + 1]) {
        if (b > c) c = 0;
        else b = 0;
    } else if (solid[from + 1] && solid[from + ROW]) {
        if (a > d) d = 0;
        else a = 0;
    }
    return a * p[from] + b * p[from + 1] + c * p[from + ROW] + d * p[from + ROW + 1];
}

static void walk(int x, int y, float *u, float *v) {
    float dx = *u - x, dy = *v - y, m = fmaxf(fabsf(dx), fabsf(dy));
    int n = (int)(m * 2) + 1, i;
    dx /= n;
    dy /= n;
    *u = x;
    *v = y;
    for (i = 0; i < n; i++) {
        float a = *u + dx, b = *v + dy;
        int now = at((int)(*u + 0.5f), (int)(*v + 0.5f));
        if (!(a >= 0 && b >= 0 && a < W - 1 && b < H - 1)) {
            *u = a;
            *v = b;
            return;
        }
        if (solid[now + (int)(a + 0.5f) - (int)(*u + 0.5f)]) a = *u;     /* along the wall */
        if (solid[at((int)(a + 0.5f), (int)(b + 0.5f))]) b = *v;
        *u = a;
        *v = b;
    }
}

/* Trace the moving air back to its source. Fractional positions matter
 * even for a very slow drift. */
static void advect(const FlowStep *s) {
    int x, y;
    /* The outer cells are beyond the visible area: there is only wind, and they swallow
     * the smoke that gets there. */
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        nextX[at(x, y)] = s->windX;
        nextY[at(x, y)] = s->windY;
        nextSmoke[at(x, y)] = 0;
        origin[at(x, y)] = -1;
    }
    for (y = 2; y < H - 2; y++) for (x = 2; x < W - 2; x++) {
        int i = at(x, y), from, l, t;
        float u = x + s->shiftX - airX[i], v = y + s->shiftY - airY[i];
        if (near[i]) {
            if (solid[i]) continue;
            walk(x, y, &u, &v);
        }
        if (!(u >= 0 && v >= 0 && u < W - 1 && v < H - 1)) continue;
        l = (int)u;
        t = (int)v;
        u -= l;
        v -= t;
        from = at(l, t);
        origin[i] = from;
        fromU[i] = u;
        fromV[i] = v;
        if (near[i]) {
            nextX[i] = s->windX + (between_walls(airX, from, u, v) - windX) * 0.99f;
            nextY[i] = s->windY + (between_walls(airY, from, u, v) - windY) * 0.99f;
            nextSmoke[i] = between_walls(smoke, from, u, v) * s->keep;
            continue;
        }
        nextX[i] = s->windX + (between(airX + from, u, v) - windX) * 0.99f;
        nextY[i] = s->windY + (between(airY + from, u, v) - windY) * 0.99f;
        nextSmoke[i] = between(smoke + from, u, v) * s->keep;
    }
}

static void warmer(int l, int t, int r, int b) {
    if (l < warm[0]) warm[0] = l;
    if (t < warm[1]) warm[1] = t;
    if (r > warm[2]) warm[2] = r;
    if (b > warm[3]) warm[3] = b;
}

/* The air carries its heat and soot along, and loses them: only in the warm box, and as far around
 * it as air can have come in one step. */
static void carry(const FlowStep *s) {
    int next = heat == heatGrid[0];
    float *nextHeat = heatGrid[next], *nextSoot = sootGrid[next];
    int old[4];
    memcpy(old, warm, sizeof old);
    enum { FAR = 2 * REACH + 1 };
    int x, y, l = warm[0] - FAR, t = warm[1] - FAR, r = warm[2] + FAR, b = warm[3] + FAR;
    if (l < 2) l = 2;
    if (t < 2) t = 2;
    if (r > W - 2) r = W - 2;
    if (b > H - 2) b = H - 2;
    warm[0] = W;
    warm[1] = H;
    warm[2] = warm[3] = 0;
    for (y = t; y < b; y++) for (x = l; x < r; x++) {
        int i = at(x, y), from = origin[i];
        float u, v, h, d;
        if (from < 0 || solid[i]) continue;
        if (!(heat[from] + heat[from + 1] + heat[from + ROW] + heat[from + ROW + 1]
              + soot[from] + soot[from + 1] + soot[from + ROW] + soot[from + ROW + 1] > 0)) continue;
        u = fromU[i];
        v = fromV[i];
        h = near[i] ? between_walls(heat, from, u, v) : between(heat + from, u, v);
        d = near[i] ? between_walls(soot, from, u, v) : between(soot + from, u, v);
        h = h * s->cool - 0.0015f;              /* and it ends */
        d -= s->thin;
        if (h > 0) nextHeat[i] = h;
        if (d > 0) nextSoot[i] = d;
        if (h > 0 || d > 0) warmer(x, y, x + 1, y + 1);
    }
    /* Leave an empty destination for the next step, even when the camera
     * carried some or all of the old plume off the grid. */
    if (old[2] > old[0]) for (y = old[1]; y < old[3]; y++) {
        memset(heat + at(old[0], y), 0, (old[2] - old[0]) * sizeof *heat);
        memset(soot + at(old[0], y), 0, (old[2] - old[0]) * sizeof *soot);
    }
    heat = nextHeat;
    soot = nextSoot;
}

#define THICK 0.46f                     /* no thicker, however long it burns: so it is gone a while after */

static void burn(const FlowFire *f) {
    int x, y, l = f->l > 0 ? (int)f->l : 0, t = f->t > 0 ? (int)f->t : 0;
    float wide = f->r - f->l, high = f->b - f->t;
    int right = f->r < W ? (int)ceilf(f->r) : W, bottom = f->b < H ? (int)ceilf(f->b) : H;
    if (wide <= 0 || high <= 0 || right <= l || bottom <= t) return;
    warmer(l, t, right, bottom);
    for (y = t; y < bottom; y++) for (x = l; x < right; x++) {
        int i = at(x, y);
        float a = 2 * (x + 0.5f - f->l) / wide - 1, down = (y + 0.5f - f->t) / high, w = 1 - a * a;
        if (w <= 0 || down <= 0 || solid[i]) continue;
        if (down < 0.15f) w *= down / 0.15f;
        if (heat[i] < f->heat * w) heat[i] = f->heat * w;
        if (nextY[i] > -f->up) nextY[i] += (-f->up - nextY[i]) * w * 0.5f;
        if (down < f->part && soot[i] < THICK) soot[i] += (THICK - soot[i]) * f->soot * 2 * w * (1 - down / f->part);
    }
}

static void fires(const FlowStep *s) {
    int i, x, y;
    if (hot) carry(s);
    else {                              /* what is left of the last one is too little to be seen */
        memset(heat, 0, sizeof heatGrid[0]);
        memset(soot, 0, sizeof sootGrid[0]);
        warm[0] = W;
        warm[1] = H;
        warm[2] = warm[3] = 0;
    }
    for (i = 0; i < s->fireCount; i++) burn(&s->fires[i]);
    hotBox[0] = W;
    hotBox[1] = H;
    hotBox[2] = hotBox[3] = 0;
    if (painted[2] > painted[0]) for (y = painted[1]; y < painted[3]; y++)
        memset(fumes + (y * W + painted[0]) * 4, 0, (painted[2] - painted[0]) * 4 * sizeof *fumes);
    memcpy(painted, warm, sizeof painted);
    for (y = warm[1]; y < warm[3]; y++) {
        const float *h = heat + at(0, y), *d = soot + at(0, y);
        float *u = nextX + at(0, y), *v = nextY + at(0, y), *out = fumes + y * W * 4;
        int l = warm[0], r = warm[2];
        for (x = l; x < r; x++) {       /* a plume mixes with the still air: once it is cool it hangs there */
            float thick = d[x] * 5, hotter = h[x] * h[x] * 1.3f, slow;
            thick = thick < 1 ? thick : 1;
            hotter = hotter < 1 ? hotter : 1;
            slow = 1 - s->hang * thick * (1 - hotter);
            u[x] *= slow;
            v[x] = (v[x] - h[x] * s->lift) * slow;
        }
        if (s->fog) for (x = l; x < r; x++) nextSmoke[at(x, y)] *= 1 - s->fog->dry * (h[x] < 1 ? h[x] : 1);
        for (x = l; x < r; x++) {
            out[x * 4] = h[x];
            out[x * 4 + 1] = d[x];
        }
        while (l < r && h[l] + d[l] < 0.01f) l++;
        while (l < r && h[r - 1] + d[r - 1] < 0.01f) r--;
        if (l >= r) continue;
        if (l < hotBox[0]) hotBox[0] = l;
        if (r > hotBox[2]) hotBox[2] = r;
        if (y < hotBox[1]) hotBox[1] = y;
        hotBox[3] = y + 1;
    }
    hot = hotBox[2] > 0;
}

/* It runs off a steep roof, but not off a ramp: 1 to 0 for the floor whose first cell is at x, y. */
static float holds(int x, int y) {
    enum { ASIDE = 8 };
    int way, steep = 0;
    for (way = -ASIDE; way <= ASIDE; way += 2 * ASIDE) {
        int far, there = x + way;
        if (there < 0 || there >= W) continue;
        for (far = 0; far <= ASIDE + 2; far++) {
            int up = y - far, down = y + far;
            if ((up > 0 && solid[at(there, up)] && !solid[at(there, up - 1)])
                || (down < H && down > 0 && solid[at(there, down)] && !solid[at(there, down - 1)])) break;
        }
        if (far <= ASIDE + 2 && far > steep) steep = far;       /* else the floor ends there */
    }
    return steep * 10 <= ASIDE * 6 ? 1 : steep >= ASIDE ? 0 : (ASIDE - steep) / (ASIDE * 0.4f);
}

/* It lies on every floor, thicker here and thinner there, and thins out to its top. Then its edges get soft, at the
 * end of a floor and where one is a step higher than the next. */
static void make_bed(const FlowFog *f) {
    enum { SOFTER = 6 };
    int x, y, n;
    memset(beds, 0, sizeof beds);
    for (x = 0; x < W; x++) {
        float at_x = (x + f->left) * f->cell, high, held = 0;
        float thick = 0.62f + 0.24f * sinf(at_x * 0.021f) + 0.2f * sinf(at_x * 0.053f + 2) + 0.12f * sinf(at_x * 0.13f);
        int up = -1;
        if (thick < 0.12f) thick = 0.12f;
        high = f->high * (0.55f + 0.75f * thick);
        for (y = H - 1; y >= 0; y--) {
            int i = at(x, y);
            if (solid[i]) up = 0;
            else if (up >= 0) {
                if (!up) held = holds(x, y + 1);
                if (up < high) want[i] = held * f->amount * thick * (1 - up / high);
                up++;
            }
        }
    }
    for (n = 0; n < SOFTER; n++) {
        float *soft = want == beds[0] ? beds[1] : beds[0];
        for (y = 0; y < H; y++) {
            const float *p = want + at(0, y), *a = openX + at(0, y), *b = openY + at(0, y);
            float *restrict q = soft + at(0, y);
            for (x = 0; x < W; x++)
                q[x] = p[x] + 0.2f * ((p[x - 1] - p[x]) * a[x - 1] + (p[x + 1] - p[x]) * a[x]
                                      + (p[x - ROW] - p[x]) * b[x - ROW] + (p[x + ROW] - p[x]) * b[x]);
        }
        want = soft;
    }
}

static void lay_fog(const FlowFog *f) {
    static FlowFog last;
    int i, x, y;
    if (f && (other_bed || memcmp(&last, f, sizeof last))) {
        last = *f;
        make_bed(f);
        other_bed = 0;
    }
    if (!fresh) return;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (smoke[i = at(x, y)] < 0) smoke[i] = f ? want[i] : 0;
    for (y = -1; y <= H; y++) for (x = -1; x <= W; x++) if (smoke[i = at(x, y)] < 0) smoke[i] = 0;
    fresh = 0;
}

/* At its edges the air could slide down and outwards for ever, and get heavier on the way. So a little too much or too
 * little weighs next to nothing, and what is left of a push ends. */
#define LITTLE 1.0f                     /* times how much is too much: from 1 on it has its whole weight */

static void fog(const FlowFog *f, float blows) {
    int x, y;
    for (y = 0; y < H; y++) {
        const float *all = want + at(0, y);
        float *u = nextX + at(0, y), *v = nextY + at(0, y), *s = nextSmoke + at(0, y);
        int edge = y < 2 || y >= H - 2;
        for (x = 0; x < W; x++) if (edge || x < 2 || x >= W - 2) s[x] = all[x];     /* it goes on outside of the grid */
        for (x = 0; x < W; x++) {
            float more = s[x] - all[x], slow = 1 - f->drag * (s[x] < 1 ? s[x] : 1), some = fabsf(more) * LITTLE;
            u[x] = blows + (u[x] - blows) * slow;
            v[x] = (v[x] + more * (some < 1 ? some : 1) * f->weight) * slow;
            s[x] = all[x] + more * (1 - (more > 0 ? f->gone : f->back));
        }
    }
}

/* Fog can only be gathered where there is some. */
static void push(const FlowPush *p, int foggy) {
    int l = (int)floorf(p->x), t = (int)floorf(p->y), r = p->radius, x, y;
    int right = l + r < W - 1 ? l + r : W - 1, bottom = t + r < H - 1 ? t + r : H - 1;
    for (y = t > r ? t - r : 0; y <= bottom; y++) for (x = l > r ? l - r : 0; x <= right; x++) {
        float a = p->x - x, b = p->y - y, w = 1.0f - (a * a + b * b) / (r * r);
        int i = at(x, y);
        if (w <= 0) continue;
        w = w * w * w;
        nextX[i] += p->dx * w;
        nextY[i] += p->dy * w;
        source[i] += p->burst * w;
        nextSmoke[i] += (1.0f - nextSmoke[i]) * w * p->smoke * (!foggy || nextSmoke[i] > 0.5f ? 1 : 2 * nextSmoke[i]);
    }
}

/* Restore some of the small eddies lost to interpolation. */
static void curl(float strength, float rest) {
    int x, y;
    for (y = 0; y < H; y++) {
        const float *u = nextX + at(0, y), *v = nextY + at(0, y);
        float *c = curls + at(0, y);
        for (x = 0; x < W; x++) c[x] = 0.5f * (v[x + 1] - v[x - 1] - u[x + ROW] + u[x - ROW]);
    }
    for (y = 0; y < H; y++) {
        const float *c = curls + at(0, y);
        float *u = nextX + at(0, y), *v = nextY + at(0, y);
        for (x = 0; x < W; x++) {
            float dx = fabsf(c[x + 1]) - fabsf(c[x - 1]), dy = fabsf(c[x + ROW]) - fabsf(c[x - ROW]);
            float force = strength * c[x] / sqrtf(dx * dx + dy * dy + 0.00001f);
            if (rest > 0) force *= c[x] * c[x] / (c[x] * c[x] + rest * rest);
            u[x] += dy * force;
            v[x] -= dx * force;
        }
    }
}

/* Solve for pressure, then remove the part of the flow that compresses the smoke.
 * Paired backward and forward differences on the same grid. Outside there is none. */
static void project(int passes, float hold) {
    int x, y;
    for (y = 0; y < H; y++) {
        const float *a = openX + at(0, y), *b = openY + at(0, y), *in = hollow + at(0, y);
        float *u = nextX + at(0, y), *v = nextY + at(0, y), *s = nextSmoke + at(0, y);
        for (x = 0; x < W; x++) {
            u[x] = WITHIN(u[x]) * a[x];
            v[x] = WITHIN(v[x]) * b[x];
            s[x] *= in[x];
        }
    }
    for (y = 0; y < H; y++) {
        const float *u = nextX + at(0, y), *v = nextY + at(0, y);
        float *d = squeeze + at(0, y), *p = pressure + at(0, y), *more = source + at(0, y);
        for (x = 0; x < W; x++) {
            d[x] = u[x] - u[x - 1] + v[x] - v[x - ROW] - more[x];
            more[x] = 0;
            p[x] = REAL(p[x] * hold);
        }
    }
    while (passes-- > 0) {
        float *swap = pressure;
        for (y = 0; y < H; y++) {
            const float *p = pressure + at(0, y), *d = squeeze + at(0, y), *part = share + at(0, y);
            const float *a = openX + at(0, y), *b = openY + at(0, y);
            float *q = other + at(0, y);
            for (x = 0; x < W; x++)
                q[x] = (p[x - 1] * a[x - 1] + p[x + 1] * a[x] + p[x - ROW] * b[x - ROW] + p[x + ROW] * b[x] - d[x]) * part[x];
        }
        pressure = other;
        other = swap;
    }
    for (y = 0; y < H; y++) {
        int i = at(0, y);
        const float *p = pressure + i, *u = nextX + i, *v = nextY + i, *s = nextSmoke + i, *c = curls + i;
        const float *ox = openX + i, *oy = openY + i, *in = hollow + i;
        float *newX = airX + i, *newY = airY + i, *newSmoke = smoke + i, *out = cells + y * W * 4;
        for (x = 0; x < W; x++) {
            float a = u[x] - (p[x + 1] - p[x]) * ox[x], b = v[x] - (p[x + ROW] - p[x]) * oy[x];
            newX[x] = REAL(a);
            newY[x] = REAL(b);
            newSmoke[x] = REAL(s[x]);
        }
        for (x = 0; x < W; x++, out += 4) {
            out[0] = newX[x];
            out[1] = newY[x];
            out[2] = newSmoke[x] + in[x] - 1;
            out[3] = c[x];
        }
    }
}

/* Walls are whole cells, and what is drawn there is not. So the picture has the fog reach into them a little, where it
 * thins out, instead of ending at a straight edge. The air itself still knows the walls. */
static void soften(void) {
    enum { DEEP = 5 };
    static float in[2][CELLS];
    float *from = in[0], *to = in[1];
    int n, x, y;
    for (y = -1; y <= H; y++) for (x = -1; x <= W; x++) {
        int i = at(x, y);
        from[i] = x >= 0 && y >= 0 && x < W && y < H && !solid[i] ? cells[(y * W + x) * 4 + 2] : 0;
    }
    memcpy(to, from, sizeof in[0]);
    for (n = 0; n < DEEP; n++) {
        float *was = from;
        for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
            int i = at(x, y);
            float side = from[i - 1] > from[i + 1] ? from[i - 1] : from[i + 1];
            if (solid[i] && near[i]) to[i] = side * 0.72f;      /* from the sides only: a floor is still a floor */
        }
        from = to;
        to = was;
    }
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (solid[at(x, y)]) cells[(y * W + x) * 4 + 2] = from[at(x, y)];
}

void flow_step(const FlowStep *s) {
    int i;
    lay_fog(s->fog);
    advect(s);
    for (i = 0; i < s->count; i++) push(&s->push[i], s->fog != 0);
    if (hot || s->fireCount) fires(s);
    if (s->fog) fog(s->fog, s->windX);
    curl(s->curl, s->rest);
    project(s->passes, s->hold);
    if (s->fog) soften();
    windX = s->windX;
    windY = s->windY;
}
