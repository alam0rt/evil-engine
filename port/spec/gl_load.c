/* gl_load.c -- finds the functions of OpenGL (port_gl.h). */
#include "port_gl.h"

#if defined(PORT_HAVE_SDL2)
#include <stdio.h>
#include "port_runtime.h"

#define POINTER(name) __typeof__(pgl##name) pgl##name;
PORT_GL_NEEDED(POINTER)
PORT_GL_OPTIONAL(POINTER)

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
#endif
