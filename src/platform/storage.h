#pragma once
#include <jni.h>
#include <filesystem>
namespace osmium::android {
void log_open(const std::filesystem::path&) noexcept;
void log_close() noexcept;
void log_info(const char*) noexcept;
void log_warn(const char*) noexcept;
void log_error(const char*) noexcept;
bool open_url(JavaVM*,const char*);
}
