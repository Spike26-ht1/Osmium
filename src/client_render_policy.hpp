#pragma once
#include <array>
#include <cmath>
namespace osmium {
inline bool modern_distant(const std::array<float,3>& p,const std::array<float,3>& eye,int radius){
 if(radius!=16&&radius!=25&&radius!=50)return false;
 double q=0;for(unsigned i=0;i<3;++i){if(!std::isfinite(p[i])||!std::isfinite(eye[i])||std::abs(p[i])>31000000.f||std::abs(eye[i])>31000000.f)return false;double d=double(p[i])-eye[i];q+=d*d;}
 return q>double(radius)*radius;
}
// Zero is a native sentinel. Only renderer-facing calls with an independently
// verified option list and supported graphics path may replace it.
constexpr int client_scale(int native,int requested,bool supported){return supported&&(requested==50||requested==75)&&((native>=50&&native<=100)||native==0)? (native==0||native>requested?requested:native):native;}
inline double native_actor_squared(const std::array<float,3>& p,const std::array<float,3>& eye){
 double q=0;for(unsigned i=0;i<3;++i){if(!std::isfinite(p[i])||!std::isfinite(eye[i])||std::abs(p[i])>31000000.f||std::abs(eye[i])>31000000.f)return -1;double d=double(p[i])-eye[i];q+=d*d;}return q;
}
inline bool native_actor_far(double squared,int radius){return (radius==24||radius==48)&&std::isfinite(squared)&&squared>double(radius+4)*(radius+4);}
// This identifies a full-surface color blit from an offscreen FBO. It does
// not assert that the blit is the main scene (other passes may use it).
constexpr bool presentation_transfer(int src,int dst,int w,int h,int sw,int sh){
 if(src<=0||dst!=0||w<=0||h<=0||sw<=0||sh<=0||w>sw||h>sh)return false;
 long long cross=static_cast<long long>(w)*sh-static_cast<long long>(h)*sw;if(cross<0)cross=-cross;
 return cross*100<=static_cast<long long>(h)*sw*3;
}
struct SurfaceSize{int width=0,height=0;};
constexpr SurfaceSize scaled_surface(int w,int h,int percent){
 if((percent!=50&&percent!=75)||w<640||h<480||w>16384||h>16384)return {};
 // Keep an even buffer size for broad GLES/Android compatibility.
 int x=(w*percent/100)&~1,y=(h*percent/100)&~1;
 if(x<320||y<240)return {};
 // Refuse extreme rounding/aspect mismatch rather than stretching content.
 long long d=static_cast<long long>(x)*h-static_cast<long long>(y)*w;if(d<0)d=-d;
 if(d*100>static_cast<long long>(y)*w)return {};
 return {x,y};
}
constexpr bool native_particle_radius(int n){return n==16||n==25||n==50;}
constexpr bool small_passive_actor(int type){return type>=4874&&type<=4877;}
inline bool actor_distance(const std::array<float,3>& position,const std::array<float,3>& camera,const std::array<float,3>& relative,int radius){
 if(radius!=24&&radius!=48)return false;
 double q=0,delta=0;
 for(unsigned i=0;i<3;++i){
  if(!std::isfinite(position[i])||!std::isfinite(camera[i])||!std::isfinite(relative[i])||std::abs(position[i])>31000000.f||std::abs(camera[i])>31000000.f)return false;
  double d=double(position[i])-camera[i];q+=d*d;double err=d-relative[i];delta+=err*err;
 }
 // Packet coordinates must independently agree with world-camera coordinates.
 // Keep a 4-block margin for interpolation and small vanilla model bounds.
 return delta<=4.0&&q>double(radius+4)*(radius+4);
}
// The packet can be relative to the render origin, not the optical camera.
inline unsigned actor_packet_basis(const std::array<float,3>& position,const std::array<float,3>& camera,const std::array<float,3>& origin,const std::array<float,3>& packet,int radius){
 if(radius!=24&&radius!=48)return 0;
 double range=0,ec=0,eo=0,ew=0;
 for(unsigned i=0;i<3;++i){
  if(!std::isfinite(position[i])||!std::isfinite(camera[i])||!std::isfinite(origin[i])||!std::isfinite(packet[i])||std::abs(position[i])>31000000.f||std::abs(camera[i])>31000000.f||std::abs(origin[i])>31000000.f)return 0;
  double d=double(position[i])-camera[i];range+=d*d;
  double c=d-packet[i],o=double(position[i])-origin[i]-packet[i],w=double(position[i])-packet[i];
  ec+=c*c;eo+=o*o;ew+=w*w;
 }
 if(range<=double(radius+4)*(radius+4))return 0;
 return (ec<=4?1u:0u)|(eo<=4?2u:0u)|(ew<=4?4u:0u);
}
constexpr bool quad_omit_eligible(unsigned count,unsigned active,unsigned uv,unsigned failed){return count>=4&&count%4==0&&active==1&&uv==1&&failed==0;}

constexpr bool array_singleton(unsigned mode,int first,int count,int instances){return mode==4&&first>=0&&count>0&&instances==1;}
}
