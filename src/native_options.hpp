#pragma once
#include <string>
#include <array>
#include <string_view>
#include <charconv>
#include <sstream>
namespace osmium {
struct NativeEdit {std::string_view key;int value;};
inline std::array<NativeEdit,3> native_edits(int distance,int msaa,int leaves){
 return {{{"gfx_viewdistance",distance?distance*16:-1},{"gfx_msaa",msaa?msaa:-1},{"gfx_transparentleaves",leaves}}};
}
inline unsigned native_option_mask(const std::string& original){
 auto edits=native_edits(0,0,-1);unsigned mask=0;
 for(unsigned i=0;i<edits.size();++i){
  std::istringstream in(original);std::string line;unsigned matches=0;bool valid=false;
  while(std::getline(in,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();auto k=line.find(':');if(k==std::string::npos||line.substr(0,k)!=edits[i].key)continue;
   ++matches;auto v=line.substr(k+1);int n=0;auto r=std::from_chars(v.data(),v.data()+v.size(),n);
   valid=r.ec==std::errc{}&&r.ptr==v.data()+v.size()&&(i==0?(n>=80&&n<=1536):i==1?(n==1||n==2||n==4||n==8||n==16):(n==0||n==1));
  }
  if(matches==1&&valid)mask|=1u<<i;
 }return mask;
}
inline std::string patch_native(const std::string& original,int distance,int msaa,int leaves,unsigned& changed){
 changed=0;auto edits=native_edits(distance,msaa,leaves);auto mask=native_option_mask(original);std::string out;std::size_t pos=0;
 while(pos<original.size()){
  auto end=original.find('\n',pos);bool nl=end!=std::string::npos;if(!nl)end=original.size();
  auto line=original.substr(pos,end-pos);bool cr=!line.empty()&&line.back()=='\r';auto content=cr?line.substr(0,line.size()-1):line;
  for(unsigned i=0;i<edits.size();++i){auto& e=edits[i];if(!(mask&(1u<<i))||e.value<0)continue;auto k=content.find(':');
   if(k!=std::string::npos&&content.substr(0,k)==e.key){std::string value=std::to_string(e.value);if(content.substr(k+1)!=value){line=std::string(e.key)+":"+value+(cr?"\r":"");changed|=1u<<i;}break;}}
  out+=line;if(nl)out+='\n';pos=end+(nl?1:0);
 }return out;
}
}