#pragma once
#include <string>
#include <pl/legacy/LegacyHook.h>
namespace osmium::phase {
using Hook=decltype(&pl_hook);
void install_culler(Hook);
void enable_culler(bool);
bool culler_available();
void set_particle_level(int);
bool particles_available();
void set_scale(int);
bool scale_available();
std::string culler_metrics();
}
