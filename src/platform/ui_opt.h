#pragma once
#include <EGL/egl.h>
#include <string>
namespace osmium::uiopt {
using Hook=int(*)(void*,void*,void**,int);
void install(Hook);
void frame(EGLContext,bool menuCandidate,bool overlay);
void set_enabled(bool);
void suspend_overlay();
bool available();
void disable();
std::string diagnostics();
}
