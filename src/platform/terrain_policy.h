#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
namespace osmium::terrain {
// Caller supplies aligned executable byte ranges and ARM64 word patterns.
// -1 is a wildcard; all other entries are unsigned byte literals.
struct Match { std::size_t count=0,offset=0; };
inline Match find_matches(std::span<const uint8_t> bytes,std::span<const int> pattern) noexcept {
    Match result;
    if(pattern.empty()||pattern.size()>bytes.size())return result;
    std::size_t anchor=0;
    while(anchor<pattern.size()&&pattern[anchor]<0)++anchor;
    if(anchor==pattern.size())return result;
    for(std::size_t at=0;at<=bytes.size()-pattern.size();at+=4){
        if(bytes[at+anchor]!=pattern[anchor])continue;
        bool ok=true;
        for(std::size_t i=0;i<pattern.size();++i)if(pattern[i]>=0&&bytes[at+i]!=pattern[i]){ok=false;break;}
        if(ok){if(!result.count)result.offset=at;if(++result.count==2)break;}
    }
    return result;
}
constexpr bool effective_transparency(bool nativeTransparent,bool exportBuild,bool live,bool requested,bool validObjects) noexcept {
    return nativeTransparent&&!(live&&requested&&validObjects&&!exportBuild);
}
}
