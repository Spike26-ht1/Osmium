#include "osmium/api.h"
#ifdef __ANDROID__
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#endif
int osmium_probe_gles() {
#ifdef __ANDROID__
    if (eglGetCurrentContext()==EGL_NO_CONTEXT || eglQueryAPI()!=EGL_OPENGL_ES_API) return 0;
    return glGetString(GL_VERSION)!=nullptr;
#else
    return 0;
#endif
}
