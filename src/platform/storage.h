#pragma once
#include <jni.h>
#include <filesystem>
namespace osmium::android {
std::filesystem::path media_root(JavaVM*,const std::filesystem::path& modRoot);
void log_open(const std::filesystem::path&) noexcept;
void log_close() noexcept;
void log_info(const char*) noexcept;
void log_warn(const char*) noexcept;
void log_error(const char*) noexcept;
void log_line(const std::filesystem::path&,const char*);
bool open_url(JavaVM*,const char*);
}
