#pragma once
#include "osmium/api.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <cstdint>
#include <string>
namespace osmium::renderer::live {
using Draw=void(*)(GLenum,GLsizei,GLenum,const void*);
// Explicit visual experiment, never enabled by performance presets.
// Returns true only when the original callback was issued under our shader.
// Native VBO/EBO and textures remain borrowed for the duration of that call.
OSMIUM_API void set_enabled(bool);
OSMIUM_API bool enabled();
OSMIUM_API void set_budget(unsigned);
OSMIUM_API unsigned budget();
OSMIUM_API void boundary(EGLContext,bool eligible);
OSMIUM_API bool replace(Draw,GLenum,GLsizei,GLenum,const void*);
OSMIUM_API std::string report();
}
