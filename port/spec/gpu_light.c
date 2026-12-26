/* gpu_light.c -- light that is laid over the picture, and grains (surface.h). */
#include "gpu_parts.h"
#include "view.h"

#if defined(PORT_HAVE_SDL2)
enum { ADDED = 1 << 5, PER_PIXEL = 2 };

static void sheet(const GpuPlace *at, const LightPacket *p) {
    int i;
    glBegin(GL_TRIANGLE_STRIP);
    for (i = 0; i < 4; i++) {
        int x = (i & 1) ? VIEW_W + at->marginX : -at->marginX;
        int y = (i & 2) ? VIEW_H + at->marginY : -at->marginY;
        if (p) {
            float u = (x - VIEW_W / 2) / p->cell, v = (y - VIEW_H / 2) / p->cell;
            glTexCoord4f(x + p->x, y + p->y, 0.5f + (u + 0.5f + p->offX) / p->flow->w, 0.5f + (v + 0.5f + p->offY) / p->flow->h);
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
#else
void SetLightField(LightPacket *p) { SetOwn(&p->own, NULL); }
void SetDots(DotPacket *p) { SetOwn(&p->own, NULL); }
#endif
