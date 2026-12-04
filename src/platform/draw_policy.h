#pragma once
namespace osmium::live {
// GLES 3.2, section 10.5. Restrict the experiment to positive triangle
// indexed draws with exactly one instance, and standard unsigned index types.
// Do not modify zero/multi-instance draws, offsets, indices, or ordering.
constexpr bool eligible_single_draw(unsigned mode,int count,unsigned type,int instances) noexcept {
    return instances==1&&count>0&&mode==0x0004u&&(type==0x1401u||type==0x1403u||type==0x1405u);
}
}
