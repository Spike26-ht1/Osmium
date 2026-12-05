#pragma once
#include "phase_policy.h"
#include <cstdint>
#include <string>
namespace osmium::phase {
using Hook=int(*)(void*,void*,void**,int);
struct Camera {std::array<float,3> eye{};uint64_t generation=0;bool valid=false;};
void install(Hook,const std::string&);
void enable();
void disable();
unsigned scene_mask();
Scene scene();
Camera camera();
std::string diagnostics();
}
