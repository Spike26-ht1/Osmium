#pragma once
#include <string>
namespace osmium::terrain {
using Hook=int(*)(void*,void*,void**,int);
void install(Hook,const std::string& buildId);
void enable();
void disable();
bool available();
void set_fast_leaves(bool);
bool fast_leaves();
std::string diagnostics();
}
