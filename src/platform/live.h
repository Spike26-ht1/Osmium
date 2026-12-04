#pragma once
#include <EGL/egl.h>
#include <string>
#include <filesystem>
namespace osmium::live {
using Hook=int(*)(void*,void*,void**,int);
void install(Hook);
void enable();
void disable();
void configure_path(const std::filesystem::path&);
void persist_settings();
void frame(EGLDisplay,EGLSurface,int,int);
std::string diagnostics();
}
