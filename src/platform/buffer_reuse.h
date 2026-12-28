#pragma once
#include <EGL/egl.h>
#include <pl/legacy/LegacyHook.h>
#include <string>
namespace osmium::buffers {
void install(decltype(&pl_hook),void*);
void set_enabled(bool);
bool available();
void frame(EGLContext,bool);
void suspend();
std::string metrics();
}
