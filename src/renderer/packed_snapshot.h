#pragma once
#include "mesh.h"
#include <memory>
namespace osmium::renderer {
// Exact palette for queued voxel snapshots; per-corner detail is separate.
// 8-bit indices, at most 256 unique byte-exact entries, otherwise raw.
struct PackedSnapshot {
    Key key{};uint64_t world=0,gen=0,material=0;uint32_t layers=0;
    std::vector<OsmiumVoxelV1> palette;
    std::vector<uint8_t> cells;
    std::unique_ptr<std::array<OsmiumVoxelV1,OSMIUM_VOXEL_COUNT>> raw;
    std::vector<OsmiumFaceDetailV1> details;
    size_t bytes()const{return sizeof(*this)+palette.capacity()*sizeof(OsmiumVoxelV1)+cells.capacity()+(raw?sizeof(*raw):0)+details.capacity()*sizeof(OsmiumFaceDetailV1);}
    bool packed()const{return !raw;}
    static uint64_t hash(const OsmiumVoxelV1& v){
        uint64_t h=14695981039346656037ull;
        auto* p=reinterpret_cast<const unsigned char*>(&v);
        for(size_t i=0;i<sizeof(v);++i)h=(h^p[i])*1099511628211ull;
        return h;
    }
    void copy_cells(const OsmiumVoxelV1* src){
        raw.reset();palette.clear();cells.clear();palette.reserve(16);cells.resize(OSMIUM_VOXEL_COUNT);
        std::array<int16_t,512> table;table.fill(-1);
        for(unsigned i=0;i<OSMIUM_VOXEL_COUNT;++i){
            if(i&&!std::memcmp(src+i,src+i-1,sizeof(*src))){cells[i]=cells[i-1];continue;}
            unsigned at=unsigned(hash(src[i])&511u);
            while(table[at]>=0&&std::memcmp(&palette[unsigned(table[at])],src+i,sizeof(*src)))at=(at+1)&511u;
            if(table[at]<0){
                if(palette.size()==256){
                    raw=std::make_unique<std::array<OsmiumVoxelV1,OSMIUM_VOXEL_COUNT>>();
                    std::memcpy(raw->data(),src,sizeof(*raw));std::vector<OsmiumVoxelV1>().swap(palette);std::vector<uint8_t>().swap(cells);return;
                }
                table[at]=int16_t(palette.size());palette.push_back(src[i]);
            }
            cells[i]=uint8_t(table[at]);
        }
        palette.shrink_to_fit();
    }
    std::unique_ptr<Snapshot> unpack(){
        auto out=std::make_unique<Snapshot>();out->key=key;out->world=world;out->gen=gen;out->material=material;out->layers=layers;
        if(raw)std::memcpy(out->cells.data(),raw->data(),sizeof(*raw));
        else{
            if(cells.size()!=OSMIUM_VOXEL_COUNT||palette.empty()||palette.size()>256)return nullptr;
            for(unsigned i=0;i<cells.size();++i){if(cells[i]>=palette.size())return nullptr;out->cells[i]=palette[cells[i]];}
        }
        out->details=std::move(details);return out;
    }
};
}
