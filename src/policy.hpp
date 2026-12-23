#pragma once
#include <istream>
#include <string>
#include <charconv>
#include <algorithm>
#include <array>
#include <cstddef>
#include "render_scale.hpp"
namespace osmium {
struct Config { int render_profile=0; int vsync=-1; int anisotropy=0; bool lighter_min_filter=false; bool diagnostics=false; bool fps=false; int corner=0; bool pt=false; int fps_cap=0; bool detailed_hud=false; int pause_cap=0; bool frame_stats=false; int ui_scale=100; bool pacing=false; int native_distance=0; int native_msaa=0; int native_leaves=-1; bool cave_render_occlusion=false; bool hud_performance=false; bool chunk_culler=false; int particle_percent=0; bool buffer_reuse=false; unsigned live_mask=0; int upscale_percent=0; int entity_radius=0; unsigned native_hook_backend=0; bool beacon_culling=false; int block_radius=0; bool entity_shadows=true; bool entity_occlusion=true; int beacon_radius=0; bool fast_leaves=false; bool chunk_mesh=false; };
inline Config read_config(std::istream& in) {
 Config c; std::string s; bool unified=false,beacon_distance=false;
 while(std::getline(in,s)) { if(!s.empty()&&s.back()=='\r') s.pop_back(); auto p=s.find('='); if(p==std::string::npos) continue; auto k=s.substr(0,p), v=s.substr(p+1); int n=0; auto r=std::from_chars(v.data(),v.data()+v.size(),n); if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()) continue;
 if(k=="render_profile")c.render_profile=n;
 else if(k=="vsync"&&n>=-1&&n<=1)c.vsync=n;
 else if(k=="anisotropy"&&(n==0||n==1||n==2||n==4||n==8||n==16))c.anisotropy=n;
 else if(k=="lighter_min_filter"&&(n==0||n==1))c.lighter_min_filter=n;
 else if(k=="diagnostics"&&(n==0||n==1))c.diagnostics=n;
 else if(k=="fps"&&(n==0||n==1))c.fps=n;
 else if(k=="corner"&&n>=0&&n<=3)c.corner=n;
 else if(k=="pt"&&(n==0||n==1))c.pt=n;
 else if(k=="fps_cap"&&(n==0||n==30||n==45||n==60||n==90||n==120))c.fps_cap=n;
 else if(k=="detailed_hud"&&(n==0||n==1))c.detailed_hud=n;
 else if(k=="pause_cap"&&(n==0||n==15||n==30||n==45))c.pause_cap=n;
 else if(k=="frame_stats"&&(n==0||n==1))c.frame_stats=n;
 else if(k=="ui_scale"&&(n==85||n==100||n==115||n==130))c.ui_scale=n;
 else if(k=="pacing"&&(n==0||n==1))c.pacing=n;
 else if(k=="native_distance"&&(n==0||n==5||n==6||n==8||n==10||n==12))c.native_distance=n;
 else if(k=="native_msaa"&&(n==0||n==1||n==2||n==4))c.native_msaa=n;
 else if(k=="native_leaves"&&n>=-1&&n<=1)c.native_leaves=n;
 else if(k=="hud_performance"&&(n==0||n==1))c.hud_performance=n;
 else if(k=="cave_render_occlusion"&&(n==0||n==1))c.cave_render_occlusion=n;
 else if(k=="chunk_culler"&&(n==0||n==1))c.chunk_culler=n;
 else if(k=="particle_distance_blocks"&&(n==0||n==16||n==25||n==50))c.particle_percent=n;
 else if(k=="buffer_reuse"&&(n==0||n==1))c.buffer_reuse=n;
 else if(k=="live_mask"&&n>=0&&n<=255)c.live_mask=static_cast<unsigned>(n);
 else if((k=="render_scale_percent"||k=="surface_scale_corrected_percent")&&(n==0||render_scale_reduced(n)))c.upscale_percent=n;
 else if(k=="entity_view_distance"&&(n==0||n==24||n==48)){c.entity_radius=c.block_radius=n;unified=true;}
 else if(k=="beacon_radius"&&(n==0||n==16||n==32||n==48)){c.beacon_radius=n;beacon_distance=true;}
 else if(k=="fast_leaves"&&(n==0||n==1))c.fast_leaves=n;
 else if(k=="chunk_mesh"&&(n==0||n==1))c.chunk_mesh=n;
 else if(!unified&&k=="block_radius"&&(n==0||n==24||n==48))c.block_radius=n;
 else if(k=="entity_occlusion"&&(n==0||n==1))c.entity_occlusion=n;
 else if(k=="entity_shadows"&&(n==0||n==1))c.entity_shadows=n;
 else if(!unified&&k=="entity_radius"&&(n==0||n==24||n==48))c.entity_radius=n;
 else if(k=="beacon_culling"&&(n==0||n==1))c.beacon_culling=n;
 else if(k=="native_hook_backend"&&n>=0&&n<=2)c.native_hook_backend=static_cast<unsigned>(n);
 } if(!beacon_distance)c.beacon_radius=c.beacon_culling?16:0; c.beacon_culling=c.beacon_radius!=0; return c;
}
inline void guard_experimental_config(Config& c){
 // Experimental features are not part of the 1.1 release profile.
 c.hud_performance=false;
 c.chunk_mesh=false;
 if(c.render_profile==267105||c.render_profile==267104||c.render_profile==267103){if(c.entity_radius!=c.block_radius)c.entity_radius=c.block_radius=0;return;}
 c.entity_radius=0;c.block_radius=0;c.entity_shadows=true;c.entity_occlusion=true;c.fast_leaves=c.chunk_mesh=false;
 if(c.render_profile==267102)return;
 c.upscale_percent=0;
 c.beacon_radius=0;c.beacon_culling=c.chunk_culler=false;
}
// Fixed cadence, compensate small scheduler overshoots and rebase after larger misses.
inline long long pacing_delay_ns(long long now,long long deadline,long long period){
 if(period<=0||deadline<=0||now>=deadline)return 0;
 return std::min(period,deadline-now);
}
inline long long next_pacing_deadline_ns(long long previous_deadline,long long actual,long long period){
 if(period<=0)return actual;
 if(previous_deadline<=0||actual<previous_deadline||actual-previous_deadline>period/4)return actual+period;
 return previous_deadline+period;
}
inline int effective_cap(int global,int pause,bool paused){return !paused||pause<=0?global:global>0?std::min(global,pause):pause;}
// One clock per presentation surface. Drop stale deadlines after a pause transition.
struct FramePacer {
 long long deadline=0,period=0;
 bool paused=false;
 long long delay(long long now,int cap,bool pause){
  const long long next=cap>0?1000000000LL/cap:0;
  if(next!=period||paused!=pause||!next)deadline=0;
  paused=pause;
  period=next;
  return pacing_delay_ns(now,deadline,period);
 }
 void commit(long long actual){
  deadline=period?next_pacing_deadline_ns(deadline,actual,period):0;
 }
};
struct FrameWindow {
 std::array<double,240> data{}; std::size_t count=0,next=0;
 void add(double ms){if(ms<=0)return;data[next]=ms;next=(next+1)%data.size();count=std::min(count+1,data.size());}
 void clear(){count=next=0;}
 double percentile(unsigned pct)const{if(!count)return 0;auto copy=data;std::sort(copy.begin(),copy.begin()+count);auto i=(count*std::min(pct,100u)+99)/100;return copy[i?i-1:0];}
};
inline long long cap_delay_ns(int cap,long long elapsed){if(cap<=0||elapsed<0)return 0;return std::max(0LL,1000000000LL/cap-elapsed);}
inline int swap_interval(int requested,int setting,int lo,int hi) {return setting<0||lo>hi?requested:std::clamp(setting,lo,hi);}
template<class T> T texture_value(unsigned pname,T value,const Config& c) {
 if(pname==0x84FE && c.anisotropy>0 && value>=T(1)) return std::min(value,T(c.anisotropy));
 if(pname==0x2801 && c.lighter_min_filter && value==T(0x2703)) return T(0x2701);
 return value;
}
}
