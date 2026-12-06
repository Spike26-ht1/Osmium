#pragma once
#include "osmium/renderer.h"
#include <array>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cmath>
namespace osmium::renderer {
struct Key{int32_t dimension=0;std::array<int32_t,3> origin{};bool operator==(const Key&)const=default;};
struct Snapshot{Key key{};uint64_t world=0,gen=0,material=0;uint32_t layers=0;std::array<OsmiumVoxelV1,OSMIUM_VOXEL_COUNT> cells{};std::vector<OsmiumFaceDetailV1> details;};
struct Mesh{
    Key key{};uint64_t world=0,gen=0,material=0;
    uint32_t status=OSMIUM_MESH_FALLBACK,opaque=0,cutout=0,visible=0,hidden=0,quads=0;
    bool haloComplete=true;
    std::vector<OsmiumVertexV1> vertices;std::vector<uint32_t> indices;
};
static_assert(sizeof(OsmiumVertexV1)==12);
inline bool origin_valid(const int32_t* p){if(!p)return false;for(int i=0;i<3;++i)if(p[i]%16||p[i]<-30000000||p[i]>30000000)return false;return true;}
inline const OsmiumVoxelV1& cell(const Snapshot& s,std::array<int,3> p){return s.cells[(p[0]+1)+18*(p[1]+1)+324*(p[2]+1)];}
inline bool supported(uint8_t k){return k==OSMIUM_AIR||k==OSMIUM_OPAQUE_CUBE||k==OSMIUM_CUTOUT_CUBE;}
inline bool same_face(const OsmiumFaceV1& a,const OsmiumFaceV1& b){return a.layer==b.layer&&a.flags==b.flags&&std::memcmp(a.rgba,b.rgba,4)==0;}
inline bool valid_face(const OsmiumFaceV1& f,uint32_t layers){return f.layer<layers&&!(f.flags&~OSMIUM_FACE_REPEAT)&&!f.reserved&&f.rgba[3]==255;}
inline const OsmiumFaceDetailV1* detail(const Snapshot& s,const std::array<int,3>& p,unsigned f){
    return s.details.empty()?nullptr:&s.details[(p[0]+16*p[1]+256*p[2])*6+f];
}
inline bool uniform(const OsmiumFaceDetailV1* a){
    if(!a)return true;
    for(unsigned i=1;i<4;++i)if(std::memcmp(a->rgba[0],a->rgba[i],4))return false;
    return true;
}
inline bool valid_detail(const OsmiumFaceDetailV1& a){
    if(a.uv_transform>7||a.diagonal>1||a.reserved[0]||a.reserved[1])return false;
    for(auto& c:a.rgba)if(c[3]!=255)return false;
    return true;
}
inline bool same_detail(const OsmiumFaceDetailV1* a,const OsmiumFaceDetailV1* b){
    return (!a||!b)?a==b:(a->uv_transform==b->uv_transform&&a->diagonal==b->diagonal&&!std::memcmp(a->rgba,b->rgba,16));
}
inline void emit(Mesh& m,const OsmiumFaceV1& f,unsigned direction,int plane,int u,int v,int w,int h,const OsmiumFaceDetailV1* a=nullptr){
    unsigned d=direction/2,du=(d+1)%3,dv=(d+2)%3;uint32_t base=uint32_t(m.vertices.size());
    constexpr int offsets[4][2]={{0,0},{1,0},{1,1},{0,1}};
    for(unsigned i=0;i<4;++i){auto& q=offsets[i];std::array<int,3> p{};p[d]=plane;p[du]=u+q[0]*w;p[dv]=v+q[1]*h;
        int tu=q[0]*w,tv=q[1]*h,tw=w,th=h;
        if(a){if(a->uv_transform&4)tu=tw-tu;for(unsigned j=0;j<(a->uv_transform&3);++j){int old=tu;tu=th-tv;tv=old;std::swap(tw,th);}}
        OsmiumVertexV1 vert{uint8_t(p[0]),uint8_t(p[1]),uint8_t(p[2]),uint8_t(tu),uint8_t(tv),uint8_t(direction),f.layer,{}};
        std::memcpy(vert.rgba,a?a->rgba[i]:f.rgba,4);m.vertices.push_back(vert);}
    constexpr uint32_t pos[]={0,1,2,0,2,3},neg[]={0,2,1,0,3,2};
    constexpr uint32_t altPos[]={0,1,3,1,2,3},altNeg[]={0,3,1,1,3,2};
    auto* ix=a&&a->diagonal?(direction&1?altPos:altNeg):(direction&1?pos:neg);for(unsigned i=0;i<6;++i)m.indices.push_back(base+ix[i]);++m.quads;
}
inline Mesh build(const Snapshot& s){
    Mesh m;m.key=s.key;m.world=s.world;m.gen=s.gen;m.material=s.material;
    if(!s.layers||s.layers>65536||(!s.details.empty()&&s.details.size()!=4096*6))return m;
    for(int z=0;z<16;++z)for(int y=0;y<16;++y)for(int x=0;x<16;++x){
        auto& c=cell(s,{x,y,z});if(!supported(c.kind))return m;
        if(c.kind!=OSMIUM_AIR)for(unsigned f=0;f<6;++f){auto* a=detail(s,{x,y,z},f);if(!valid_face(c.face[f],s.layers)||(a&&!valid_detail(*a)))return m;}
    }
    m.status=OSMIUM_MESH_OK;
    for(int z=-1;z<=16;++z)for(int y=-1;y<=16;++y)for(int x=-1;x<=16;++x){if(x>=0&&x<16&&y>=0&&y<16&&z>=0&&z<16)continue;if(!supported(cell(s,{x,y,z}).kind))m.haloComplete=false;}
    // Binary row occupancy masks followed by compatible rectangle merging.
    for(uint8_t pass:{uint8_t(OSMIUM_OPAQUE_CUBE),uint8_t(OSMIUM_CUTOUT_CUBE)})for(unsigned f=0;f<6;++f){
        unsigned d=f/2,du=(d+1)%3,dv=(d+2)%3;
        for(int slice=0;slice<16;++slice){
            std::array<uint16_t,16> masks{};std::array<const OsmiumFaceV1*,256> keys{};std::array<const OsmiumFaceDetailV1*,256> attributes{};
            for(int v=0;v<16;++v)for(int u=0;u<16;++u){
                std::array<int,3> p{};p[d]=slice;p[du]=u;p[dv]=v;
                auto& c=cell(s,p);if(c.kind!=pass)continue;
                auto* a=detail(s,p,f);p[d]+=(f&1)?1:-1;auto n=cell(s,p).kind;
                if(!supported(n))m.haloComplete=false;
                // Only certified fully opaque cubes may hide a neighbor face.
                if(n==OSMIUM_OPAQUE_CUBE){++m.hidden;continue;}
                ++m.visible;masks[v]|=uint16_t(1u<<u);keys[u+16*v]=&c.face[f];attributes[u+16*v]=a;
            }
            for(int v=0;v<16;++v)while(masks[v]){
                int u=0;while(!(masks[v]&(1u<<u)))++u;
                auto& k=*keys[u+16*v];auto* a=attributes[u+16*v];int w=1,h=1;
                auto matches=[&](int x,int y){return (masks[y]&(1u<<x))&&same_face(k,*keys[x+16*y])&&same_detail(a,attributes[x+16*y]);};
                if((k.flags&OSMIUM_FACE_REPEAT)&&uniform(a)){
                    while(u+w<16&&matches(u+w,v))++w;
                    while(v+h<16){bool ok=true;for(int x=0;x<w;++x)if(!matches(u+x,v+h)){ok=false;break;}if(!ok)break;++h;}
                }
                uint16_t bits=uint16_t(((1u<<w)-1u)<<u);for(int y=0;y<h;++y)masks[v+y]&=uint16_t(~bits);
                emit(m,k,f,slice+int(f&1),u,v,w,h,a);
            }
        }
        if(pass==OSMIUM_OPAQUE_CUBE)m.opaque=uint32_t(m.indices.size());else m.cutout=uint32_t(m.indices.size())-m.opaque;
    }
    return m;
}
inline bool visible(const Key& key,const float* planes,const float* camera,float distance,bool special){
    if(special)return true;
    if(camera&&std::isfinite(distance)&&distance>0){
        double d2=0;bool valid=true;for(unsigned i=0;i<3;++i){if(!std::isfinite(camera[i])){valid=false;break;}
            double x=camera[i],lo=key.origin[i],hi=lo+16,d=x<lo?lo-x:x>hi?x-hi:0;d2+=d*d;}
        if(valid&&d2>double(distance)*distance)return false;
    }
    if(!planes)return true;
    for(int i=0;i<24;++i)if(!std::isfinite(planes[i]))return true;
    for(int j=0;j<6;++j){auto* p=planes+4*j;double q=p[3];for(int i=0;i<3;++i)q+=double(p[i])*(double(key.origin[i])+(p[i]>=0?16:0));if(q<0)return false;}
    return true;
}
inline void fill_cube(OsmiumVoxelV1& c,uint8_t kind,uint16_t layer,uint8_t red,uint8_t green,uint8_t blue,bool repeat=true){
    c={};c.kind=kind;for(auto& f:c.face){f.layer=layer;f.flags=repeat?OSMIUM_FACE_REPEAT:0;f.rgba[0]=red;f.rgba[1]=green;f.rgba[2]=blue;f.rgba[3]=255;}
}
}
