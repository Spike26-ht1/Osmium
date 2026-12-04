#pragma once
#include <array>
#include <cstdint>
namespace osmium::mesh {
// Independent CPU face-visibility planner. A snapshot is a 16^3 section
// plus a one-cell halo on all sides. It is NOT a native Minecraft layout.
// Only use when a provider has verified full-cube geometry and occlusion.
enum class Cell : uint8_t { Unknown, Air, FullOpaque, FullLeaf, Other };
constexpr int side=16,haloSide=18;
using Snapshot=std::array<Cell,haloSide*haloSide*haloSide>;
using Masks=std::array<uint8_t,side*side*side>;
constexpr unsigned at(int x,int y,int z){return unsigned((z*haloSide+y)*haloSide+x);}
constexpr unsigned interior(int x,int y,int z){return unsigned((z*side+y)*side+x);}
struct FacePlan { Masks masks{};uint32_t candidates=0,hidden=0; };
// Leaves-to-leaves removal is a visual tradeoff, never implicit.
inline FacePlan plan(const Snapshot& cells,bool cullLeafNeighbors=false){
    FacePlan out;
    constexpr int delta[6][3]={{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
    for(int z=0;z<side;++z)for(int y=0;y<side;++y)for(int x=0;x<side;++x){
        auto c=cells[at(x+1,y+1,z+1)];
        if(c==Cell::Air)continue;
        uint8_t mask=63;
        if(c==Cell::FullOpaque||c==Cell::FullLeaf){
            out.candidates+=6;
            for(unsigned f=0;f<6;++f){
                auto n=cells[at(x+1+delta[f][0],y+1+delta[f][1],z+1+delta[f][2])];
                if(n==Cell::FullOpaque||(cullLeafNeighbors&&c==Cell::FullLeaf&&n==Cell::FullLeaf)){
                    mask&=static_cast<uint8_t>(~(1u<<f));++out.hidden;
                }
            }
        }
        // Unknown and partial shapes always keep all candidate directions;
        // consumer must forward vanilla rather than emit a new cube for them.
        out.masks[interior(x,y,z)]=mask;
    }
    return out;
}
}
