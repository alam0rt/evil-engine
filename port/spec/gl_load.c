/* gl_load.c -- finds the functions of OpenGL (port_gl.h). */
#include "port_gl.h"

#include <stdint.h>
#include <stdio.h>
#include "port_runtime.h"

#define POINTER(name) __typeof__(pgl##name) pgl##name;
PORT_GL_NEEDED(POINTER)
PORT_GL_OPTIONAL(POINTER)

/* No picture at all, for what needs none: every call does nothing and answers 0. Any arguments may be left on
 * the stack or in registers with the calling conventions of the systems that this runs on. */
static intptr_t nothing(void) { return 0; }
void port_gl_none(void) {
#define NONE(name) pgl##name = (__typeof__(pgl##name))(void *)nothing;
    PORT_GL_NEEDED(NONE)
    PORT_GL_OPTIONAL(NONE)
}

int port_gl_load(const char *plain) {
    char missing[512];
    int length = 0;
    missing[0] = 0;
#define FIND(name) pgl##name = (__typeof__(pgl##name))SDL_GL_GetProcAddress("gl" #name);
#define NEED(name) FIND(name) \
    if (!pgl##name && length < (int)sizeof missing) \
        length += snprintf(missing + length, sizeof missing - length, " gl" #name);
    PORT_GL_NEEDED(NEED)
    PORT_GL_OPTIONAL(FIND)
    if (!length) return 0;
    port_fail(plain, "The OpenGL driver lacks what the game needs:%s", missing);
    return -1;
}
