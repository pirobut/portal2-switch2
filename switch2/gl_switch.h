// Host OpenGL on Switch 2: OunceVK (Mesa zink on NVK, desktop GL 4.6
// compatibility profile) behind EGL, which SDL2 uses for its GL contexts.
// Included by runtime/host_gl.h in place of OpenGL.framework / gl4es.
#pragma once
#define GL_GLEXT_PROTOTYPES 1   // the bridges call GL 1.5+ entry points directly
#include <EGL/egl.h>
#include <GL/gl.h>
#include <GL/glext.h>

// CGL stand-ins for gl.c: the current context, and its share group.
// shortcut: one share group for the whole process (togl's contexts are
// created shared); give each unshared context its own group if one appears.
typedef void *CGLContextObj;
typedef void *CGLShareGroupObj;
static inline CGLContextObj CGLGetCurrentContext(void) { return (CGLContextObj)eglGetCurrentContext(); }
static inline CGLShareGroupObj CGLGetShareGroup(CGLContextObj context) { return context ? (void *)1 : NULL; }

// GL entry points: OunceVK's static exports first (build/switch2/gen/gl_symbols.c,
// switch2/gen_gl_symbols.sh), eglGetProcAddress for the extensions it lacks:
// eglGetProcAddress alone returned NULL for glGetError on the console.
void *rt_switch_gl_static(const char *name);
static inline void *rt_host_gl_open(void) { return (void *)1; }
static inline void *rt_host_gl_symbol(void *library, const char *name) {
    (void)library;
    void *fn = rt_switch_gl_static(name);
    return fn ? fn : (void *)eglGetProcAddress(name);
}

// EXT_timer_query name used by sdl_video.c (P2_GPU_TIMING); core since GL 3.3
// but not among libouncevk-gl's static exports.
static inline void rt_switch_glGetQueryObjectui64v(GLuint id, GLenum pname, GLuint64 *params) {
    static PFNGLGETQUERYOBJECTUI64VPROC fn;
    if (!fn) fn = (PFNGLGETQUERYOBJECTUI64VPROC)eglGetProcAddress("glGetQueryObjectui64v");
    fn(id, pname, params);
}
#define glGetQueryObjectui64vEXT rt_switch_glGetQueryObjectui64v
