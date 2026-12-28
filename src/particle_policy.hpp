#pragma once
#include <cstdint>
namespace osmium {
constexpr bool particle_reduce(std::uintptr_t key,int percent) noexcept {
 if(!key||(percent!=25&&percent!=50))return false;
 uint64_t v=key;v^=v>>30;v*=0xbf58476d1ce4e5b9ULL;v^=v>>27;v*=0x94d049bb133111ebULL;v^=v>>31;
 return (v%4)<(percent==25?1u:2u);
}
constexpr int particle_sequence(int expected,int call) noexcept {
 return call==0?1:(call==expected&&expected>=1&&expected<=3?expected+1:0);
}
}
