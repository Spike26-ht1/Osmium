#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <string>
namespace osmium::rendercapture {
void request();
void cancel();
void tick();
void boundary(EGLContext,bool world,unsigned routeMask);
void draw(unsigned route,GLenum mode,GLsizei count,GLenum type,const void* offset,GLsizei instances);
std::string summary();
std::string diagnostics();
}
