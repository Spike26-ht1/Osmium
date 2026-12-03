#pragma once
#include <filesystem>
#include <string>
#include <stdint.h>
namespace osmium::android {
bool install_menu(const std::string&,const std::filesystem::path&,uint32_t);
void disable_menu();
}
