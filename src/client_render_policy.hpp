#pragma once
#include <array>
#include <cstdint>
#include <cmath>
#include "render_scale.hpp"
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
 if(!render_scale_reduced(percent)||w<640||h<480||w>16384||h>16384)return {};
 // Keep an even buffer size for broad GLES/Android compatibility.
 int x=(w*percent/100)&~1,y=(h*percent/100)&~1;
 if(x<320||y<240)return {};
 // Refuse extreme rounding/aspect mismatch rather than stretching content.
 long long d=static_cast<long long>(x)*h-static_cast<long long>(y)*w;if(d<0)d=-d;
 if(d*100>static_cast<long long>(y)*w)return {};
 return {x,y};
}
struct SurfaceRect{int x=0,y=0,w=0,h=0;};
constexpr bool rect_inside(SurfaceRect r,SurfaceSize s){
 return s.width>0&&s.height>0&&r.x>=0&&r.y>=0&&r.w>=0&&r.h>=0&&static_cast<long long>(r.x)+r.w<=s.width&&static_cast<long long>(r.y)+r.h<=s.height;
}
constexpr bool whole_rect(SurfaceRect r,SurfaceSize s){return r.x==0&&r.y==0&&r.w==s.width&&r.h==s.height;}
constexpr int scaled_edge(int x,int from,int to){return static_cast<int>((static_cast<long long>(x)*to+from/2)/from);}
constexpr SurfaceRect scale_rect(SurfaceRect r,SurfaceSize native,SurfaceSize physical){
 if(!rect_inside(r,native)||physical.width<=0||physical.height<=0)return r;
 int x=scaled_edge(r.x,native.width,physical.width),y=scaled_edge(r.y,native.height,physical.height);
 return {x,y,scaled_edge(r.x+r.w,native.width,physical.width)-x,scaled_edge(r.y+r.h,native.height,physical.height)-y};
}
constexpr uint64_t pack_surface(SurfaceSize n,SurfaceSize a){
 if(n.width<=0||n.height<=0||a.width<=0||a.height<=0||n.width>16384||n.height>16384||a.width>n.width||a.height>n.height||(a.width==n.width&&a.height==n.height))return 0;
 return (uint64_t(n.width)<<48)|(uint64_t(n.height)<<32)|(uint64_t(a.width)<<16)|uint64_t(a.height);
}
constexpr SurfaceSize native_size(uint64_t p){return {int((p>>48)&65535),int((p>>32)&65535)};}
constexpr SurfaceSize physical_size(uint64_t p){return {int((p>>16)&65535),int(p&65535)};}
inline bool beacon_outside(const std::array<int,3>& block,const std::array<float,3>& eye,int radius=16){
 if(radius!=16&&radius!=32&&radius!=48)return false;
 for(unsigned i=0;i<3;++i)if(!std::isfinite(eye[i])||std::abs(eye[i])>31000000.0||std::abs(double(block[i]))>31000000.0)return false;
 // Horizontal radius of 16 blocks, using the center of the beam. Height
 // does not affect visibility of a tall beacon.
 double x=double(block[0])+0.5-eye[0],z=double(block[2])+0.5-eye[2];return x*x+z*z>double(radius)*radius;
}
// Explicit known common passive, hostile and dropped-item types, not all actors.
// The supplied Android SDK's mob filter uses category mask 2; the exact
// game binary independently confirms the field and mask predicate.
// A separate positive player exclusion is mandatory at the native bridge.
constexpr bool distance_mob_category(uint32_t categories){return (categories&2u)!=0;}
constexpr bool distance_test_actor(int t){return (t>=4874&&t<=4877)||t==4882||t==33043||t==199456||t==2849||t==1116962||t==264995||t==64;}
// Actor render packet is a translation in world, camera or render-origin
// coordinates. Require independent agreement before using a different
// native camera context. Never use a stale snapshot to discard a pass.
inline unsigned world_packet_basis(const std::array<float,3>& actor,const std::array<float,3>& eye,const std::array<float,3>& origin,const std::array<float,3>& packet){
 if(native_actor_squared(actor,eye)<0||native_actor_squared(origin,origin)<0||native_actor_squared(packet,packet)<0)return 0;
 double e=0,o=0,w=0;
 for(unsigned i=0;i<3;++i){
  double a=double(actor[i])-packet[i];
  double ce=a-eye[i],co=a-origin[i];e+=ce*ce;o+=co*co;w+=a*a;
 }
 return (e<=4?1u:0u)|(o<=4?2u:0u)|(w<=4?4u:0u);
}
// A look-target match alone does not establish a world or camera basis.
constexpr bool independent_camera_basis(unsigned basis){return (basis&5u)!=0;}
// The camera setter and render worker may run on different threads or
// use different camera objects. A relative packet independently identifies
// the world eye. A world-space packet alone cannot identify that eye.
inline unsigned actor_camera_evidence(const std::array<float,3>& pos,const std::array<float,3>& packet,
 const std::array<float,3>& live_eye,const std::array<float,3>& world_eye,const std::array<float,3>& target){
 const double same=native_actor_squared(live_eye,world_eye);
 if(same<0)return 0;
 const unsigned basis=world_packet_basis(pos,world_eye,target,packet);
 if(same<=1.0&&independent_camera_basis(basis))return 1;
 if(basis&1u)return 2;
 return 0;
}
// A native world camera is independently identified by matching the live
// camera accessor with a fresh world-render snapshot. Translation fields
// may legitimately be zero when transforms were already applied.
inline bool direct_world_eye_matches(const std::array<float,3>& live_eye,const std::array<float,3>& world_eye){
 const double q=native_actor_squared(live_eye,world_eye);
 return q>=0&&q<=0.0625;
}
constexpr bool camera_sample_fresh(uint64_t epoch,uint64_t sample_epoch,int64_t age_ms){
 return epoch==sample_epoch&&age_ms>=0&&age_ms<=200;
}

// Independent selectors have no outer camera. Require two recent,
// consistent native world samples. Never use a previous world or radius.
inline bool selector_view_pair(const std::array<float,3>& a,const std::array<float,3>& b,
 uint64_t epoch,uint64_t ea,uint64_t eb,int64_t age_a,int64_t age_b){
 return epoch!=0&&epoch==ea&&epoch==eb&&age_a>=0&&age_a<=100&&age_b>=0&&age_b<=100&&direct_world_eye_matches(a,b);
}
inline bool exact_distance_limit(double squared,int radius){
 return (radius==24||radius==48)&&std::isfinite(squared)&&squared>double(radius)*radius;
}
// Use collision bounds as a conservative distance broad phase. The box
// is not a proven render AABB: pad it and preserve unknown/large objects.
inline double bounded_actor_squared(const std::array<float,6>& box,const std::array<float,3>& position,const std::array<float,3>& eye){
 if(native_actor_squared(position,eye)<0)return -1;
 double d=0;
 for(unsigned i=0;i<3;++i){
  double lo=box[i],hi=box[i+3],p=position[i],e=eye[i];
  if(!std::isfinite(lo)||!std::isfinite(hi)||std::abs(lo)>31000000.0||std::abs(hi)>31000000.0||hi<=lo||hi-lo>16.0||p<lo-2.0||p>hi+2.0)return -1;
  lo-=0.5;hi+=0.5;double q=e<lo?lo-e:e>hi?e-hi:0;d+=q*q;
 }
 return d;
}
constexpr bool same_rect(SurfaceRect a,SurfaceRect b){return a.x==b.x&&a.y==b.y&&a.w==b.w&&a.h==b.h;}
constexpr bool native_particle_radius(int n){return n==16||n==25||n==50;}
constexpr bool small_passive_actor(int type){return type>=4874&&type<=4877;}
constexpr bool batch_distance_type(int type,bool player,bool category){
 return !player&&type!=319&&(category||distance_test_actor(type)||(type>256&&(unsigned(type)&256u)!=0));
}
constexpr bool dispatch_passive_fallback(int type,bool player,bool mob){
 return !player&&!mob&&small_passive_actor(type);
}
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
