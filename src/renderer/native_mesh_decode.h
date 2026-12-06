#pragma once
#include "native_render_policy.h"
#include <cstddef>
#include <cstring>
#include <limits>
#include <span>
#include <vector>
#include <unordered_map>
namespace osmium::renderer::native {
struct Bytes {uint32_t id;uint64_t start;std::span<const uint8_t> data;};
inline const uint8_t* range(std::span<const Bytes> buffers,uint32_t id,uint64_t off,size_t n){
    for(auto& b:buffers)if(b.id==id&&off>=b.start&&off-b.start<=b.data.size()&&n<=b.data.size()-size_t(off-b.start))return b.data.data()+size_t(off-b.start);
    return nullptr;
}
template<class T>T scalar(const uint8_t* p){T out;std::memcpy(&out,p,sizeof(T));return out;}
inline unsigned width(int type){
    switch(type){case 0x1400:case 0x1401:return 1;case 0x1402:case 0x1403:case 0x140b:return 2;case 0x1406:return 4;default:return 0;}
}
inline bool component(const uint8_t* p,int type,bool norm,float& f){
    switch(type){
        case 0x1400:{auto x=scalar<int8_t>(p);f=norm?std::max(-1.f,float(x)/127):float(x);break;}
        case 0x1401:f=norm?float(*p)/255:float(*p);break;
        case 0x1402:{auto x=scalar<int16_t>(p);f=norm?std::max(-1.f,float(x)/32767):float(x);break;}
        case 0x1403:{auto x=scalar<uint16_t>(p);f=norm?float(x)/65535:float(x);break;}
        case 0x1406:if(norm)return false;f=scalar<float>(p);break;
        case 0x140b:{if(norm)return false;auto x=scalar<uint16_t>(p);unsigned e=(x>>10)&31,m=x&1023;if(e==31)return false;f=e?std::ldexp(float(1024+m),int(e)-25):std::ldexp(float(m),-24);if(x&32768)f=-f;break;}
        default:return false;
    }
    return std::isfinite(f);
}
inline const uint8_t* vertex(std::span<const Bytes> b,const OsmiumNativeAttributeV1& a,uint32_t index){
    unsigned w=width(a.type);if(!w||a.components<1||a.components>4||a.integer||a.divisor||a.stride<0)return nullptr;
    size_t n=w*unsigned(a.components),stride=a.stride?unsigned(a.stride):n;
    if(index>(UINT64_MAX-a.offset)/stride)return nullptr;
    return range(b,a.buffer,a.offset+uint64_t(index)*stride,n);
}
inline float atlas(uint16_t raw){return float(raw&32767)/32767.5f+((raw&32768)?1.f:-1.f)/32768.f;}
inline bool decode_prefix(const OsmiumNativeDrawV1& d,std::span<const Bytes> b,OsmiumNativeMeshSampleV1& out){
    const auto& pos=d.attributes[0];const auto& color=d.attributes[1];const auto& uv=d.attributes[2];const auto& lm=d.attributes[3];
    if(!(d.flags&OSMIUM_DRAW_MATERIAL)||d.instances!=1||d.index_count<3||d.index_count%3||pos.components<3||color.components!=4||
       uv.type!=0x1403||lm.type!=0x1403||uv.components<2||lm.components<2||!uv.normalized||!lm.normalized)return false;
    unsigned iw=d.index_type==0x1401?1:d.index_type==0x1403?2:d.index_type==0x1405?4:0;
    unsigned n=std::min(d.index_count,unsigned(OSMIUM_NATIVE_SAMPLE_VERTICES));if(!iw||d.index_offset%iw)return false;
    auto* indices=range(b,d.index_buffer,d.index_offset,n*iw);if(!indices)return false;
    OsmiumNativeMeshSampleV1 result{};result.struct_size=sizeof(result);result.abi=1;result.count=n;result.draw=d;
    for(unsigned i=0;i<n;++i){
        uint32_t ix=iw==1?indices[i]:iw==2?scalar<uint16_t>(indices+i*2):scalar<uint32_t>(indices+i*4);
        if(ix==(iw==1?255u:iw==2?65535u:UINT32_MAX))return false;
        auto* p=vertex(b,pos,ix);auto* c=vertex(b,color,ix);auto* u=vertex(b,uv,ix);auto* l=vertex(b,lm,ix);if(!p||!c||!u||!l)return false;
        auto& v=result.vertices[i];v.source_index=ix;
        for(unsigned k=0;k<3;++k)if(!component(p+k*width(pos.type),pos.type,pos.normalized,v.position[k])||std::abs(v.position[k])>31000000)return false;
        for(unsigned k=0;k<4;++k)if(!component(c+k*width(color.type),color.type,color.normalized,v.color[k])||v.color[k]<0||v.color[k]>1)return false;
        for(unsigned k=0;k<2;++k){v.packed_uv[k]=scalar<uint16_t>(u+k*2);v.packed_light[k]=scalar<uint16_t>(l+k*2);v.atlas_uv[k]=atlas(v.packed_uv[k]);}
        // Raw Bedrock light levels, not Java center remapping.
        v.light_uv[0]=float((v.packed_light[1]>>4)&15)/15.f;v.light_uv[1]=float(v.packed_light[1]&15)/15.f;
    }
    out=result;return true;
}

struct TextureImage {
    uint32_t source=0,width=0,height=0,format=0;
    int32_t minFilter=0,magFilter=0,wrapS=0,wrapT=0;
    std::vector<uint8_t> rgba;
};
struct FullDraw {
    OsmiumNativeDrawV1 draw{};
    uint64_t serial=0,world=0;
    std::vector<OsmiumNativeVertexSampleV1> vertices;
    std::vector<uint32_t> indices;
    std::array<TextureImage,2> textures;
};
inline bool decode_full(const OsmiumNativeDrawV1& d,std::span<const Bytes> b,FullDraw& out){
    constexpr unsigned maxIndices=98304,maxVertices=32768;
    if(d.index_count<3||d.index_count%3||d.index_count>maxIndices||d.instances!=1)return false;
    unsigned iw=d.index_type==0x1401?1:d.index_type==0x1403?2:d.index_type==0x1405?4:0;
    if(!iw||d.index_offset%iw)return false;
    auto* raw=range(b,d.index_buffer,d.index_offset,size_t(d.index_count)*iw);if(!raw)return false;
    FullDraw result;result.draw=d;result.indices.reserve(d.index_count);
    std::unordered_map<uint32_t,uint32_t> remap;remap.reserve(std::min(maxVertices,d.index_count));
    // Decode contiguous small ranges through the already exercised decoder.
    // Keep the original triangle order, deduplicate only by source index.
    for(unsigned at=0;at<d.index_count;){
        auto part=d;part.index_count=std::min(unsigned(OSMIUM_NATIVE_SAMPLE_VERTICES),d.index_count-at);
        if(uint64_t(at)*iw>UINT64_MAX-d.index_offset)return false;
        part.index_offset=d.index_offset+uint64_t(at)*iw;
        OsmiumNativeMeshSampleV1 decoded{};if(!decode_prefix(part,b,decoded))return false;
        for(unsigned j=0;j<decoded.count;++j){
            auto& v=decoded.vertices[j];auto i=remap.find(v.source_index);
            if(i==remap.end()){
                if(result.vertices.size()>=maxVertices)return false;
                auto id=uint32_t(result.vertices.size());remap.emplace(v.source_index,id);
                result.vertices.push_back(v);result.indices.push_back(id);
            }else result.indices.push_back(i->second);
        }
        at+=decoded.count;
    }
    out=std::move(result);return true;
}
}
