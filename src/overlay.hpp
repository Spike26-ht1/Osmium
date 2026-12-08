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
bool overlay_apply(int vsync,int anisotropy,bool lighter,bool diagnostics,bool fps,int corner,bool pt,int cap,bool detailed);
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
