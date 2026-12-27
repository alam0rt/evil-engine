/* gpu_light.c -- light that is laid over the picture, and grains (surface.h). */
#include <math.h>
#include "gpu_parts.h"
#include "view.h"

enum { ADDED = 1 << 5, PER_PIXEL = 2, HAZE_REACH = 6 };

static void sheet(const GpuPlace *at, const LightPacket *p) {
    int i, level = p && p->level;
    float moveX = level ? at->moveX : 0, moveY = level ? at->moveY : 0;
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? VIEW_W + at->marginX : -at->marginX;
        int y = (i & 2) ? VIEW_H + at->marginY : -at->marginY;
        if (p) {
            float u = (x - moveX - VIEW_W / 2) / p->cell, v = (y - moveY - VIEW_H / 2) / p->cell;
            glTexCoord4f(x - moveX + p->x, y - moveY + p->y, 0.5f + (u + 0.5f + p->offX) / p->flow->w, 0.5f + (v + 0.5f + p->offY) / p->flow->h);
        } else {
            glTexCoord2f((float)(i & 1), (float)!(i & 2));
        }
        glVertex2i(x, y);
    }
    glEnd();
}

static void shine(const GpuPlace *at, const LightPacket *p) {
    unsigned program = p->shader->program;
    bind_field(p->flow);
    pglUseProgram(program);
    pglUniform1i(pglGetUniformLocation(program, "uFlow"), 0);
    pglUniform4f(pglGetUniformLocation(program, "uLight"), p->r, p->g, p->b, p->time);
    sheet(at, p);
    pglUseProgram(0);
}

/* The light is soft, and its shader has a lot to do for each pixel: two for one of the game's
 * are enough. All of the picture is covered, so nothing has an edge that could show. */
static GLuint small_picture(int w, int h, GLuint *texture) {
    static GLuint fbo, tex;
    static int haveW, haveH, bad;
    if (bad) return 0;
    if (!fbo) {
        pglGenFramebuffers(1, &fbo);
        glGenTextures(1, &tex);
    }
    pglBindFramebuffer(GL_FRAMEBUFFER, fbo);
    *texture = tex;
    if (w == haveW && h == haveH) return fbo;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);     /* to the edge */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    pglFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    bad = pglCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE;
    haveW = w;
    haveH = h;
    return bad ? 0 : fbo;
}

static void light_draw(const OwnPacket *own) {
    const LightPacket *p = (const LightPacket *)own;
    LightProgram *s = p->shader;
    GpuPlace at = gpu_place();
    int w = PER_PIXEL * (VIEW_W + 2 * at.marginX), h = PER_PIXEL * (VIEW_H + 2 * at.marginY);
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
        int y0 = (VIEW_H + at.marginY - b - HAZE_REACH) * at.h / fullH, y1 = (VIEW_H + at.marginY - t + HAZE_REACH) * at.h / fullH;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > at.w) x1 = at.w;
        if (y1 > at.h) y1 = at.h;
        glReadBuffer(at.haveFbo ? GL_COLOR_ATTACHMENT0 : GL_BACK);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, at.x + x0, at.y + y0, x1 - x0, y1 - y0);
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
        int x = (i & 1) ? r : l, y = (i & 2) ? b : t;
        float u = (x - at.moveX - VIEW_W / 2) / p->cell, v = (y - at.moveY - VIEW_H / 2) / p->cell;
        glTexCoord4f(x, y, 0.5f + (u + 0.5f + p->offX) / p->fumes->w, 0.5f + (v + 0.5f + p->offY) / p->fumes->h);
        glVertex2i(x, y);
    }
    glEnd();
    pglUseProgram(0);
}

static void dots_draw(const OwnPacket *own) {
    const DotPacket *p = (const DotPacket *)own;
    GpuPlace at = gpu_place();
    int i;
    if (at.haveShader) pglUseProgram(0);
    glDisable(GL_TEXTURE_2D);
    blend_for_abe(0, 0);
    glBegin(GL_QUADS);
    for (i = 0; i < p->count; i++) {
        const Dot *d = &p->dots[i];
        float x = d->x + at.moveX, y = d->y + at.moveY;
        glColor3ub(d->r, d->g, d->b);
        glVertex2f(x, y);
        glVertex2f(x + d->size, y);
        glVertex2f(x + d->size, y + d->size);
        glVertex2f(x, y + d->size);
    }
    glEnd();
}

void SetLightField(LightPacket *p) { SetOwn(&p->own, light_draw); }
void SetDots(DotPacket *p) { SetOwn(&p->own, dots_draw); }
void SetHaze(HazePacket *p) { SetOwn(&p->own, haze_draw); }
