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
void overlay_apply(int vsync,int anisotropy,bool lighter,bool diagnostics);

unsigned overlay_hook_mask();
std::string overlay_metrics();
