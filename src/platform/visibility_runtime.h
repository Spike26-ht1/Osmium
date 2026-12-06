#pragma once
#include "visibility_graph.h"
#include <string>
namespace osmium::visibility {
using Ticket=uint64_t;
void reset();
Ticket begin_build(terrain::Pos,uint64_t,bool);
void publish(Ticket,const terrain::CaveSection&,uint64_t);
void abandon(Ticket,uint64_t);
void set_enabled(bool);
void tick();
std::string diagnostics();
std::string debug_line();
}
