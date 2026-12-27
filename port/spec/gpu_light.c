/* gpu_light.c -- light that is laid over the picture, and grains (surface.h). */
#include <math.h>
#include "gpu_parts.h"
#include "view.h"

enum { ADDED = 1 << 5, PER_PIXEL = 2, HAZE_REACH = 6 };

static void sheet(const GpuPlace *at, const LightPacket *p) {
    int i;
    float fromX = p ? p->x - gpu_back() * p->paceX : 0;
    float moveX = p ? at->moveX * p->level : 0, moveY = p ? at->moveY * p->down : 0;
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? VIEW_W + at->marginX : -at->marginX;
        int y = (i & 2) ? VIEW_H + at->marginY : -at->marginY;
        if (p) {
            float u = (x - moveX - VIEW_W / 2) / p->cell, v = (y - moveY - VIEW_H / 2) / p->cell;
            glTexCoord4f(x - moveX + fromX, y - moveY + p->y, 0.5f + (u + 0.5f + p->offX) / p->flow->w, 0.5f + (v + 0.5f + p->offY) / p->flow->h);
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

static void shine(const GpuPlace *at, const LightPacket *p) {
    unsigned program = p->shader->program;
    bind_field(on_its_way(p));
    pglUseProgram(program);
    pglUniform1i(pglGetUniformLocation(program, "uFlow"), 0);
    pglUniform4f(pglGetUniformLocation(program, "uLight"), p->r, p->g, p->b, p->time - gpu_back() * p->pace);
    sheet(at, p);
    pglUseProgram(0);
}

/* The light is soft, and its shader has a lot to do for each pixel: two for one of the game's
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
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);     /* to the edge */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->tex, 0);
    s->bad = pglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    s->w = w;
    s->h = h;
    return s->bad ? 0 : s->fbo;
}

static void light_draw(const OwnPacket *own) {
    const LightPacket *p = (const LightPacket *)own;
    LightProgram *s = p->shader;
    GpuPlace at = gpu_place();
    int per = p->soft ? 1 : PER_PIXEL, w = per * (VIEW_W + 2 * at.marginX), h = per * (VIEW_H + 2 * at.marginY);
    GLuint texture = 0;
    if (!at.haveShader || !pglUniform4f) return;
    if (!s->tried) {
        s->tried = 1;
        s->program = field_program(s->fragment);
    }
    if (!s->program) return;
    if (at.haveFbo && at.w > w) {
        GLuint small = small_picture(w, h, &texture);
        if (small) {
            glViewport(0, 0, w, h);
            glDisable(GL_SCISSOR_TEST);
            glDisable(GL_BLEND);
            shine(&at, p);
            glEnable(GL_BLEND);
            glEnable(GL_SCISSOR_TEST);
            glViewport(at.x, at.y, at.w, at.h);
        } else texture = 0;
        pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
    }
    blend_for_abe(1, ADDED);
    if (p->covers) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    if (texture) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texture);
        glColor4f(1, 1, 1, 1);
        sheet(&at, NULL);
    } else shine(&at, p);
    blend_for_abe(0, 0);
}

static void haze_draw(const OwnPacket *own) {
    static GLuint scene;
    static int haveW, haveH;
    const HazePacket *p = (const HazePacket *)own;
    LightProgram *s = p->shader;
    GpuPlace at = gpu_place();
    int fullW = VIEW_W + 2 * at.marginX, fullH = VIEW_H + 2 * at.marginY, i;
    /* Between two steps the level has gone on by so much, and it with the level. */
    int l = p->l + (int)floorf(at.moveX), r = p->r + (int)ceilf(at.moveX), t = p->t + (int)floorf(at.moveY), b = p->b + (int)ceilf(at.moveY);
    unsigned program;
    GLuint small = 0;
    if (l < -at.marginX) l = -at.marginX;
    if (t < -at.marginY) t = -at.marginY;
    if (r > VIEW_W + at.marginX) r = VIEW_W + at.marginX;
    if (b > VIEW_H + at.marginY) b = VIEW_H + at.marginY;
    if (l >= r || t >= b || !at.haveShader || !pglUniform4f || !pglActiveTexture) return;
    if (!s->tried) {
        s->tried = 1;
        s->program = field_program(s->fragment);
    }
    program = s->program;
    if (!program) return;
    if (!scene) glGenTextures(1, &scene);
    glBindTexture(GL_TEXTURE_2D, scene);
    if (haveW != at.w || haveH != at.h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, at.w, at.h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);     /* to the edge */
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        haveW = at.w;
        haveH = at.h;
    }
    {   /* That part, and what may be bent into it. */
        int x0 = (l + at.marginX - HAZE_REACH) * at.w / fullW, x1 = (r + at.marginX + HAZE_REACH) * at.w / fullW;
        int from = p->seen && p->seen < t ? p->seen : t;
        int y0 = (VIEW_H + at.marginY - b - HAZE_REACH) * at.h / fullH, y1 = (VIEW_H + at.marginY - from + HAZE_REACH) * at.h / fullH;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > at.w) x1 = at.w;
        if (y1 > at.h) y1 = at.h;
        glReadBuffer(at.haveFbo ? GL_COLOR_ATTACHMENT0 : GL_BACK);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, at.x + x0, at.y + y0, x1 - x0, y1 - y0);
    }
    if (p->seen && at.haveFbo && at.w > PER_PIXEL * fullW) {
        if (small_picture(PER_PIXEL * fullW, PER_PIXEL * fullH, &small)) {
            glViewport(0, 0, PER_PIXEL * fullW, PER_PIXEL * fullH);
            glDisable(GL_SCISSOR_TEST);
        } else {
            small = 0;
            pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
        }
        glBindTexture(GL_TEXTURE_2D, scene);
    }
    pglActiveTexture(0x84C1);                               /* the second one */
    bind_field(p->fumes);
    pglActiveTexture(0x84C0);
    pglUseProgram(program);
    pglUniform1i(pglGetUniformLocation(program, "uScene"), 0);
    pglUniform1i(pglGetUniformLocation(program, "uFumes"), 1);
    pglUniform4f(pglGetUniformLocation(program, "uShown"), (float)at.marginX, (float)at.marginY, (float)fullW, (float)fullH);
    pglUniform4f(pglGetUniformLocation(program, "uFrom"), p->x - at.moveX, p->y - at.moveY, p->time, 0);
    pglUniform4f(pglGetUniformLocation(program, "uTint"), (float)p->fumes->w, (float)p->fumes->h, p->cell, 0);
    blend_for_abe(0, 0);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? r : l, y = (i & 2) ? b : small ? t - 2 : t;       /* a little more, for the edge is smoothed */
        float u = (x - at.moveX - VIEW_W / 2) / p->cell, v = (y - at.moveY - VIEW_H / 2) / p->cell;
        glTexCoord4f(x, y, 0.5f + (u + 0.5f + p->offX) / p->fumes->w, 0.5f + (v + 0.5f + p->offY) / p->fumes->h);
        glVertex2i(x, y);
    }
    glEnd();
    pglUseProgram(0);
    if (!small) return;
    pglBindFramebuffer(GL_FRAMEBUFFER, at.fbo);
    glViewport(at.x, at.y, at.w, at.h);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, small);
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? r : l, y = (i & 2) ? b : t;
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
    float back = gpu_back(), scale = (float)at.h / (VIEW_H + 2 * at.marginY), moveX = at.moveX * p->level, moveY = at.moveY * p->level;
    float l = -at.marginX - 4, r = VIEW_W + at.marginX, t = -at.marginY - 4, b = VIEW_H + at.marginY;
    int i, k, n = 0;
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
void SetLamps(LampPacket *p) { SetOwn(&p->own, lamps_set); }
void SetLines(LinePacket *p) { SetOwn(&p->own, lines_draw); }
void SetLightField(LightPacket *p) { SetOwn(&p->own, light_draw); }
void SetDots(DotPacket *p) { SetOwn(&p->own, dots_draw); }
void SetHaze(HazePacket *p) { SetOwn(&p->own, haze_draw); }
