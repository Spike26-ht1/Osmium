#pragma once
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <string>
#include <memory>
#include <cstdint>
#include <vector>
namespace osmium::rendercapture {
void request();
void cancel();
void tick();
struct Preview {uint64_t serial=0,world=0;uint32_t width=0,height=0;std::vector<uint8_t> rgba;};
std::shared_ptr<const Preview> preview();
void boundary(EGLContext,bool world,unsigned routeMask);
void draw(unsigned route,GLenum mode,GLsizei count,GLenum type,const void* offset,GLsizei instances);
std::string summary();
std::string diagnostics();
}
