/* gpu_light.c -- light that is laid over the picture, and grains (surface.h). */
#include <math.h>
#include <stdlib.h>
#include "gpu_parts.h"
#include "view.h"
#include "budget.h"

enum { ADDED = 1 << 5, HAZE_PIXELS = 2, HAZE_REACH = 6 };
int g_lightPixels = 2;
static int light_pixels(const GpuPlace *at) {       /* no finer than the picture is */
    int most = at->h / (VIEW_H + 2 * at->marginY);
    return most < 1 ? 1 : g_lightPixels < most ? g_lightPixels : most;
}

/* From where a layer has it in the original's picture to where it is on the screen (FollowLayer), rounded outwards. */
static SheetBox box_fit(SheetBox c, float fit, float x, float y, float moveX, float moveY) {
    if (!fit) fit = 1, x = y = 0;
    return (SheetBox){ (int)floorf(c.l * fit + x + moveX), (int)floorf(c.t * fit + y + moveY), (int)ceilf(c.r * fit + x + moveX), (int)ceilf(c.b * fit + y + moveY) };
}

static void sheet(const GpuPlace *at, const LightPacket *p) {
    int i;
    float fromX = p ? p->x - gpu_back() * p->paceX : 0;
    float moveX = p ? at->moveX * p->level : 0, moveY = p ? at->moveY * p->down : 0, fit = p && p->fit ? p->fit : 1;
    if (p && p->fit) moveX += p->fitX, moveY += p->fitY;
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? VIEW_W + at->marginX : -at->marginX;
        int y = (i & 2) ? VIEW_H + at->marginY : -at->marginY;
        if (p) {
            float px = (x - moveX) / fit, py = (y - moveY) / fit, u = (px - VIEW_W / 2) / p->cell, v = (py - VIEW_H / 2) / p->cell;
            glTexCoord4f(px + fromX, py + p->y, 0.5f + (u + 0.5f + p->offX) / p->flow->w, 0.5f + (v + 0.5f + p->offY) / p->flow->h);
        } else {
            glTexCoord2f((float)(i & 1), (float)!(i & 2));
        }
        glVertex2i(x, y);
    }
    glEnd();
}

/* Between two steps, a small table is on its way from one to the other. */
static SurfaceTable *on_its_way(const LightPacket *p) {
    enum { MOST = 1024 * 4 };
    static float cells[MOST];
    static SurfaceTable mixed = { .bend = cells };
    float back = gpu_back();
    int i, n = p->flow->w * p->flow->h * 4;
    if (back <= 0 || !p->before || n > MOST) return p->flow;
    for (i = 0; i < n; i++) cells[i] = p->flow->bend[i] + (p->before->bend[i] - p->flow->bend[i]) * back;
    mixed.w = p->flow->w;
    mixed.h = p->flow->h;
    mixed.exact = p->flow->exact;
    mixed.changed = 1;
    return &mixed;
}

static float fract(float x) { return x - floorf(x); }
static float noise_at(int x, int y) {
    float a = fract(x * .1031f), b = fract(y * .1030f), c = fract(x * .0973f), d = a * (b + 33.33f) + b * (c + 33.33f) + c * (a + 33.33f);
    return fract((a + d + b + d) * (c + d));
}
/* On a unit of its own, where it stays. */
static void noise_make(void) {
    static GLuint texture;
    float *one;
    unsigned short *cells;
    int x, y;
    if (texture) return;
    one = malloc((NOISE_W + 1) * (NOISE_H + 1) * sizeof *one);
    cells = malloc(NOISE_W * NOISE_H * 4 * sizeof *cells);
    if (!one || !cells) return free(one), free(cells);
    for (y = 0; y <= NOISE_H; y++) for (x = 0; x <= NOISE_W; x++)       /* the last ones are the first again */
        one[y * (NOISE_W + 1) + x] = noise_at(x % NOISE_W - NOISE_LEFT, y % NOISE_H - NOISE_TOP) * 65535 + 0.5f;
    for (y = 0; y < NOISE_H; y++) for (x = 0; x < NOISE_W; x++) {
        const float *from = &one[y * (NOISE_W + 1) + x];
        unsigned short *to = &cells[(y * NOISE_W + x) * 4];
        to[0] = (unsigned short)from[0];
        to[1] = (unsigned short)from[1];
        to[2] = (unsigned short)from[NOISE_W + 1];
        to[3] = (unsigned short)from[NOISE_W + 2];
    }
    glGenTextures(1, &texture);
    pglActiveTexture(0x84C2);                               /* the third one */
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, 0x805B, NOISE_W, NOISE_H, 0, GL_RGBA, GL_UNSIGNED_SHORT, cells);      /* RGBA16 */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    pglActiveTexture(0x84C0);
    free(one);
    free(cells);
}

/* What a shader of a packet can ask for. */
enum { FLOW, LIGHT, SCENE, FUMES, SHOWN, FROM, TINT, NOISE, SIZE, ASKS };
typedef char places_for_all[sizeof ((LightProgram *)0)->places == ASKS * sizeof ((LightProgram *)0)->places[0] ? 1 : -1];
static int program_use(LightProgram *s) {
    static const char *names[ASKS] = { "uFlow", "uLight", "uScene", "uFumes", "uShown", "uFrom", "uTint", "uNoise", "uSize" };
    int i;
    if (!s->tried) {
        s->tried = 1;
        s->program = field_program(s->fragment);
        for (i = 0; s->program && i < ASKS; i++) s->places[i] = pglGetUniformLocation(s->program, names[i]);
    }
    if (!s->program) return 0;
    pglUseProgram(s->program);
    if (s->places[NOISE] >= 0) {
        noise_make();
        pglUniform1i(s->places[NOISE], 2);
    }
    return 1;
}

static void shine(const GpuPlace *at, const LightPacket *p) {
    if (p->painted) {
        pglActiveTexture(0x84C1);                           /* the second one */
        bind_field(p->painted);
        pglActiveTexture(0x84C0);
    }
    bind_field(on_its_way(p));
    program_use(p->shader);
    if (p->painted) pglUniform1i(p->shader->places[FUMES], 1);
    pglUniform1i(p->shader->places[FLOW], 0);
    pglUniform4f(p->shader->places[LIGHT], p->r, p->g, p->b, p->time - gpu_back() * p->pace);
    if (p->shader->places[SIZE] >= 0) pglUniform4f(p->shader->places[SIZE], p->grow ? p->grow : 1, p->much ? p->much : 1, p->more[0], p->more[1]);
    sheet(at, p);
    pglUseProgram(0);
}

/* The light is soft, and its shader has a lot to do for each pixel: g_lightPixels for one of the game's
 * are enough. All of the picture is covered, so nothing has an edge that could show. */
static GLuint small_picture(int w, int h, GLuint *texture) {
    static struct Small { GLuint fbo, tex; int w, h, bad; } sizes[2];
    struct Small *s = &sizes[w > VIEW_W + 2 * gpu_place().marginX];
    if (s->bad) return 0;
    if (!s->fbo) {
        pglGenFramebuffers(1, &s->fbo);
        glGenTextures(1, &s->tex);
    }
    pglBindFramebuffer(GL_FRAMEBUFFER, s->fbo);
    *texture = s->tex;
    if (w == s->w && h == s->h) return s->fbo;
    glBindTexture(GL_TEXTURE_2D, s->tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    texture_edges();
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex, 0);
    s->bad = pglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    s->w = w;
    s->h = h;
    return s->bad ? 0 : s->fbo;
}

/* 0 = nothing of it is in the picture. */
static int box_cut(SheetBox *c, const GpuPlace *at) {
    if (c->l < -at->marginX) c->l = -at->marginX;
    if (c->t < -at->marginY) c->t = -at->marginY;
    if (c->r > VIEW_W + at->marginX) c->r = VIEW_W + at->marginX;
    if (c->b > VIEW_H + at->marginY) c->b = VIEW_H + at->marginY;
    return c->l < c->r && c->t < c->b;
}
/* Only what is in there is drawn: x to y + h is where the whole picture is now, and `more` so many game pixels around. */
static void box_only(const SheetBox *c, const GpuPlace *at, int x, int y, int w, int h, int more) {
    int fullW = VIEW_W + 2 * at->marginX, fullH = VIEW_H + 2 * at->marginY;
    int x0 = (c->l - more + at->marginX) * w / fullW, x1 = ((c->r + more + at->marginX) * w + fullW - 1) / fullW;
    int y0 = (VIEW_H + at->marginY - c->b - more) * h / fullH, y1 = ((VIEW_H + at->marginY - c->t + more) * h + fullH - 1) / fullH;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    glScissor(x + x0, y + y0, x1 - x0, y1 - y0);
}

static int s_beams_have;                /* the next of the packets of a hard light that is due; 0 = none */
/* The small picture, over the whole window. */
static void enlarge(const GpuPlace *at, GLuint texture, int covers, int air) {
    port_budget_draws("enlarge");
    blend_for_abe(1, ADDED);
    if (covers) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (s_beams_have == BEAMS_DRAW || air) glColorMask(1, 1, 1, 0);        /* mist before the ground: what is near is told by the alpha */
    pglUseProgram(0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(1, 1, 1, 1);
    if (covers) {                                           /* the screen has far more pixels than the sheet: not those with nothing */
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0);
    }
    sheet(at, NULL);
    glDisable(GL_ALPHA_TEST);
    glColorMask(1, 1, 1, 1);
    blend_for_abe(0, 0);
}

/* The pile that is being drawn (PILE_... in surface.h). */
static struct { GLuint texture; int open; } s_pile;
/* From here on into the pile. 0 = there is none: the window is not larger than it would be. */
static int pile_begin(const GpuPlace *at) {
    int w = VIEW_W + 2 * at->marginX, h = VIEW_H + 2 * at->marginY;
    if (!at->haveShader || !at->haveFbo || at->w <= w || !small_picture(w, h, &s_pile.texture)) {
        pglBindFramebuffer(GL_FRAMEBUFFER, at->fbo);
        return 0;
    }
    glViewport(0, 0, w, h);
    glScissor(0, 0, w, h);
    if (!s_pile.open) {
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        s_pile.open = 1;
    }
    return 1;
}
static void pile_end(const GpuPlace *at, int pile, int air) {
    pglBindFramebuffer(GL_FRAMEBUFFER, at->fbo);
    glViewport(at->x, at->y, at->w, at->h);
    glScissor(at->x, at->y, at->w, at->h);
    if (pile != PILE_LAST || !s_pile.open) return;
    s_pile.open = 0;
    enlarge(at, s_pile.texture, 1, air);
}

static void light_draw(const OwnPacket *own) {
    const LightPacket *p = (const LightPacket *)own;
    GpuPlace at = gpu_place();
    int per = p->soft ? 1 : light_pixels(&at), w = per * (VIEW_W + 2 * at.marginX), h = per * (VIEW_H + 2 * at.marginY);
    float moveX = at.moveX * p->level, moveY = at.moveY * p->down;
    SheetBox c = box_fit(p->only, p->fit, p->fitX, p->fitY, moveX, moveY);
    GLuint texture = 0;
    int shown;
    if (!at.haveShader || !pglUniform4f || (p->painted && !pglActiveTexture)) return;
    if (!(p->only.l | p->only.t | p->only.r | p->only.b)) c = (SheetBox){ -9999, -9999, 9999, 9999 };
    shown = box_cut(&c, &at) && program_use(p->shader);
    if (p->pile) {
        port_budget_draws(p->shader->name);
        if (pile_begin(&at)) {
            if (shown) {
                box_only(&c, &at, 0, 0, w, h, 1);
                blend_for_abe(1, ADDED);
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                shine(&at, p);
                blend_for_abe(0, 0);
            }
            pile_end(&at, p->pile, p->air);
            return;
        }
    }
    if (!shown) return;
    port_budget_draws(p->shader->name);
    if (at.haveFbo && at.w > w && !p->sharp) {
        GLuint small = small_picture(w, h, &texture);
        if (small) {
            glViewport(0, 0, w, h);
            box_only(&c, &at, 0, 0, w, h, 2);               /* it is smoothed over its edge */
            glDisable(GL_BLEND);
            glClearColor(0, 0, 0, 0);                       /* or what a shader discards is what was there before */
            glClear(GL_COLOR_BUFFER_BIT);
            shine(&at, p);
            glEnable(GL_BLEND);
            glViewport(at.x, at.y, at.w, at.h);
        } else texture = 0;
        pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
    }
    box_only(&c, &at, at.x, at.y, at.w, at.h, 0);
    if (texture) enlarge(&at, texture, p->covers, p->air);
    else {
        blend_for_abe(1, ADDED);
        if (p->covers) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        if (s_beams_have == BEAMS_DRAW || p->air) glColorMask(1, 1, 1, 0);
        shine(&at, p);
        glColorMask(1, 1, 1, 1);
        blend_for_abe(0, 0);
    }
    glScissor(at.x, at.y, at.w, at.h);
}

static void haze_draw(const OwnPacket *own) {
    const HazePacket *p = (const HazePacket *)own;
    LightProgram *s = p->shader;
    GpuPlace at = gpu_place();
    int fullW = VIEW_W + 2 * at.marginX, fullH = VIEW_H + 2 * at.marginY, i;
    /* Between two steps the level has gone on by so much, and it with the level. */
    SheetBox c = box_fit((SheetBox){ p->l, p->t, p->r, p->b }, p->fit, p->fitX, p->fitY, at.moveX, at.moveY);
    float fit = p->fit ? p->fit : 1, fitX = p->fit ? p->fitX : 0, fitY = p->fit ? p->fitY : 0;
    int seen = p->seen ? (int)floorf(p->seen * fit + fitY) : 0;
    GLuint small = 0;
    if (!at.haveShader || !pglUniform4f || !pglActiveTexture || !box_cut(&c, &at) || !program_use(s)) return;
    port_budget_draws(s->name);
    {   /* That part, and what may be bent into it. */
        int from = p->seen && seen < c.t ? seen : c.t;
        bind_scene((c.l + at.marginX - HAZE_REACH) * at.w / fullW, (VIEW_H + at.marginY - c.b - HAZE_REACH) * at.h / fullH,
                   (c.r + at.marginX + HAZE_REACH) * at.w / fullW, (VIEW_H + at.marginY - from + HAZE_REACH) * at.h / fullH);
    }
    if (p->seen && at.haveFbo && at.w > HAZE_PIXELS * fullW) {
        if (small_picture(HAZE_PIXELS * fullW, HAZE_PIXELS * fullH, &small)) {
            glViewport(0, 0, HAZE_PIXELS * fullW, HAZE_PIXELS * fullH);
            glDisable(GL_SCISSOR_TEST);
        } else {
            small = 0;
            pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
        }
        bind_scene(0, 0, 0, 0);
    }
    pglActiveTexture(0x84C1);                               /* the second one */
    bind_field(p->fumes);
    pglActiveTexture(0x84C0);
    pglUniform1i(s->places[SCENE], 0);
    pglUniform1i(s->places[FUMES], 1);
    pglUniform4f(s->places[SHOWN], (at.marginX + fitX) / fit, (at.marginY + fitY) / fit, fullW / fit, fullH / fit);
    pglUniform4f(s->places[FROM], p->x - at.moveX / fit * (1 - p->slowX), p->y - at.moveY / fit * (1 - p->slowY), p->time - gpu_back() * p->pace, 0);
    pglUniform4f(s->places[TINT], (float)p->fumes->w, (float)p->fumes->h, p->cell, 0);
    blend_for_abe(0, 0);
    glColor4f(1, 1, 1, 1);
    /* The alpha channel tells the shadow pass what is solid. Hot air
     * refracts the picture without adding another surface to the level. */
    if (p->air) glColorMask(1, 1, 1, 0);
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? c.r : c.l, y = (i & 2) ? c.b : small ? c.t - 2 : c.t;     /* a little more, for the edge is smoothed */
        float u = ((x - at.moveX - fitX) / fit - VIEW_W / 2) / p->cell, v = ((y - at.moveY - fitY) / fit - VIEW_H / 2) / p->cell;
        glTexCoord4f((x - fitX) / fit, (y - fitY) / fit, 0.5f + (u + 0.5f + p->offX) / p->fumes->w, 0.5f + (v + 0.5f + p->offY) / p->fumes->h);
        glVertex2i(x, y);
    }
    glEnd();
    if (p->air) glColorMask(1, 1, 1, 1);
    pglUseProgram(0);
    if (!small) return;
    pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
    glViewport(at.x, at.y, at.w, at.h);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, small);
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? c.r : c.l, y = (i & 2) ? c.b : c.t;
        glTexCoord2f((float)(x + at.marginX) / fullW, 1.0f - (float)(y + at.marginY) / fullH);
        glVertex2i(x, y);
    }
    glEnd();
}

/* There are thousands: all in one go, and none that is not in the picture. */
static void dots_draw(const OwnPacket *own) {
    enum { AT_ONCE = 2048 };
    static struct Corner { float x, y; unsigned char r, g, b, a; } corners[AT_ONCE * 4];
    const DotPacket *p = (const DotPacket *)own;
    GpuPlace at = gpu_place();
    float back = gpu_back(), scale = (float)at.h / (VIEW_H + 2 * at.marginY), moveX = at.moveX * p->level, moveY = at.moveY * (p->down ? p->down : p->level);
    float l = -at.marginX - 4, r = VIEW_W + at.marginX, t = -at.marginY - 4, b = VIEW_H + at.marginY;
    int i, k, n = 0, pile = p->pile && pile_begin(&at);
    if (pile) scale = 1;                                    /* the pile has the pixels of the game */
    if (at.haveShader) pglUseProgram(0);
    glDisable(GL_TEXTURE_2D);
    blend_for_abe(0, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(2, GL_FLOAT, sizeof corners[0], &corners[0].x);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof corners[0], &corners[0].r);
    for (i = 0; i <= p->count; i++) {
        if (n && (i == p->count || n == AT_ONCE)) {
            glDrawArrays(GL_QUADS, 0, n * 4);
            n = 0;
        }
        if (i < p->count) {
            const Dot *d = &p->dots[i];
            float x = d->x + moveX - d->dx * back, y = d->y + moveY - d->dy * back;
            struct Corner *c = &corners[n * 4];
            if (x < l || x >= r || y < t || y >= b) continue;
            /* To whole pixels of the window: all are equally large. */
            x = ((int)((x + 4096) * scale + 0.5f)) / scale - 4096;
            y = ((int)((y + 4096) * scale + 0.5f)) / scale - 4096;
            for (k = 0; k < 4; k++) c[k] = (struct Corner){ x + (k == 1 || k == 2) * d->size, y + (k > 1) * d->size, d->r, d->g, d->b, 255 };
            n++;
        }
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_COLOR_ARRAY);
    glColor4f(1, 1, 1, 1);
    if (pile) pile_end(&at, p->pile, 0);
}

/* Each goes on by its own way between two steps. As sharp as the picture is. */
static void lines_draw(const OwnPacket *own) {
    const LinePacket *p = (const LinePacket *)own;
    GpuPlace at = gpu_place();
    float back = gpu_back();
    int i;
    if (at.haveShader) pglUseProgram(0);
    glDisable(GL_TEXTURE_2D);
    blend_for_abe(1, ADDED);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    for (i = 0; i < p->count; i++) {
        const Line *l = &p->lines[i];
        float x = l->x + at.moveX - l->dx * back, y = l->y + at.moveY - l->dy * back;
        float size = sqrtf(l->dx * l->dx + l->dy * l->dy) + 0.001f, ax = -l->dy / size * p->wide / 2, ay = l->dx / size * p->wide / 2;
        float tx = x - l->dx * p->tail, ty = y - l->dy * p->tail;
        glColor4f(p->r * l->a, p->g * l->a, p->b * l->a, l->a);
        glVertex2f(x - ax, y - ay);
        glVertex2f(x + ax, y + ay);
        glColor4f(0, 0, 0, 0);
        glVertex2f(tx + ax, ty + ay);
        glVertex2f(tx - ax, ty - ay);
    }
    glEnd();
    glColor4f(1, 1, 1, 1);
    blend_for_abe(0, 0);
}

static void lamps_set(const OwnPacket *own) {
    const LampPacket *p = (const LampPacket *)own;
    GpuPlace place = gpu_place();
    float back = gpu_back(), at[LAMPS_MOST * 4], colour[LAMPS_MOST * 3];
    int i, n = p->count > LAMPS_MOST ? LAMPS_MOST : p->count;
    for (i = 0; i < n; i++) {
        const Lamp *l = &p->lamps[i];
        float strong = l->strong + (l->was - l->strong) * back;
        at[i * 4] = l->x + place.moveX - l->dx * back;
        at[i * 4 + 1] = l->y + place.moveY - l->dy * back;
        at[i * 4 + 2] = l->reach;
        at[i * 4 + 3] = 0;
        colour[i * 3] = l->r * strong;
        colour[i * 3 + 1] = l->g * strong;
        colour[i * 3 + 2] = l->b * strong;
    }
    gpu_lamps(at, colour, n);
}
/* ---- a light with real shadows ---------------------------------------------- */
/* The light is so far away that all its rays go the same way. A table has a column for each ray, side by side across the picture; its
 * lines tell how far that ray gets to the first thing in the way, of what is near and of what is far; one, all along, how much
 * of the light itself is to be seen; and the last how bright the shaft is that the ray is in, if it comes in shafts. */
enum { RAYS = 2048, LINE_NEAR = 0, LINE_FAR, LINE_OPEN, LINE_SHAFTS, LINES };
#define BEAM_PLACES \
    "#version 120\n" \
    "uniform sampler2D uScene, uBlocks, uHits, uLit;\n" \
    "uniform vec4 uShown, uFrom, uLight, uTint, uWay, uShaft, uDay, uTone;\n"    /* margins and size in game pixels; the light: x, y, how soft, how far it is \
        seen itself; which way it goes, how wide the table is, how bright the light is drawn */ \
    "vec2 place(vec2 p) { vec2 t = (p + uShown.xy) / uShown.zw; return vec2(t.x, 1.0 - t.y); }\n" \
    /* Its column, and how far along its ray; and what is there: far, how dark its shadow is, out, how much light is left then. */ \
    /* uDay: how strong daylight is, and whether the rays fan out: then a column is an angle, and straight up is where they begin. */ \
    "vec2 ray(vec2 p) {\n" \
    "  if (uDay.y > 0.0) { p -= uFrom.xy; return vec2(atan(p.x, p.y + 0.001) / 6.283185 + 0.5, length(p)); }\n" \
    "  p -= 0.5 * uShown.zw - uShown.xy; return vec2(dot(p, vec2(-uWay.y, uWay.x)) / uWay.z + 0.5, dot(p, uWay.xy) + 0.5 * uWay.z);\n}\n" \
    /* Something large before the light takes most of it away; the rest comes round it. */ \
    "float open_() { return mix(0.32, 1.0, texture2D(uHits, vec2(0.5, 2.5 / 4.0)).r); }\n" \
    /* How bright its shaft is there, and which side of it that is. uShaft: where the picture is in them, how far apart they are, the time. */ \
    "vec2 shaft(float column, float y) {\n" \
    "  vec2 s = texture2D(uHits, vec2(column, 3.5 / 4.0)).rg;\n" \
    "  y = max(y + uShaft.y, 0.0) / uLight.w;\n" \
    "  return vec2(2.0 * s.x / (1.0 + y * y), s.y);\n" \
    "}\n" \
    "vec4 hit(float column, float line) {\n" \
    "  vec4 h = floor(texture2D(uHits, vec2(column, line)) * 255.0 + 0.5), low = floor(h / 64.0);\n" \
    "  return vec4(h.r * 4.0 + low.g, (h.g - low.g * 64.0) / 63.0, h.b * 4.0 + low.a, (h.a - low.a * 64.0) / 63.0);\n" \
    "}\n"
/* Which layer a point is of, the picture's alpha tells. It is 0 when the backdrop has been drawn, and whatever is drawn writes 1; it
 * is made weaker by OF_FAR when what is far has been drawn, and by OF_GROUND after the ground. So: backdrop 0, far 0.175,
 * ground 0.7, sprites 1. See-through things leave it as it is, and count as what is behind them. */
#define OF_FAR 0.25f
#define OF_GROUND 0.7f
#define BEAM_LAYERS \
    "bool is_near(float a) { return a > 0.40; }\n" \
    "bool is_far(float a) { return a > 0.09 && a < 0.40; }\n"
static const char k_weaker[] = BEAM_PLACES
    "void main() { gl_FragColor = vec4(uTint.x); }\n";
/* What stands in the way: red near. Green far; half = something near is before it, so that it cannot be told. */
static const char k_drawn[] = BEAM_PLACES BEAM_LAYERS
    "uniform vec4 uGlow[24];\n"            /* the middle and half the size of what shines: that is not in the way */
    "uniform int uGlows;\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy;\n"
    "  vec2 t = (floor(place(p) * uTint.xy) + 0.5) / uTint.xy;\n"      /* one point of the picture, not a mean: that would be another layer */
    "  float a = texture2D(uScene, t).a, is = is_near(a) ? 1.0 : 0.0;\n"
    "  if (a > 0.9) for (int i = 0; i < uGlows; i++) { vec2 d = abs(p - uGlow[i].xy) - uGlow[i].zw; if (max(d.x, d.y) < 0.0) is = 0.0; }\n"
    "  gl_FragColor = vec4(is, is_near(a) ? 0.5 : is_far(a) ? 1.0 : 0.0, 0.0, 1.0);\n"
    "}\n";
/* Something small that shines: a little in the air, more on what is near it. */
static const char k_glow[] = BEAM_PLACES
    "void main() {\n"
    "  float n = clamp(1.0 - length(gl_TexCoord[0].xy - uTint.xy) / uLight.w, 0.0, 1.0);\n"
    "  gl_FragColor = vec4(uLight.rgb * n * n * (0.10 + 1.3 * texture2D(uScene, place(gl_TexCoord[0].xy)).rgb), 1.0);\n"
    "}\n";
/* What covers the edge of the picture where a ray comes in may be larger than can be seen. So the light goes on behind it, much
 * weaker behind something thick. And what is close to that edge throws only as much of a shadow as it would there: when the picture
 * moves on, no shadow comes or goes at once. */
static const char k_hits[] = BEAM_PLACES
    "float any(float n) { return fract(sin(n * 12.9898) * 43758.5453); }\n"
    "float wave(float x, float n) { float a = floor(x), f = x - a; f = f*f*(3.0-2.0*f); return mix(any(a + n * 57.0), any(a + 1.0 + n * 57.0), f); }\n"
    /* One that is `half_` wide to each side, with finer rays in it that shift slowly. */
    "vec2 one(float x, float half_, float id, float much) {\n"
    "  float s = x / half_, t = uShaft.w;\n"
    "  s += 0.05 * sin(t * 0.21 + id * 2.7);\n"
    "  if (abs(s) > 1.25) return vec2(0.0);\n"
    "  float fine = 0.55 * wave(s * 2.5 + 40.0 + t * 0.06, id) + 0.45 * wave(s * 7.0 + 40.0 - t * 0.09, id + 3.0);\n"
    "  much *= (1.0 - smoothstep(0.55, 1.25, abs(s))) * (0.25 + 1.2 * smoothstep(0.25, 0.80, fine)) * (0.88 + 0.12 * sin(t * 0.33 + id * 1.9));\n"
    "  return vec2(much, much * clamp(0.5 + 0.5 * s, 0.0, 1.0));\n"
    "}\n"
    /* Each stays well within its place and the next ones, so three are all that can be here. */
    "vec2 shafts() {\n"
    "  vec2 side = vec2(-uWay.y, uWay.x), sum = vec2(0.0);\n"
    "  float u = ((gl_FragCoord.x / 2048.0 - 0.5) * uWay.z + dot(0.5 * uShown.zw - uShown.xy + uShaft.xy, side)) / uShaft.z, id = floor(u);\n"
    "  for (float i = -1.0; i < 1.5; i += 1.0) {\n"
    "    float k = id + i, own = any(k + 200.0), x = u - k - 0.5 - 0.25 * (own - 0.5);\n"
    "    sum += one(x, 0.17 + 0.10 * any(k + 300.0), k + 200.0, 0.80 + 0.35 * own) + one(x - 0.42, 0.07 + 0.03 * own, k + 260.0, 0.45);\n"
    "  }\n"
    "  return sum;\n"
    "}\n"
    "float is(vec2 from, vec2 way, float d) { vec2 t = place(from + way * d); return gl_FragCoord.y < 1.0 ? texture2D(uBlocks, t).r : texture2D(uBlocks, t).g; }\n"
    "void main() {\n"
    "  if (gl_FragCoord.y > 3.0) {\n"
    "    vec2 s = uShaft.z > 0.0 ? shafts() : vec2(0.0);\n"
    "    gl_FragColor = vec4(s.x / 2.0, s.y / max(s.x, 0.001), 0.0, 1.0);\n"
    "    return;\n"
    "  }\n"
    "  if (gl_FragCoord.y > 2.0) {\n"
    "    float seen = 0.0, i;\n"
    "    for (i = 0.5; i < 64.0; i += 1.0) {\n"               /* evenly over a circle */
    "      vec2 is = texture2D(uBlocks, place(uFrom.xy + 1.4 * uFrom.w * sqrt(i / 64.0) * vec2(cos(i * 2.39996), sin(i * 2.39996)))).rg;\n"
    "      if (max(is.r, is.g) < 0.75) seen += 1.0 / 64.0;\n"
    "    }\n"
    "    gl_FragColor = vec4(smoothstep(0.0, 0.85, seen));\n"
    "    return;\n"
    "  }\n"
    "  vec2 from = 0.5 * uShown.zw - uShown.xy + vec2(-uWay.y, uWay.x) * (gl_FragCoord.x / 2048.0 - 0.5) * uWay.z - uWay.xy * 0.5 * uWay.z;\n"
    "  vec2 way = uWay.xy;\n"
    "  if (uDay.y > 0.0) {\n"
    "    float turn = (gl_FragCoord.x / 2048.0 - 0.5) * 6.283185;\n"
    "    from = uFrom.xy;\n"
    "    way = vec2(sin(turn), cos(turn));\n"
    "    way += vec2(abs(way.x) < 0.0001 ? 0.0002 : 0.0, abs(way.y) < 0.0001 ? 0.0002 : 0.0);\n"
    "  }\n"
    "  vec2 a = (-uShown.xy - from) / way, b = (uShown.zw - uShown.xy - from) / way;\n"
    "  float start = floor(max(max(min(a.x, b.x), min(a.y, b.y)), 0.0)) + 1.0, end = min(min(max(a.x, b.x), max(a.y, b.y)), 1000.0);\n"
    "  float out_ = 0.0, far = 1023.0, dark = 1.0, left = 1.0, d, v;\n"
    "  for (d = start; d < end; d += 1.0) {\n"
    "    v = is(from, way, d);\n"
    "    if (v < 0.25) { if (out_ == 0.0) out_ = d; }\n"
    "    else if (v > 0.75 && out_ > 0.0) { far = d; break; }\n"
    "  }\n"
    "  if (out_ == 0.0) out_ = 1023.0;\n"
    "  if (out_ > start) left = min(exp((start - out_) / 90.0), 0.98);\n"
    "  if (far - start < 48.0) {\n"
    "    for (d = far; d < end; d += 1.0) if (is(from, way, d) < 0.25) break;\n"
    "    dark = max(smoothstep(0.0, 48.0, far - start), 1.0 - exp((far - d) / 90.0));\n"
    "  }\n"
    "  gl_FragColor = vec4(floor(far / 4.0), mod(far, 4.0) * 64.0 + floor(dark * 63.0 + 0.5), floor(out_ / 4.0), mod(out_, 4.0) * 64.0 + floor(left * 63.0 + 0.5)) / 255.0;\n"
    "}\n";
/* What gets there: light past what is near, past what is far, and light on the edges of both. Right behind a thing its shadow is
 * sharp. Further on it gets softer, for the light is not a point, and fills with haze. */
static const char k_lit[] = BEAM_PLACES
    "vec2 seen(vec2 at, float line, float fade) {\n"    "  vec4 here = hit(at.x, line), h;\n"
    "  float one = 1.0 / uWay.z, shade = 0.0, i;\n"
    "  float first = min(here.x, min(hit(at.x - 5.0 * one, line).x, hit(at.x + 5.0 * one, line).x));\n"
    "  float wide = (0.3 + uFrom.z * max(at.y - first, 0.0)) * one;\n"
    "  if (at.y > first) for (i = -3.0; i <= 3.0; i += 1.0) {\n"
    "    h = hit(at.x + i / 3.0 * wide, line);\n"
    "    shade += at.y > h.x + 0.5 ? h.y * exp(-(at.y - h.x) / fade) : 0.0;\n"
    "  }\n"
    "  float in_ = at.y - here.x, out_ = here.z - at.y, rim = 0.0;\n"
    "  if (in_ > -1.0) rim = exp(-max(in_ - 1.0, 0.0) / 3.0) * here.w * here.y;\n"
    "  if (out_ > 0.0 && here.w < 0.99) rim = max(rim, exp(-out_ / 2.5));\n"
    /* Behind what covers the edge it gets light again as in any shadow. */
    "  float left = here.w > 0.99 || out_ > 0.0 ? 1.0 : 1.0 - (1.0 - here.w) * exp(out_ / fade);\n"
    "  return vec2((1.0 - shade / 7.0) * left, rim);\n"
    "}\n"
    "void main() {\n"
    "  vec2 here = ray(gl_TexCoord[0].xy);\n"
    "  gl_FragColor = vec4(seen(here, 0.5 / 4.0, uTint.x), seen(here, 1.5 / 4.0, uTint.x * 1.5)).xzyw;\n"
    "}\n";
/* Another way to get that, where shadows are to be soft: they flow through the picture. What is in the way is drawn small; then each point
 * takes the shadow that is one step nearer to the light, and the next time two, four and so on, each time a little weaker and wider. So
 * that of a small thing is soon gone, and that of a large one goes on; and no ray can differ from the one beside it. */
#define FLOW_WAY \
    "vec2 way_(vec2 p) { vec2 d = p - uFrom.xy; return uDay.y > 0.0 ? d / max(length(d), 1.0) : uWay.xy; }\n"
static const char k_solid[] = BEAM_PLACES BEAM_LAYERS
    "uniform vec4 uGlow[24];\n"
    "uniform int uGlows;\n"
    "float is(vec2 p) { return is_near(texture2D(uScene, place(p)).a) ? 1.0 : 0.0; }\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy;\n"
    "  float all = 0.25 * (is(p + uTint.xx) + is(p + vec2(-uTint.x, uTint.x)) + is(p + vec2(uTint.x, -uTint.x)) + is(p - uTint.xx));\n"
    "  for (int i = 0; i < uGlows; i++) { vec2 d = abs(p - uGlow[i].xy) - uGlow[i].zw; if (max(d.x, d.y) < 0.0) all = 0.0; }\n"
    /* How much there is around it: what is small hardly throws a shadow. */
    "  if (all > 0.0) {\n"
    "    float much = 0.0, i;\n"
    "    for (i = 0.5; i < 16.0; i += 1.0) much += is(p + 24.0 * sqrt(i / 16.0) * vec2(cos(i * 2.39996), sin(i * 2.39996))) / 16.0;\n"
    "    all *= mix(mix(0.12, 0.45, uDay.z), 1.0, smoothstep(0.25, 0.85, much));\n"
    /* The sun is a disc, not a point: what is before it only takes some of its light, see open_. Its shadow begins beside it. */
    "    all *= mix(1.0, smoothstep(0.5, 1.6, length(p - uFrom.xy) / uFrom.w), uDay.z);\n"
    "  }\n"
    "  gl_FragColor = vec4(all);\n"
    "}\n";
/* uTint: how far this step is, how much of the shadow is left after it. */
static const char k_flow[] = BEAM_PLACES FLOW_WAY
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy, way = way_(p), to = uTint.x * way, side = vec2(-way.y, way.x) * uFrom.z * uTint.x;\n"
    "  if (uDay.y > 0.0 && dot(p - uFrom.xy, way) < uTint.x) to = p - uFrom.xy;\n"
    "  float come = 0.34 * texture2D(uBlocks, place(p - to)).r\n"
    "    + 0.22 * (texture2D(uBlocks, place(p - to + 0.5 * side)).r + texture2D(uBlocks, place(p - to - 0.5 * side)).r)\n"
    "    + 0.11 * (texture2D(uBlocks, place(p - to + side)).r + texture2D(uBlocks, place(p - to - side)).r);\n"
    "  gl_FragColor = vec4(max(texture2D(uBlocks, place(p)).r, come * uTint.y));\n"
    "}\n";
/* As k_lit gives it, but for what is far. What is near gets no shadow: a cloud is painted in several layers, which would throw them on each other.
 * uBlocks: where the shadows are, uHits: what is near, as it was. */
static const char k_soft[] = BEAM_PLACES BEAM_LAYERS FLOW_WAY
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy, way = way_(p);\n"
    "  float rim = 0.0;\n"
    "  if (is_near(texture2D(uScene, place(p)).a)) rim = 1.0 - 0.45 * texture2D(uHits, place(p - 1.5 * way)).r - 0.35 * texture2D(uHits, place(p - 3.0 * way)).r - 0.20 * texture2D(uHits, place(p - 5.0 * way)).r;\n"
    "  if (rim > 0.0 && uDay.z > 0.0) {\n"       /* only a thin line: the air is bright all around */
    "    rim = mix(rim, 0.35 * (1.0 - texture2D(uHits, place(p - 1.2 * way)).r), uDay.z);\n"
    "  }\n"
    "  gl_FragColor = vec4(1.0 - texture2D(uBlocks, place(p)).r, 1.0, rim, 0.0);\n"
    "}\n";
static const char k_beams[] = BEAM_PLACES BEAM_LAYERS
    "uniform vec4 uHaze, uAir;\n"                 /* what is left in the dark, and the haze there */
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy, t = place(p), d = p - uFrom.xy;\n"
    "  vec4 scene = texture2D(uScene, t), lit = texture2D(uLit, t);\n"
    "  if (uAir.y > 0.0 && !is_near(scene.a)) {\n"        /* only with what is far itself: nothing of what is near gets into it */
    "    vec4 sum = vec4(scene.rgb, 1.0);\n"
    "    float some = scene.a;\n"           /* the outer ones first: with nothing but backdrop there, which is soft as it is, they are enough */
    "    for (float i = 11.5; i > 0.0; i -= 1.0) {\n"
    "      if (i < 7.0 && some < 0.02) break;\n"
    "      vec4 one = texture2D(uScene, place(p + uAir.y * 1.5 * sqrt(i / 12.0) * vec2(cos(i * 2.39996), sin(i * 2.39996))));\n"
    "      if (!is_near(one.a)) sum += vec4(one.rgb, 1.0);\n"
    "      some = max(some, one.a);\n"
    "    }\n"
    "    scene.rgb = sum.rgb / sum.a;\n"
    "  }\n"
    "  if (is_near(scene.a)) scene.rgb = max(scene.rgb - uAir.z, 0.0) / (1.0 - uAir.z);\n"
    /* How much of what is there is far, not backdrop: with haze between them there is no line where one ends. */
    "  float much = uAir.y > 0.0 ? clamp(scene.a / 0.22, 0.0, 1.0) : is_far(scene.a) ? 1.0 : 0.0;\n"
    "  if (!is_near(scene.a)) scene.rgb = min(scene.rgb * mix(uAir.x, 1.0, much), 1.0);\n"
    "  vec3 now = scene.rgb * mix(uTone.rgb, vec3(1.0), scene.a > 0.85 ? 0.35 : 0.0);\n"     /* who moves has to be seen at night, too */
    "  float far = length(d);\n"
    "  float open = open_();\n"
    "  vec3 light = uLight.rgb * open / (1.0 + far * far / (uLight.w * uLight.w));\n"
    /* The dark is not black: light that has been thrown about in the haze gets there, the redder the further it came. */
    "  vec3 dark = uHaze.x * mix(vec3(1.55, 0.85, 0.55), vec3(0.90, 0.96, 1.30), uDay.z), haze = uHaze.yzw / (1.0 + far / (2.0 * uLight.w));\n"
    "  if (is_near(scene.a)) {\n"                                        /* near: dark against the light, but for its edge */
    /* On who walks about only a thin line of it, or it would hide what he looks like. */
    "    vec3 edge = scene.a > 0.85 ? lit.b * lit.b * (0.10 + 1.6 * now) : lit.b * (0.45 + 5.0 * now);\n"
    "    vec3 veil = uAir.w * uDay.z * uLight.rgb * exp(-far / (2.2 * uFrom.w));\n"     /* the glow of the sun spills over what is before it */
    "    now = 1.0 - (1.0 - now * mix(vec3(1.0), vec3(1.05, 0.99, 0.90), uDay.z)) * exp(-light * edge - veil);\n"
    "  } else {\n"
    "    vec3 far_ = now, back = now;\n"
    "    if (much > 0.0) {\n"                                                          /* far: in the shade of what is near, and in the haze */
    "      far_ *= mix(dark, vec3(0.80), lit.r * open);\n"
    "      if (uAir.y > 0.0) far_ = mix(far_, uHaze.yzw * 5.0, 0.30);\n"
    "      far_ = 1.0 - (1.0 - far_) * exp(-haze * 0.6 * (1.0 - lit.r) - light * lit.r * (0.16 + lit.a * (0.25 + 3.0 * far_)));\n"
    "    }\n"
    "    if (much < 1.0) {\n"                                                          /* the backdrop: what is far throws a weaker shadow */
    "      float all = max(lit.r * mix(0.50, 1.0, lit.g) * open, exp(-far * far / (3.0 * uFrom.w * uFrom.w)));\n"
    "      float in_ = far / uFrom.w;\n"          /* a small sun, and its glow in the haze; what is painted there stands before it */
    "      vec3 sun = uWay.w * mix(uLight.rgb, mix(vec3(1.7, 1.25, 0.6), 1.3 * uLight.rgb, uTone.a), back.g) * (0.25 + 2.2 * back) * (2.5 * exp(-in_ * in_) + 1.1 / (1.0 + 0.35 * in_ * in_));\n"
    /* Seen through haze it is solid in the middle and has a very soft edge, and what drifts by before it hides now more, now less of it. */
    "      if (uAir.y > 0.0) sun = uWay.w * vec3(1.0, 0.80, 0.52) * ((0.85 + 0.6 * back.r) * 1.60 * pow(1.0 - smoothstep(0.30, 1.95, in_), 1.6) + (0.55 + 1.5 * back.r) * (0.40 * exp(-0.50 * in_) + 0.06 * exp(-0.16 * in_)));\n"
    "      back = 1.0 - (1.0 - back * mix(dark, vec3(1.0), all)) * exp(-haze * (1.0 - all) - light * all * mix(vec3(1.0), 0.15 + 0.75 * back, uDay.z) - sun);\n"
    "    }\n"
    "    now = mix(back, far_, much);\n"
    "  }\n"
    "  gl_FragColor = vec4(now, 1.0);\n"
    "}\n";
/* The same light where it comes in from above, in shafts: the room is no darker for it, and in a shaft what stands in its way
 * throws a shadow that is faint and blue. */
static const char k_shafts[] = BEAM_PLACES BEAM_LAYERS
    "uniform vec4 uHaze;\n"
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy, t = place(p), s = shaft(ray(p).x, p.y);\n"
    "  vec4 scene = texture2D(uScene, t), lit = texture2D(uLit, t);\n"
    "  vec3 now = scene.rgb, light = s.x * uLight.rgb * mix(vec3(0.55, 1.45, 1.06), vec3(1.75, 0.62, 0.96), s.y);\n"
    "  vec3 dark = mix(vec3(1.0), uHaze.x * vec3(0.80, 0.95, 1.35), min(1.5 * s.x, 1.0)), haze = uHaze.yzw * min(1.5 * s.x, 1.0);\n"
    "  if (is_near(scene.a)) {\n"
    "    vec3 edge = scene.a > 0.85 ? lit.b * lit.b * (0.10 + 1.6 * now) : lit.b * (0.30 + 3.0 * now);\n"
    "    now = 1.0 - (1.0 - now) * exp(-light * edge);\n"
    "  } else {\n"
    "    float all = is_far(scene.a) ? lit.r : lit.r * mix(0.12, 1.0, lit.g);\n"
    "    vec3 much = is_far(scene.a) ? 0.50 + lit.a * 0.35 + 2.0 * now : vec3(0.95);\n"
    "    now = 1.0 - (1.0 - now * mix(dark, vec3(1.0), all)) * exp(-haze * (1.0 - all) - light * all * much);\n"
    "  }\n"
    "  gl_FragColor = vec4(now, 1.0);\n"
    "}\n";
/* Daylight: the picture is as bright as it was, but for the shadows, and what is lit in the haze between them. */
static const char k_day[] = BEAM_PLACES BEAM_LAYERS
    "uniform vec4 uHaze;\n"
    "void main() {\n"
    "  vec2 t = place(gl_TexCoord[0].xy);\n"
    "  vec4 scene = texture2D(uScene, t), lit = texture2D(uLit, t);\n"
    "  vec3 now = scene.rgb * mix(uTone.rgb, vec3(1.0), scene.a > 0.85 ? 0.40 : 0.0), dark = mix(vec3(1.0), uHaze.x * vec3(0.82, 0.95, 1.30), uDay.x);\n"
    "  if (is_near(scene.a)) {\n"
    "    float edge = scene.a > 0.85 ? 0.25 * lit.b * lit.b : lit.b;\n"
    "    now = 1.0 - (1.0 - now) * exp(-uLight.rgb * uDay.x * edge * (0.10 + 1.1 * now));\n"
    "  } else {\n"
    /* The haze lies low, and there is a little everywhere. Not as the layers are: their upper edge would be seen. */
    "    float thick = smoothstep(40.0, 200.0, gl_TexCoord[0].y);\n"
    "    now *= mix(vec3(1.0), dark, (1.0 - lit.r) * mix(0.45, 1.0, thick));\n"
    "    now = 1.0 - (1.0 - now) * exp(-uLight.rgb * uDay.x * lit.r * mix(0.0, 0.12, thick) - uHaze.yzw * (1.0 - lit.r));\n"
    "  }\n"
    "  gl_FragColor = vec4(now, 1.0);\n"
    "}\n";
/* Dust: as bright as the light is there, and nothing in the shade. */
static const char k_motes[] = BEAM_PLACES
    "void main() {\n"
    "  vec2 p = gl_TexCoord[0].xy, d = p - uFrom.xy;\n"
    "  vec2 at = ray(p) - vec2(0.0, gl_TexCoord[0].w);\n"      /* what lies on something: is there light right before it? */
    "  float far = uShaft.z > 0.0 ? 0.0 : length(d), line, much = uShaft.z > 0.0 ? min(1.4 * shaft(ray(p).x, p.y).x, 1.0) : open_();\n"
    "  for (line = 0.5 / 4.0; line < 0.45; line += 1.0 / 4.0) {\n"          /* not in haze, and not before what hides the light itself */
    "    vec4 h = hit(at.x, line);\n"
    "    much *= (1.0 - h.y * clamp((at.y - h.x + 4.0) / 4.0, 0.0, 1.0)) * (h.w < 0.99 ? h.w * clamp((at.y - h.z) / 4.0, 0.0, 1.0) : 1.0);\n"
    "  }\n"
    "  much /= 1.0 + 0.5 * far * far / (uLight.w * uLight.w);\n"
    "  gl_FragColor = vec4(uTint.rgb * (gl_TexCoord[0].z * much * 1.5), 1.0);\n"
    "}\n";

typedef struct OwnTexture { GLuint name; int w, h; } OwnTexture;
static void own_texture(OwnTexture *t, int w, int h, int smooth) {        /* it is bound then */
    if (!t->name) glGenTextures(1, &t->name);
    glBindTexture(GL_TEXTURE_2D, t->name);
    if (t->w == w && t->h == h) return;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t->w = w, t->h = h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    texture_edges();
    if (smooth) return;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
}
static void whole(const GpuPlace *at) {
    int i;
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? VIEW_W + at->marginX : -at->marginX, y = (i & 2) ? VIEW_H + at->marginY : -at->marginY;
        glTexCoord2f((float)x, (float)y);
        glVertex2i(x, y);
    }
    glEnd();
}
enum { UNIT_BLOCKS = 1, UNIT_HITS = 3, UNIT_LIT };              /* 2 is the noise */
static void on_unit(int unit, GLuint name) {
    pglActiveTexture(0x84C0 + unit);
    glBindTexture(GL_TEXTURE_2D, name);
    pglActiveTexture(0x84C0);
}
static void set4(GLuint program, const char *name, float x, float y, float z, float w) { pglUniform4f(pglGetUniformLocation(program, name), x, y, z, w); }
static void beam_program(GLuint program, const BeamPacket *p, const GpuPlace *at) {
    pglUseProgram(program);
    pglUniform1i(pglGetUniformLocation(program, "uScene"), 0);
    pglUniform1i(pglGetUniformLocation(program, "uBlocks"), UNIT_BLOCKS);
    pglUniform1i(pglGetUniformLocation(program, "uHits"), UNIT_HITS);
    pglUniform1i(pglGetUniformLocation(program, "uLit"), UNIT_LIT);
    set4(program, "uShown", (float)at->marginX, (float)at->marginY, (float)(VIEW_W + 2 * at->marginX), (float)(VIEW_H + 2 * at->marginY));
    set4(program, "uFrom", p->x, p->y, p->size, p->body);
    set4(program, "uLight", p->r, p->g, p->b, p->reach);
    set4(program, "uTint", p->fade, 0, 0, 0);
    set4(program, "uWay", p->wayX, p->wayY, (float)(VIEW_W + 2 * at->marginX + VIEW_H + 2 * at->marginY), p->sun);
    set4(program, "uShaft", p->shaftX - at->moveX * p->shaftGoX, p->shaftY - at->moveY * p->shaftGoY, p->shafts, p->time - gpu_back() * p->pace);
    set4(program, "uHaze", p->dark, p->hazeR, p->hazeG, p->hazeB);
    set4(program, "uAir", p->bright, p->blur, p->black, p->blur > 0 ? 0.06f : 0.30f);
    set4(program, "uDay", p->day, (float)p->fans, p->sky, 0);
    if (p->toneR > 0) set4(program, "uTone", p->toneR, p->toneG, p->toneB, 1);
    else set4(program, "uTone", 1, 1, 1, 0);
}
/* What is drawn goes into those lines of that texture from now on. */
static int draw_into(GLuint fbo, const OwnTexture *t, int line, int lines) {
    pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->name, 0);
    glViewport(0, 0, t->w, t->h);
    glScissor(0, line, t->w, lines);
    return pglCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}
static void glows_draw(GLuint program, const BeamPacket *p, const GpuPlace *at) {
    int i, k;
    if (!p->glowCount) return;
    beam_program(program, p, at);
    blend_for_abe(1, ADDED);
    for (i = 0; i < p->glowCount; i++) {
        const BeamGlow *g = &p->glows[i];
        float x = g->x + g->w / 2.0f + at->moveX, y = g->y + g->h / 2.0f + at->moveY;
        set4(program, "uLight", g->r, g->g, g->b, (float)g->reach);
        set4(program, "uTint", x, y, 0, 0);
        glBegin(GL_TRIANGLE_STRIP);
        for (k = 0; k < 4; k++) {
            float cx = x + (k & 1 ? g->reach : -g->reach), cy = y + (k & 2 ? g->reach : -g->reach);
            glTexCoord2f(cx, cy);
            glVertex2f(cx, cy);
        }
        glEnd();
    }
}
/* Each goes on by its own way between two steps. In whole pixels of the window, so that all are equally large. */
static void motes_draw(GLuint program, const BeamPacket *p, const GpuPlace *at) {
    float back = gpu_back(), scale = (float)at->h / (VIEW_H + 2 * at->marginY);
    int i, k;
    if (!p->moteCount) return;
    beam_program(program, p, at);
    if (p->shafts) set4(program, "uTint", 0.62f, 0.70f, 1.0f, 0);
    else set4(program, "uTint", 1.0f, 0.80f, 0.52f, 0);
    blend_for_abe(1, ADDED);
    glBegin(GL_QUADS);
    for (i = 0; i < p->moteCount; i++) {
        const Dot *d = &p->motes[i];
        float x = d->x + at->moveX - d->dx * back, y = d->y + at->moveY - d->dy * back, size;
        if (d->r < 6 || x < -at->marginX - 1 || y < -at->marginY - 1 || x > VIEW_W + at->marginX || y > VIEW_H + at->marginY) continue;
        size = d->b ? ((int)(scale * 0.5f) < 1 ? 1 : (int)(scale * 0.5f)) / scale : 1;       /* fine: half a pixel of the game */
        x = ((int)((x + 4096) * scale + 0.5f)) / scale - 4096;
        y = ((int)((y + 4096) * scale + 0.5f)) / scale - 4096;
        for (k = 0; k < 4; k++) {
            glTexCoord4f(x + 0.5f, y + 0.5f, d->r / 255.0f, d->g ? 14 : 0);     /* one brightness for all of it */
            glVertex2f(x + size * (k == 1 || k == 2), y + size * (k > 1));
        }
    }
    glEnd();
}
/* For k_drawn. */
static void glows_out(GLuint program, const BeamPacket *p, const GpuPlace *at) {
    float to[BEAM_GLOWS * 4];
    int i, n = p->what == BEAMS_DRAW ? p->glowCount : 0;
    if (n > BEAM_GLOWS) n = BEAM_GLOWS;
    for (i = 0; i < n; i++) {
        const BeamGlow *g = &p->glows[i];
        to[i * 4] = g->x + g->w / 2.0f + at->moveX;
        to[i * 4 + 1] = g->y + g->h / 2.0f + at->moveY;
        to[i * 4 + 2] = g->w / 2.0f + 3;
        to[i * 4 + 3] = g->h / 2.0f + 3;
    }
    pglUniform1i(pglGetUniformLocation(program, "uGlows"), n);
    if (n) pglUniform4fv(pglGetUniformLocation(program, "uGlow"), n, to);
}
static void beams_draw(const OwnPacket *own) {
    static const char *const sources[] = { k_weaker, k_drawn, k_hits, k_lit, k_solid, k_flow, k_soft, k_beams, k_shafts, k_day, k_glow, k_motes };
    enum { WEAKER, DRAWN, HITS, LIT, SOLID, FLOW_ON, SOFT, BEAMS, SHAFTS, DAY, GLOW, MOTES, PROGRAMS };
    static GLuint fbo, programs[PROGRAMS];
    static OwnTexture blocks, hits, lit;
    static int tried, bad;
    const BeamPacket *p = (const BeamPacket *)own;
    GpuPlace at = gpu_place();
    int per = light_pixels(&at), w = per * (VIEW_W + 2 * at.marginX), h = per * (VIEW_H + 2 * at.marginY), i;
    if (!at.haveShader || !at.picture || !pglUniform4f || !pglUniform4fv || !pglActiveTexture || !pglBlendFuncSeparate || bad || at.x || at.y) return;
    if (!tried) for (tried = 1, i = 0; i < PROGRAMS; i++) programs[i] = field_program(sources[i]);
    for (i = 0; i < PROGRAMS; i++) if (!programs[i]) return;
    if (!fbo) pglGenFramebuffers(1, &fbo);
    if (p->what == BEAMS_BEHIND || p->what == BEAMS_DRAW) gpu_tiles_ground(0);
    if (p->what == BEAMS_BEHIND) s_beams_have = 0;
    else if (s_beams_have != p->what) return;       /* one of them is missing */
    port_budget_draws("beams: layers");
    glColor4f(1, 1, 1, 1);
    blend_for_abe(0, 0);
    if (p->day > 0 && p->what == BEAMS_BEHIND) {            /* all that is behind the ground is one then */
        s_beams_have = BEAMS_FAR;
        return;
    }
    if ((p->what == BEAMS_FAR && p->day <= 0) || p->what == BEAMS_GROUND) {
        glColorMask(0, 0, 0, 1);
        glBlendFunc(GL_ZERO, GL_SRC_ALPHA);
        beam_program(programs[WEAKER], p, &at);
        set4(programs[WEAKER], "uTint", p->what == BEAMS_FAR ? OF_FAR : OF_GROUND, 0, 0, 0);
        whole(&at);
        glColorMask(1, 1, 1, 1);
        if (p->what == BEAMS_GROUND) gpu_tiles_ground(p->sky > 0);     /* a tower has tiles before Klaymen, too */
        s_beams_have = p->what + 1;
        pglUseProgram(0);
        blend_for_abe(0, 0);
        return;
    }
    glDisable(GL_BLEND);
    own_texture(&hits, RAYS, LINES, 0);
    own_texture(&lit, w, h, 1);
    own_texture(&blocks, w, h, 0);
    glBindTexture(GL_TEXTURE_2D, at.picture);           /* read while another one is drawn into */
    if (p->what == BEAMS_DRAW) {
        bad = !draw_into(fbo, &blocks, 0, h);
        beam_program(programs[DRAWN], p, &at);
        set4(programs[DRAWN], "uTint", (float)at.w, (float)at.h, 0, 0);
        glows_out(programs[DRAWN], p, &at);
        whole(&at);
        on_unit(UNIT_BLOCKS, blocks.name);
        if (p->day <= 0) {                  /* daylight is not in the picture, so nothing can be before it */
            port_budget_draws("beams: rays");
            /* Fans go another way, and only need to know how much of the light is seen. */
            if (p->fans) draw_into(fbo, &hits, LINE_OPEN, 1);
            else draw_into(fbo, &hits, 0, LINES);
            beam_program(programs[HITS], p, &at);
            whole(&at);
        }
        if (p->day > 0 || p->fans) {
            static OwnTexture flow[2];
            /* The shadows are soft: one point for 2x2 pixels of the game is enough, unless the light is to be as fine as can be. */
            int now = 0, step, cell = g_lightPixels > 2 ? 1 : 2, flowW = (w / per + cell - 1) / cell, flowH = (h / per + cell - 1) / cell;
            port_budget_draws("beams: soft");
            for (i = 0; i < 2; i++) own_texture(&flow[i], flowW, flowH, 1);
            glBindTexture(GL_TEXTURE_2D, at.picture);
            draw_into(fbo, &flow[0], 0, flowH);
            beam_program(programs[SOLID], p, &at);
            set4(programs[SOLID], "uTint", 0.25f * cell, 0, 0, 0);
            glows_out(programs[SOLID], p, &at);
            whole(&at);
            beam_program(programs[FLOW_ON], p, &at);
            for (step = cell; step <= (p->sky > 0 ? 256 : 128); step *= 2, now ^= 1) {
                on_unit(UNIT_BLOCKS, flow[now].name);
                draw_into(fbo, &flow[now ^ 1], 0, flowH);
                set4(programs[FLOW_ON], "uTint", (float)step, expf(-step / p->fade), 0, 0);
                whole(&at);
            }
            on_unit(UNIT_BLOCKS, flow[now].name);
            on_unit(UNIT_HITS, blocks.name);
            draw_into(fbo, &lit, 0, h);
            beam_program(programs[SOFT], p, &at);
            whole(&at);
            on_unit(UNIT_HITS, hits.name);
        } else {
            on_unit(UNIT_HITS, hits.name);
            port_budget_draws("beams: lit");
            draw_into(fbo, &lit, 0, h);
            beam_program(programs[LIT], p, &at);
            whole(&at);
        }
        on_unit(UNIT_LIT, lit.name);
    }
    pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
    glViewport(at.x, at.y, at.w, at.h);
    glScissor(at.x, at.y, at.w, at.h);
    if (p->what == BEAMS_DRAW) {
        static OwnTexture scene;
        port_budget_draws("beams: copy");
        own_texture(&scene, at.w, at.h, 0);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, at.x, at.y, at.w, at.h);
        port_budget_draws("beams: picture");
        beam_program(programs[p->day > 0 ? DAY : p->shafts ? SHAFTS : BEAMS], p, &at);
        whole(&at);
        glEnable(GL_BLEND);
        glows_draw(programs[GLOW], p, &at);
        motes_draw(programs[MOTES], p, &at);
        s_beams_have = 0;
    } else {                                /* only what is drawn from now on has an alpha */
        glColorMask(0, 0, 0, 1);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT);
        glColorMask(1, 1, 1, 1);
        s_beams_have = p->what + 1;
    }
    glEnable(GL_BLEND);
    pglUseProgram(0);
    blend_for_abe(0, 0);
}
static void tone_draw(const OwnPacket *own) {
    const TonePacket *p = (const TonePacket *)own;
    gpu_tone(p->half, p->sprites);
    if (!p->clear) return;
    glClearColor(p->r / 255.0f, p->g / 255.0f, p->b / 255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}
void SetTone(TonePacket *p) { SetOwn(&p->own, tone_draw); }
void SetBeams(BeamPacket *p) { SetOwn(&p->own, beams_draw); }
void SetLamps(LampPacket *p) { SetOwn(&p->own, lamps_set); }
void SetLines(LinePacket *p) { SetOwn(&p->own, lines_draw); }
static float s_fit = 1, s_fitX, s_fitY;
void FollowLayer(void *grid) { port_view_fit(grid, &s_fit, &s_fitX, &s_fitY); }
void SetLightField(LightPacket *p) {
    SetOwn(&p->own, light_draw);
    p->fit = s_fit;
    p->fitX = s_fitX;
    p->fitY = s_fitY;
}
void SetDots(DotPacket *p) { SetOwn(&p->own, dots_draw); }
void SetHaze(HazePacket *p) {
    SetOwn(&p->own, haze_draw);
    p->fit = s_fit;
    p->fitX = s_fitX;
    p->fitY = s_fitY;
}
