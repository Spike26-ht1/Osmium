#pragma once
#include "cave_policy.h"
#include <array>
#include <algorithm>
#include <vector>
#include <unordered_map>
namespace osmium::visibility {
using terrain::Pos;
using terrain::CaveSection;
using terrain::Occupancy;
struct Hash {
    size_t operator()(Pos p)const noexcept{
        uint64_t v=uint64_t(uint32_t(p.x))*0x9e3779b185ebca87ULL;
        v^=uint64_t(uint32_t(p.y))*0xc2b2ae3d27d4eb4fULL;
        v^=uint64_t(uint32_t(p.z))*0x165667b19e3779f9ULL;
        return size_t(v^(v>>32));
    }
};
struct Section {
    Pos key{};
    std::array<uint16_t,4096> label{};
    uint16_t components=0;
    bool complete=false;
    static Section from(const CaveSection& s){
        Section out;out.key=s.anchor;
        if(!s.started)return out;
        unsigned open=0;
        for(auto c:s.cells){if(c!=Occupancy::Open&&c!=Occupancy::Solid)return out;open+=c==Occupancy::Open;}
        out.complete=true;
        // Homogeneous sections have an exact closed-form component labeling.
        if(!open)return out;
        if(open==s.cells.size()){out.components=1;out.label.fill(1);return out;}
        std::array<uint16_t,4096> queue{};
        for(unsigned i=0;i<4096;++i){
            if(s.cells[i]!=Occupancy::Open||out.label[i])continue;
            ++out.components;
            unsigned head=0,tail=0;
            auto push=[&](unsigned k){if(s.cells[k]==Occupancy::Open&&!out.label[k]){out.label[k]=out.components;queue[tail++]=uint16_t(k);}};
            push(i);
            while(head<tail){
                auto k=queue[head++];unsigned x=k&15,y=(k>>4)&15,z=k>>8;
                if(x)push(k-1);if(x<15)push(k+1);
                if(y)push(k-16);if(y<15)push(k+16);
                if(z)push(k-256);if(z<15)push(k+256);
            }
        }
        return out;
    }
};
inline Pos adjacent(Pos p,unsigned f){
    if(f==0)--p.x;else if(f==1)++p.x;else if(f==2)--p.y;else if(f==3)++p.y;else if(f==4)--p.z;else ++p.z;
    return p;
}
constexpr unsigned edge(unsigned f,unsigned a,unsigned b){
    switch(f){case 0:return 16*a+256*b;case 1:return 15+16*a+256*b;case 2:return a+256*b;case 3:return a+240+256*b;case 4:return a+16*b;default:return a+16*b+3840;}
}
struct Result{bool cameraKnown=false,cameraOpen=false;unsigned sections=0,components=0,reachable=0,isolated=0,isolatedSections=0,unknownEdges=0,matchedCells=0;};
inline Result evaluate(const std::vector<Section>& sections,Pos camera){
    Result out;
    std::unordered_map<Pos,unsigned,Hash> index;
    index.reserve(sections.size());
    std::vector<unsigned> base;base.reserve(sections.size());unsigned total=0;
    for(unsigned i=0;i<sections.size();++i){
        base.push_back(total);const auto& s=sections[i];
        if(!s.complete||!index.emplace(s.key,i).second)continue;
        total+=s.components;out.sections++;
    }
    out.components=total;
    Pos ck{terrain::section(camera.x),terrain::section(camera.y),terrain::section(camera.z)};
    auto ci=index.find(ck);if(ci==index.end())return out;
    out.cameraKnown=true;auto cl=sections[ci->second].label[terrain::cell_index(camera)];
    if(!cl)return out;
    out.cameraOpen=true;
    std::vector<unsigned> parent(total),rank(total,0);
    for(unsigned i=0;i<total;++i)parent[i]=i;
    auto find=[&](unsigned x){while(parent[x]!=x){parent[x]=parent[parent[x]];x=parent[x];}return x;};
    auto unite=[&](unsigned a,unsigned b){a=find(a);b=find(b);if(a==b)return;if(rank[a]<rank[b])std::swap(a,b);parent[b]=a;if(rank[a]==rank[b])rank[a]++;};
    // A component can touch many unknown boundary cells. Keep one flag
    // per component instead of appending the same node hundreds of times.
    std::vector<uint8_t> exterior(total,0);
    for(auto [key,i]:index){
        const auto& s=sections[i];
        for(unsigned f=0;f<6;++f){
            auto it=index.find(adjacent(key,f));
            if(it!=index.end()&&!(f&1u))continue;
            bool unknown=it==index.end();if(unknown)out.unknownEdges++;
            for(unsigned a=0;a<16;++a)for(unsigned b=0;b<16;++b){
                auto l=s.label[edge(f,a,b)];if(!l)continue;
                unsigned node=base[i]+l-1;
                if(unknown){exterior[node]=1;continue;}
                auto n=it->second;auto other=sections[n].label[edge(f^1u,a,b)];
                if(other){unite(node,base[n]+other-1);out.matchedCells++;}
            }
        }
    }
    std::vector<uint8_t> seen(total,0);
    seen[find(base[ci->second]+cl-1)]=1;
    for(unsigned n=0;n<total;++n)if(exterior[n])seen[find(n)]=1;
    for(unsigned i=0;i<total;++i)if(seen[find(i)])++out.reachable;else ++out.isolated;
    for(auto [key,i]:index){auto n=sections[i].components;if(!n)continue;bool open=false;for(unsigned l=0;l<n;++l)if(seen[find(base[i]+l)]){open=true;break;}if(!open)++out.isolatedSections;}
    return out;
}
}
