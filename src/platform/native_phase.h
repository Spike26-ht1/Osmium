#pragma once
#include "phase_policy.h"
#include <cstdint>
#include <string>
#include <filesystem>
namespace osmium::phase {
using Hook=int(*)(void*,void*,void**,int);
struct Camera {std::array<float,3> eye{};uint64_t generation=0;bool valid=false;};
void install(Hook,const std::string&);
void enable();
void disable();
unsigned scene_mask();
Scene scene();
Camera camera();
void configure_native_options(const std::filesystem::path& root);
bool request_native_options(bool leaves,bool cave);
bool native_leaves_available();
bool native_cave_available();
bool native_leaves_requested();
bool native_cave_requested();
std::string native_options_summary();
std::string diagnostics();
}
