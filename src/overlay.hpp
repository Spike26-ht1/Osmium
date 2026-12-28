#pragma once
#include <EGL/egl.h>
#include <filesystem>
#include <cstdint>
void overlay_install(void* runtime,const std::filesystem::path& root);
void overlay_frame(EGLDisplay d,EGLSurface s);
void overlay_enable(bool enabled);
void overlay_rate(double rate);
bool overlay_open_url(const char* url);
int overlay_vsync();
int overlay_anisotropy();
bool overlay_lighter();
bool overlay_diagnostics();
bool overlay_apply(int vsync,int anisotropy,bool lighter,bool diagnostics,bool fps,int corner,bool pt,int cap,bool detailed,int pause,bool stats,int scale,bool paced,int distance,int msaa,int leaves,bool culler,int particle,bool reuse,unsigned live_mask,int upscale,int entity,int beacon,bool shadows,bool occlusion,bool leaves_fast,bool mesh,bool hud_perf);
int overlay_block_radius();
bool overlay_entity_shadows();
bool overlay_entity_occlusion();
int overlay_beacon_radius();
bool overlay_fast_leaves();
bool overlay_chunk_mesh();
bool overlay_hud_performance();
bool overlay_beacon_available();
int overlay_entity_radius();
bool overlay_entity_available();
int overlay_upscale_percent();
int overlay_scale_effective();
bool overlay_scale_pending();
std::string overlay_resolution_summary();
bool overlay_upscale_available();
unsigned overlay_live_mask();
unsigned overlay_live_available();
bool overlay_world();
uint64_t overlay_f1_toggles();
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

// Queue fixed, validated settings events for application on the overlay frame thread.
void overlay_queue_native_option(unsigned option, int value) noexcept;
