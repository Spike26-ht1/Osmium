#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace osmium::terrain {
struct Pos { int32_t x,y,z; bool operator==(const Pos&)const=default; };
constexpr int32_t section(int32_t x){return x/16-(x%16<0);}
constexpr unsigned cell_index(Pos p){return unsigned(p.x&15)+16u*unsigned(p.y&15)+256u*unsigned(p.z&15);}
enum class Occupancy:uint8_t{Unknown,Open,Solid,Conflict};
struct CaveResult{unsigned known=0,solid=0,open=0,reachableOpen=0,sealedOpen=0,conflicts=0;};
struct CaveSection{
    std::array<Occupancy,4096> cells{};
    bool started=false;
    Pos anchor{};
    void observe(Pos p,bool solid){
        Pos key{section(p.x),section(p.y),section(p.z)};
        if(!started){anchor=key;started=true;}
        if(key!=anchor)return;
        auto& c=cells[cell_index(p)];
        auto next=solid?Occupancy::Solid:Occupancy::Open;
        if(c==Occupancy::Unknown)c=next;
        else if(c!=next)c=Occupancy::Conflict;
    }
    CaveResult analyze()const{
        CaveResult r;std::array<bool,4096> visited{};std::array<uint16_t,4096> queue{};
        unsigned head=0,tail=0;
        auto push=[&](unsigned i){if(!visited[i]&&cells[i]!=Occupancy::Solid){visited[i]=true;queue[tail++]=static_cast<uint16_t>(i);}};
        for(unsigned i=0;i<4096;++i){
            unsigned x=i&15,y=(i>>4)&15,z=i>>8;
            auto c=cells[i];r.solid+=c==Occupancy::Solid;r.open+=c==Occupancy::Open;r.conflicts+=c==Occupancy::Conflict;
            if(!x||x==15||!y||y==15||!z||z==15)push(i);
        }
        while(head<tail){
            unsigned i=queue[head++],x=i&15,y=(i>>4)&15,z=i>>8;
            if(x)push(i-1);if(x<15)push(i+1);if(y)push(i-16);if(y<15)push(i+16);if(z)push(i-256);if(z<15)push(i+256);
        }
        for(unsigned i=0;i<4096;++i)if(cells[i]==Occupancy::Open)r.reachableOpen+=visited[i];
        r.known=r.solid+r.open;r.sealedOpen=r.open-r.reachableOpen;return r;
    }
};
struct QueryMemo {
    struct Entry{const void* region=nullptr;Pos p{};bool value=false;unsigned hits=0;};
    std::array<Entry,256> slots{};
    Entry& slot(const void* region,Pos p){
        uint64_t h=reinterpret_cast<uintptr_t>(region)>>3;
        h^=uint64_t(uint32_t(p.x))*0x9E3779B1u;h^=uint64_t(uint32_t(p.y))*0x85EBCA77u;h^=uint64_t(uint32_t(p.z))*0xC2B2AE3Du;
        return slots[(h^(h>>32))&255u];
    }
};
}
