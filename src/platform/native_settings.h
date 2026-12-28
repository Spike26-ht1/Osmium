#pragma once
#include <jni.h>
#include <filesystem>
#include <string>
namespace osmium::android {
std::filesystem::path game_options(JavaVM*);
bool read_options(const std::filesystem::path&,std::string&);
bool commit_options(const std::filesystem::path&,const std::string&,const std::string&);
}