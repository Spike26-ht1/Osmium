#pragma once
#include <jni.h>
#include <filesystem>
namespace osmium::android {
std::filesystem::path media_root(JavaVM*,const std::filesystem::path& modRoot);
void log_line(const std::filesystem::path&,const char*);
bool open_url(JavaVM*,const char*);
}
