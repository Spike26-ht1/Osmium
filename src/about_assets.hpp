#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace osmium::about {
inline constexpr char tiktok_url[]="https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s";
inline constexpr char discord_url[]="https://discord.gg/rMgdpTFFVg";
constexpr unsigned digit(char c){return c>='A'&&c<='Z'?c-'A':c>='a'&&c<='z'?c-'a'+26:c>='0'&&c<='9'?c-'0'+52:c=='+'?62:c=='/'?63:0;}
template<std::size_t N> constexpr auto decode(const char (&s)[N]){
 static_assert(N==749);std::array<uint8_t,560> out{};
 for(std::size_t i=0,j=0;i<N-1;i+=4){unsigned v=(digit(s[i])<<18)|(digit(s[i+1])<<12)|(digit(s[i+2])<<6)|digit(s[i+3]);if(j<out.size())out[j++]=v>>16;if(j<out.size())out[j++]=v>>8;if(j<out.size())out[j++]=v;}
 return out;
}
// Supplied avatars, cropped and reduced to 32x32. Artwork not relicensed under MIT.
inline constexpr auto spike=decode("/v35+/fx9e/m7+XZ49/U3dTI2sOxxsa9vLauwKicupGFlZOSc21zSD9OFCc1AAAA///////txzIje97////////////rVZZEQxIkvv/////////7MhNpo1h0Q2rP///////+cBMjalVTQkmpWO//////5AATI2k3QjJJmTJe/////kAAIyOGR0JSOJYzJe////cAASI1U3VCc0dWMjF///+wABIiNEdVMnNHVVRBLP/+EAAiMSJVRTOER3VTIiLv+wABJDIlclUltUd3MxMQv+QBEkUzSISHObhSV1UiID7ABFd3VYmFiFprlDRDRCAMsBMnh4epuIh6ZZhUUkcQCVATiHiazMyYiqppdVI3MRUhN4eJiqnMq4qsynhFNCIzEViImKrGqmqZbMuYiVVSJBFTWJm6yqZpZmqZh4h1R0chIiSausplZVmqqXd5i5UiUBElmrrGVVU1mql3mYe5JbARSKq7y1RmZVmYmZmUWRvAEUhXi7u1RDRriqmZh1cM5BElRHmb3GWbzLqZmYdCTvsBETWIe73MzN3JlpeIIL/+IRJVi4y8yZzclqpoVSLv/8AUh7uM3cec24qqaGEM///3J0d7eN7bqsyaqaaUf////nh3d7fO3bnMqlaqq+/////pWHesvN3L3ck1pq7//////oSInMvd3ezGNjjv///////8e7q8ve3ctWbP/////////+3czLzdzsvO/////////////u3czN7v//////8=");
inline constexpr auto community=decode("7uNH7N9GuqtDnpUwuoslj4BMgWUkamUshkwSaWMiX1EiWzEKRS4SMxwGFAsDAAAA//////////287/////////////////24iI3v//////////////24hCSIjO////////////24hBAAFIiM7////////+24hBABEQAUiIzv/////+24hBABERERABSIjO///+2IhBABEREREREAFIiM7/+4iEEAEREREREREAFIiM//u7iIQQAREREREAFEiL3f/7WruIhBABEREAFIiL3K3/+1Vau4iEEAEAFIiL3HV9//tTVVq7iIQQFIiL3HV3rf/8UzNVWruIhEiL3HV3ma3//ckzvXVau4iL3HV3mZvd//uMylJ8VVrL3HV3mZvdzf/7VoxSLJNVfcV3mZzdur3/+1M2VWyTM32nmZzduqrN//tTM1WMyjOdp5zduqmZzf/7UzM4vbvJrcrduqmZmc3/+1MzOL2Wi93duqmZmZnN//tTMzZmYza9yqmZmZmZzf/7UzMzMzM2vceZmZmZmc3/+1MzMzMzNr3HmZmZmZnN//xTMzMzMza9x5mZmZmZzf/9pjMzMzM2vceZmZmZmt7//+2mMzMzNr3HmZmZms3v////7aYzMza9x5mZms3v///////tpjM2vceZms3v/////////+2mNr3Hms3v////////////7ai9x83v///////////////t3d3v/////////////////+3v////////8=");
constexpr unsigned pixel(const std::array<uint8_t,560>& data,unsigned x,unsigned y){
 const unsigned i=y*32+x;return (data[48+i/2]>>(i%2?0:4))&15;
}
}
