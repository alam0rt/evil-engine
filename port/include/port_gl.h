/* =============================================================================
 * port_gl.h  --  OpenGL, found when the program starts
 * =============================================================================
 * Include this instead of SDL_opengl.h. The program is not linked with OpenGL:
 * a system without it could not even start it, and nobody would be told why.
 * port_gl_load() asks SDL for each function, and the gl names below stand for
 * what it found. A gl function that is missing here is an error when linking:
 * add it to a list and to the names.
 * ========================================================================== */
#ifndef PORT_GL_H
#define PORT_GL_H
#define GL_GLEXT_PROTOTYPES 1       /* for the types of the pointers */
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>

/* OpenGL 1.1, and shaders, without which no picture has its colours: the program ends if one is missing. */
#define PORT_GL_NEEDED(X) \
    X(AlphaFunc) X(Begin) X(BindTexture) X(BlendFunc) X(Clear) X(ClearColor) X(Color3ub) X(Color4f) X(Color4ub) X(ColorMask) \
    X(ColorPointer) X(CopyTexSubImage2D) X(DeleteTextures) X(Disable) X(DisableClientState) X(DrawArrays) \
    X(DrawElements) X(Enable) X(EnableClientState) X(End) X(Finish) X(GenTextures) X(GetIntegerv) X(GetString) \
    X(LoadIdentity) X(MatrixMode) X(NormalPointer) X(Ortho) X(PixelStorei) X(PopAttrib) X(PopMatrix) \
    X(PushAttrib) X(PushMatrix) X(ReadBuffer) X(ReadPixels) X(Recti) X(Scalef) X(Scissor) X(TexCoord2d) \
    X(TexCoord2f) X(TexCoord2i) X(TexCoord4f) X(TexCoordPointer) X(TexEnvi) X(TexImage2D) X(TexParameteri) X(TexSubImage2D) \
    X(Translatef) X(Vertex2d) X(Vertex2f) X(Vertex2i) X(VertexPointer) X(Viewport) \
    X(CreateShader) X(ShaderSource) X(CompileShader) X(GetShaderiv) X(GetShaderInfoLog) X(DeleteShader) \
    X(CreateProgram) X(AttachShader) X(LinkProgram) X(GetProgramiv) X(GetProgramInfoLog) X(UseProgram) \
    X(GetUniformLocation) X(Uniform1i) X(Uniform2i)

/* 0 if the driver has none. Whoever calls them asks first. */
#define PORT_GL_OPTIONAL(X) \
    X(Uniform4f) X(Uniform4fv) X(Uniform3fv) X(ActiveTexture) X(BlendEquation) X(BlendColor) X(BlendFuncSeparate) X(GenFramebuffers) X(BindFramebuffer) \
    X(FramebufferTexture2D) X(CheckFramebufferStatus) X(BlitFramebuffer) X(GenQueries) X(BeginQuery) X(EndQuery) X(GetQueryObjectuiv)

#define PORT_GL_POINTER(name) extern __typeof__(gl##name) *pgl##name;
PORT_GL_NEEDED(PORT_GL_POINTER)
PORT_GL_OPTIONAL(PORT_GL_POINTER)
#undef PORT_GL_POINTER

/* Once there is a context. Not 0: something is missing, and the player was told (port_fail with this text). */
int port_gl_load(const char *plain);
/* From the text of both shaders; 0 = it cannot be used, and the log says why (spec/gpu_gl.c). */
GLuint gpu_program(const char *vertex, const char *fragment);
void port_gl_none(void);                    /* instead: no picture at all */

#define glAlphaFunc              pglAlphaFunc
#define glBegin                  pglBegin
#define glBindTexture            pglBindTexture
#define glBlendFunc              pglBlendFunc
#define glClear                  pglClear
#define glClearColor             pglClearColor
#define glColorMask              pglColorMask
#define glColor3ub               pglColor3ub
#define glColor4f                pglColor4f
#define glColor4ub               pglColor4ub
#define glColorPointer           pglColorPointer
#define glCopyTexSubImage2D      pglCopyTexSubImage2D
#define glDeleteTextures         pglDeleteTextures
#define glDisable                pglDisable
#define glDisableClientState     pglDisableClientState
#define glDrawArrays             pglDrawArrays
#define glDrawElements           pglDrawElements
#define glEnable                 pglEnable
#define glEnableClientState      pglEnableClientState
#define glEnd                    pglEnd
#define glFinish                 pglFinish
#define glGenTextures            pglGenTextures
#define glGetIntegerv            pglGetIntegerv
#define glGetString              pglGetString
#define glLoadIdentity           pglLoadIdentity
#define glMatrixMode             pglMatrixMode
#define glNormalPointer          pglNormalPointer
#define glOrtho                  pglOrtho
#define glPixelStorei            pglPixelStorei
#define glPopAttrib              pglPopAttrib
#define glPopMatrix              pglPopMatrix
#define glPushAttrib             pglPushAttrib
#define glPushMatrix             pglPushMatrix
#define glReadBuffer             pglReadBuffer
#define glReadPixels             pglReadPixels
#define glRecti                  pglRecti
#define glScalef                 pglScalef
#define glScissor                pglScissor
#define glTexCoord2d             pglTexCoord2d
#define glTexCoord2f             pglTexCoord2f
#define glTexCoord2i             pglTexCoord2i
#define glTexCoord4f             pglTexCoord4f
#define glTexCoordPointer        pglTexCoordPointer
#define glTexEnvi                pglTexEnvi
#define glTexImage2D             pglTexImage2D
#define glTexParameteri          pglTexParameteri
#define glTexSubImage2D          pglTexSubImage2D
#define glTranslatef             pglTranslatef
#define glVertex2d               pglVertex2d
#define glVertex2f               pglVertex2f
#define glVertex2i               pglVertex2i
#define glVertexPointer          pglVertexPointer
#define glViewport               pglViewport
#define glCreateShader           pglCreateShader
#define glShaderSource           pglShaderSource
#define glCompileShader          pglCompileShader
#define glGetShaderiv            pglGetShaderiv
#define glGetShaderInfoLog       pglGetShaderInfoLog
#define glDeleteShader           pglDeleteShader
#define glCreateProgram          pglCreateProgram
#define glAttachShader           pglAttachShader
#define glLinkProgram            pglLinkProgram
#define glGetProgramiv           pglGetProgramiv
#define glGetProgramInfoLog      pglGetProgramInfoLog
#define glUseProgram             pglUseProgram
#define glGetUniformLocation     pglGetUniformLocation
#define glUniform1i              pglUniform1i
#define glUniform2i              pglUniform2i
#define glUniform4f              pglUniform4f
#define glUniform4fv             pglUniform4fv
#define glUniform3fv             pglUniform3fv
#define glActiveTexture          pglActiveTexture
#define glBlendEquation          pglBlendEquation
#define glBlendColor             pglBlendColor
#define glBlendFuncSeparate      pglBlendFuncSeparate
#define glGenFramebuffers        pglGenFramebuffers
#define glBindFramebuffer        pglBindFramebuffer
#define glFramebufferTexture2D   pglFramebufferTexture2D
#define glCheckFramebufferStatus pglCheckFramebufferStatus
#define glBlitFramebuffer        pglBlitFramebuffer
#endif
