/* The game only knows floors, a tile thick, and walls. What is under a floor is open to it, but
 * looks like rock, and no wind is to blow in there. So all that Klaymen cannot get to is
 * filled up, and so is what is drawn under a floor. */
#include <string.h>
#include "ground.h"
#include "vapour.h"

enum { MOST = 1 << 17, KINDS = 0x3C, WALL = 0x65, FULL = 255, ROOM = 5, NARROW = 3, END = 24, LOOK = 32 };
static unsigned char tiles[MOST];               /* 0 = open, a kind of floor, or FULL        */
static unsigned char seen[MOST];                /* what it was made from                     */
static unsigned char heights[KINDS][16];
static int stack[MOST];
static VapourGround g;
static int ready, untold;

void ground_reset(void) { ready = 0; }

static int drawn(int x, int y) {
    int c = x + g.x - g.artX, r = y + g.y - g.artY;
    return g.art && c >= 0 && r >= 0 && c < g.artW && r < g.artH && g.art[r * g.artW + c];
}

/* What is reached from where Klaymen starts gets a 1 in `reached`; how many. */
static int flood(unsigned char *reached) {
    int x = (g.startX >> 4) - g.x, y = (g.startY >> 4) - g.y - 1, n = 0, count = 0;
    if (x < 0 || y < 0 || x >= g.w || y >= g.h) return 0;
#define GO(i) if (!tiles[i] && !reached[i]) { reached[i] = 1; stack[n++] = (i); }
    GO(y * g.w + x);
    while (n) {
        int i = stack[--n];
        count++;
        x = i % g.w;
        if (x) GO(i - 1);
        if (x < g.w - 1) GO(i + 1);
        if (i >= g.w) GO(i - g.w);
        if (i < g.w * (g.h - 1)) GO(i + g.w);
    }
#undef GO
    return count;
}

/* A level ends at a wall that nobody sees, some way before the end of the map. The wind comes
 * from behind it. */
static void open_end(int x, int way) {
    int n, top, y, found = 0;
    for (n = 0; n < END && x >= 0 && x < g.w; n++, x += way) {
        for (top = 0; top < ROOM && top < g.h && !tiles[top * g.w + x]; top++) { }
        for (y = top; y < g.h && tiles[y * g.w + x] == FULL && !drawn(x, y); y++) tiles[y * g.w + x] = 0;
        if (found && y == top) return;
        found |= y > top;
    }
}

static void make(void) {
    static unsigned char reached[MOST];
    int i, x, y, k, all = g.w * g.h, open = 0;
    for (k = 1; k < KINDS; k++) for (x = 0; x < 16; x++) heights[k][x] = (unsigned char)vapour_height(k, x);
    for (i = 0; i < all; i++) {
        k = g.kinds[i];
        tiles[i] = k == WALL ? FULL : k < KINDS && (heights[k][0] || heights[k][15]) ? k : 0;
        open += !tiles[i];
    }
    memset(reached, 0, all);
    if (flood(reached) > open / 2)
        for (i = 0; i < all; i++) if (!tiles[i] && !reached[i]) tiles[i] = FULL;
    open_end(0, 1);
    open_end(g.w - 1, -1);
    /* Holes between walls that lead nowhere. */
    for (y = 1; y < g.h; y++) for (x = 1; x < g.w; x++) {
        int to = x;
        i = y * g.w;
        if (tiles[i + x - 1] != FULL) continue;
        while (to < g.w && to - x <= NARROW && !tiles[i + to] && tiles[i + to - g.w] == FULL) to++;
        if (to > x && to < g.w && to - x <= NARROW && tiles[i + to] == FULL) memset(tiles + i + x, FULL, to - x);
    }
    /* Under a floor, as far as something is drawn; but there is room above the next floor. */
    for (x = 0; x < g.w; x++) for (y = 0; y < g.h - 1; y++) {
        int to = y + 1;
        i = y * g.w + x;
        if (!tiles[i] || tiles[i] == FULL || tiles[i + g.w]) continue;
        while (to < g.h && !tiles[to * g.w + x] && drawn(x, to)) to++;
        if (to < g.h && tiles[to * g.w + x]) to -= ROOM;
        for (k = y + 1; k < to; k++) tiles[k * g.w + x] = FULL;
    }
}

static int look(unsigned time) {
    VapourGround now;
    if (ready && time % LOOK) return 0;
    vapour_look(&now);
    if (!now.kinds || now.w <= 0 || now.h <= 0 || now.w > MOST / now.h) {
        g.kinds = 0;
        return 1;
    }
    if (ready && g.kinds && now.x == g.x && now.y == g.y && now.w == g.w && now.h == g.h && !memcmp(seen, now.kinds, now.w * now.h)) return 0;
    g = now;
    memcpy(seen, g.kinds, g.w * g.h);
    make();
    ready = 1;
    return 1;
}

int ground_step(unsigned time) {
    int other = look(time) | untold;
    untold = 0;
    return other;
}
void ground_ready(void) { if (!ready) untold |= look(0); }

int ground_blocked(int x, int y) {
    int c = (x >> 4) - g.x, r = (y >> 4) - g.y, k;
    if (!g.kinds || c < 0 || r < 0 || c >= g.w || r >= g.h) return 0;
    k = tiles[r * g.w + c];
    return k && (k == FULL || 15 - (y & 15) < heights[k][x & 15]);
}
