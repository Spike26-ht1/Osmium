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
void observe_surface(int,int);
void logical_ui_size(int,int,int&,int&);
std::string surface_summary();
int scale_effective_value();
bool scale_pending();
void configure_backend(unsigned);
void set_client_world(bool);
void set_entity_radius(int);
bool entity_available();
std::string culler_metrics();
}
