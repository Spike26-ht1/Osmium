#pragma once
#include "osmium/native_render.h"
#include <array>
#include <cmath>
#include <algorithm>
namespace osmium::renderer::native {
inline bool finite(const float* p,unsigned n){for(unsigned i=0;i<n;++i)if(!std::isfinite(p[i]))return false;return true;}
inline bool perspective(const float* a){
    if(!finite(a,16))return false;
    double w=double(a[3])*a[3]+double(a[7])*a[7]+double(a[11])*a[11];
    return w>0.25&&w<4&&std::abs(a[15])<0.002;
}
inline void multiply(const float* a,const float* b,float* out){
    float result[16]{};for(unsigned col=0;col<4;++col)for(unsigned row=0;row<4;++row)
        for(unsigned k=0;k<4;++k)result[col*4+row]+=a[k*4+row]*b[col*4+k];
    std::copy_n(result,16,out);
}
inline bool grid(const float* eye,const float* model,int32_t* out){
    if(!finite(eye,3)||!finite(model,16))return false;
    for(unsigned i=0;i<12;++i)if(std::abs(model[i]-(i%5==0?1.f:0.f))>1e-5f)return false;
    if(std::abs(model[15]-1)>1e-5f)return false;
    for(unsigned i=0;i<3;++i){
        double a=double(eye[i])+model[12+i],b=std::round(a/16)*16;
        if(std::abs(b)>30000000||std::abs(a-b)>0.125)return false;
        out[i]=int32_t(b);
    }
    return true;
}
inline bool equal(const float* a,const float* b,unsigned n,float tol){for(unsigned i=0;i<n;++i)if(std::abs(a[i]-b[i])>tol)return false;return true;}
// Same frame, same framebuffer, same world and matrix, two independent
// grid-aligned models. Reject orthographic/depth-only and unknown variants.
// This establishes a camera-relative transform candidate, not final pass ownership.
inline bool pair(const OsmiumNativeDrawV1& a,const OsmiumNativeDrawV1& b){
    constexpr unsigned needed=OSMIUM_DRAW_MATERIAL|OSMIUM_DRAW_VP|OSMIUM_DRAW_MODEL|OSMIUM_DRAW_GRID;
    int32_t ag[3]{},bg[3]{};
    if(!grid(a.eye,a.model,ag)||!grid(b.eye,b.model,bg)||!std::equal(ag,ag+3,a.section_origin)||!std::equal(bg,bg+3,b.section_origin))return false;
    return (a.flags&needed)==needed&&(b.flags&needed)==needed&&a.framebuffer==b.framebuffer&&
        a.program==b.program&&a.instances==1&&b.instances==1&&perspective(a.view_projection)&&perspective(b.view_projection)&&
        finite(a.eye,3)&&finite(b.eye,3)&&equal(a.eye,b.eye,3,0.001f)&&equal(a.view_projection,b.view_projection,16,1e-5f)&&
        !std::equal(a.section_origin,a.section_origin+3,b.section_origin);
}
}
