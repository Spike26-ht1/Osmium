#include "renderer/native_render_policy.h"
#include "renderer/native_mesh_decode.h"
#include <iostream>
using namespace osmium::renderer::native;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
int main(){
    OsmiumNativeRenderFrameV1 f{};f.struct_size=sizeof(f);f.abi=1;f.world_generation=1;f.count=2;f.camera_confirmed=1;
    const float vp[]={1,0,0,0,0,1,0,0,0,0,-1,-1,0,0,-.2f,0};
    const float eye[]={1,2,3};
    std::copy_n(vp,16,f.view_projection);std::copy_n(eye,3,f.eye);
    for(unsigned i=0;i<2;++i){auto& d=f.draws[i];d.flags=15;d.program=1;d.framebuffer=1;d.instances=1;
        std::copy_n(vp,16,d.view_projection);std::copy_n(eye,3,d.eye);
        d.model[0]=d.model[5]=d.model[10]=d.model[15]=1;d.model[12]=16*i-1.f;d.model[13]=-2;d.model[14]=-3;
        CHECK(grid(d.eye,d.model,d.section_origin));}
    CHECK(pair(f.draws[0],f.draws[1]));
    int32_t origin[]={16,0,0};float out[16];CHECK(osmium_renderer_relative_matrix(&f,origin,out));CHECK(out[12]==15&&out[13]==-2&&out[15]==3);
    f.draws[1].framebuffer=2;CHECK(!osmium_renderer_relative_matrix(&f,origin,out));f.draws[1].framebuffer=1;
    f.draws[1].section_origin[0]=0;CHECK(!pair(f.draws[0],f.draws[1]));
    f.draws[1].model[12]=1.25f;CHECK(!grid(f.draws[1].eye,f.draws[1].model,f.draws[1].section_origin));
    f.camera_confirmed=0;CHECK(!osmium_renderer_relative_matrix(&f,origin,out));
    struct Vertex{float p[3];uint8_t color[4];uint16_t uv[2],light[2];};
    Vertex vertices[3]={{{1,2,3},{255,128,0,255},{32767,65535},{0,0xf2}},{{4,5,6},{255,255,255,255},{0,32768},{0,0}},{{7,8,9},{0,255,0,255},{100,200},{0,0x1f}}};
    uint16_t indices[]={2,0,1};
    OsmiumNativeDrawV1 d{};d.flags=OSMIUM_DRAW_MATERIAL;d.instances=1;d.index_count=3;d.index_buffer=1;d.index_type=0x1403;
    d.attributes[0]={0,3,0x1406,0,sizeof(Vertex),0,0,2,offsetof(Vertex,p)};
    d.attributes[1]={1,4,0x1401,1,sizeof(Vertex),0,0,2,offsetof(Vertex,color)};
    d.attributes[2]={2,2,0x1403,1,sizeof(Vertex),0,0,2,offsetof(Vertex,uv)};
    d.attributes[3]={3,2,0x1403,1,sizeof(Vertex),0,0,2,offsetof(Vertex,light)};
    Bytes b[]={{1,0,{reinterpret_cast<uint8_t*>(indices),sizeof(indices)}},{2,0,{reinterpret_cast<uint8_t*>(vertices),sizeof(vertices)}}};
    OsmiumNativeMeshSampleV1 sample{};CHECK(decode_prefix(d,b,sample)&&sample.count==3&&sample.vertices[0].source_index==2&&sample.vertices[1].position[1]==2);
    CHECK(sample.vertices[1].packed_uv[1]==65535&&sample.vertices[1].atlas_uv[1]>0.999f&&sample.vertices[1].light_uv[0]==1&&sample.vertices[1].light_uv[1]>0.13f);
    indices[0]=4;CHECK(!decode_prefix(d,b,sample));indices[0]=2;d.attributes[2].normalized=0;CHECK(!decode_prefix(d,b,sample));
}
