#pragma once
#include <EGL/egl.h>
#include <string>
#include <cstdint>
namespace osmium::uiopt {
using Hook=int(*)(void*,void*,void**,int);
void install(Hook);
void frame(EGLContext,bool menuCandidate,bool world,bool overlay);
void set_enabled(bool);
void set_hud(bool);
uint64_t hud_skips();
uint64_t hud_mismatches();
void suspend_overlay();
bool available();
void disable();
std::string diagnostics();
}
