#pragma once
#include <EGL/egl.h>
#include <string>
#include <cstdint>
#include "phase_policy.h"
namespace osmium::uiopt {
using Hook=int(*)(void*,void*,void**,int);
void install(Hook);
void frame(EGLContext,bool menuCandidate,bool world,bool overlay);
void set_enabled(bool);
void set_hud(bool);
uint64_t hud_skips();
uint64_t hud_mismatches();
void suspend_overlay();
bool enter_scene(osmium::phase::Scene,EGLContext);
void leave_scene(osmium::phase::Scene);
bool available();
void disable();
std::string diagnostics();
}
