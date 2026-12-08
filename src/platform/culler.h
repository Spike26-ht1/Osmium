#pragma once
#include <string>
namespace osmium::phase {
using Hook=int(*)(void*,void*,void**,int);
void install_culler(Hook);
void enable_culler(bool);
bool culler_available();
std::string culler_metrics();
}
