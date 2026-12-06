#pragma once
#include "mesh.h"
#include <memory>
namespace osmium::renderer {
// Lossless compact queued snapshot. Retain all bytes of voxel attributes,
// including reserved bytes; never merge lighting/material variants.
struct PackedSnapshot {
    struct Run{uint16_t count;OsmiumVoxelV1 cell;};
    Key key{};uint64_t world=0,gen=0,material=0;uint32_t layers=0;
    std::vector<Run> runs;
    std::unique_ptr<std::array<OsmiumVoxelV1,OSMIUM_VOXEL_COUNT>> raw;
    std::vector<OsmiumFaceDetailV1> details;
    size_t bytes()const{return sizeof(*this)+runs.capacity()*sizeof(Run)+(raw?sizeof(*raw):0)+details.capacity()*sizeof(OsmiumFaceDetailV1);}
    bool packed()const{return !raw;}
    void copy_cells(const OsmiumVoxelV1* src){
        // Cap RLE work and memory: irregular terrain falls back to exact raw
        // data. Uniform air/stone sections compress especially well.
        constexpr unsigned maxRuns=512;
        runs.reserve(64);
        for(unsigned at=0;at<OSMIUM_VOXEL_COUNT;){
            unsigned end=at+1;while(end<OSMIUM_VOXEL_COUNT&&!std::memcmp(src+at,src+end,sizeof(*src)))++end;
            if(runs.size()==maxRuns){
                raw=std::make_unique<std::array<OsmiumVoxelV1,OSMIUM_VOXEL_COUNT>>();
                std::copy_n(src,OSMIUM_VOXEL_COUNT,raw->begin());std::vector<Run>().swap(runs);return;
            }
            runs.push_back({uint16_t(end-at),src[at]});at=end;
        }
        runs.shrink_to_fit();
    }
    std::unique_ptr<Snapshot> unpack(){
        auto out=std::make_unique<Snapshot>();out->key=key;out->world=world;out->gen=gen;out->material=material;out->layers=layers;
        if(raw)out->cells=*raw;else{
            unsigned pos=0;for(auto& run:runs){if(!run.count||run.count>OSMIUM_VOXEL_COUNT-pos)return nullptr;std::fill_n(out->cells.begin()+pos,run.count,run.cell);pos+=run.count;}
            if(pos!=OSMIUM_VOXEL_COUNT)return nullptr;
        }
        out->details=std::move(details);return out;
    }
};
}
