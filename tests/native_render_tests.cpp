#include "renderer/native_render_policy.h"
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
}
