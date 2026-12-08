#pragma once
#include <EGL/egl.h>
#include <pl/legacy/LegacyHook.h>
#include <string>
namespace osmium::live8 {
void install(decltype(&pl_hook),void*);
void set_mask(unsigned);
unsigned mask();
unsigned available();
void suspend();
void frame(EGLContext,bool);
std::string metrics();
}
