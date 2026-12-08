#pragma once
#include <istream>
#include <string>
#include <charconv>
#include <algorithm>
namespace osmium {
struct Config { int vsync=-1; int anisotropy=0; bool lighter_min_filter=false; bool diagnostics=true; bool fps=false; int corner=0; bool pt=false; int fps_cap=0; bool detailed_hud=false; };
inline Config read_config(std::istream& in) {
 Config c; std::string s;
 while(std::getline(in,s)) { if(!s.empty()&&s.back()=='\r') s.pop_back(); auto p=s.find('='); if(p==std::string::npos) continue; auto k=s.substr(0,p), v=s.substr(p+1); int n=0; auto r=std::from_chars(v.data(),v.data()+v.size(),n); if(r.ec!=std::errc{}||r.ptr!=v.data()+v.size()) continue;
 if(k=="vsync"&&n>=-1&&n<=1)c.vsync=n;
 else if(k=="anisotropy"&&(n==0||n==1||n==2||n==4||n==8||n==16))c.anisotropy=n;
 else if(k=="lighter_min_filter"&&(n==0||n==1))c.lighter_min_filter=n;
 else if(k=="diagnostics"&&(n==0||n==1))c.diagnostics=n;
 else if(k=="fps"&&(n==0||n==1))c.fps=n;
 else if(k=="corner"&&n>=0&&n<=3)c.corner=n;
 else if(k=="pt"&&(n==0||n==1))c.pt=n;
 else if(k=="fps_cap"&&(n==0||n==30||n==45||n==60||n==90||n==120))c.fps_cap=n;
 else if(k=="detailed_hud"&&(n==0||n==1))c.detailed_hud=n;
 } return c;
}
inline long long cap_delay_ns(int cap,long long elapsed){if(cap<=0||elapsed<0)return 0;return std::max(0LL,1000000000LL/cap-elapsed);}
inline int swap_interval(int requested,int setting,int lo,int hi) {return setting<0||lo>hi?requested:std::clamp(setting,lo,hi);}
template<class T> T texture_value(unsigned pname,T value,const Config& c) {
 if(pname==0x84FE && c.anisotropy>0 && value>=T(1)) return std::min(value,T(c.anisotropy));
 if(pname==0x2801 && c.lighter_min_filter && value==T(0x2703)) return T(0x2702);
 return value;
}
}
