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
bool query_available();
bool hud_available();
void set_options(bool cache,bool cave,bool debug,bool hud);
void set_hud_screen(bool);
void set_profiling(bool);
std::string debug_summary();
std::string diagnostics();
}
