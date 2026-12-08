#pragma once
#include <EGL/egl.h>
#include <filesystem>
void overlay_install(void* runtime,const std::filesystem::path& root);
void overlay_frame(EGLDisplay d,EGLSurface s);
void overlay_enable(bool enabled);
void overlay_rate(double rate);
int overlay_vsync();
int overlay_anisotropy();
bool overlay_lighter();
bool overlay_diagnostics();
bool overlay_apply(int vsync,int anisotropy,bool lighter,bool diagnostics,bool fps,int corner,bool pt,int cap,bool detailed,int pause,bool stats,int scale,bool paced,int distance,int msaa,int leaves,bool culler,int particle,bool reuse,unsigned live_mask);
unsigned overlay_live_mask();
unsigned overlay_live_available();
bool overlay_world();
bool overlay_buffer_reuse();
bool overlay_buffer_available();
bool overlay_particles_available();
bool overlay_chunk_culler();
bool overlay_culler_available();
int overlay_particle_percent();
bool overlay_pacing();
int overlay_native_distance();
int overlay_native_msaa();
int overlay_native_leaves();
unsigned overlay_native_mask();
bool overlay_paused();
int overlay_pause_cap();
bool overlay_frame_stats();
int overlay_ui_scale();
int overlay_active_cap();
unsigned long long overlay_frame_samples();
double overlay_p50();
double overlay_p95();
double overlay_p99();
int overlay_cap();
bool overlay_detailed();
long long overlay_rss();
long long overlay_threads();
int overlay_effective_interval();
void overlay_hud_draw();
bool overlay_refresh();
bool overlay_fps();
int overlay_corner();
bool overlay_pt();

unsigned overlay_hook_mask();
std::string overlay_metrics();
