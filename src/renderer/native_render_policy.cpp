#include "native_render_policy.h"
extern "C" int osmium_renderer_relative_matrix(const OsmiumNativeRenderFrameV1* f,const int32_t* origin,float* out){
    using namespace osmium::renderer::native;
    if(!f||!origin||!out||f->struct_size!=sizeof(*f)||f->abi!=OSMIUM_NATIVE_RENDER_ABI||
       !f->world_generation||!f->camera_confirmed||!perspective(f->view_projection)||!finite(f->eye,3)||f->count>OSMIUM_NATIVE_RENDER_MAX_DRAWS)return 0;
    bool confirmed=false;for(unsigned i=0;i<f->count;++i)for(unsigned j=0;j<i;++j)
        if(pair(f->draws[i],f->draws[j])&&equal(f->eye,f->draws[i].eye,3,0.001f)&&equal(f->view_projection,f->draws[i].view_projection,16,1e-5f))confirmed=true;
    if(!confirmed)return 0;
    float t[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for(unsigned i=0;i<3;++i){double d=double(origin[i])-f->eye[i];if(std::abs(d)>32768)return 0;t[12+i]=float(d);}
    float result[16];multiply(f->view_projection,t,result);if(!finite(result,16))return 0;std::copy_n(result,16,out);return 1;
}
