#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
namespace osmium::block_entity_geometry {
// Opaque 64-byte snapshot: four 128-bit lanes consumed by native code.
struct Payload64 { std::array<uint32_t,16> words{}; };
static_assert(sizeof(Payload64)==64);
template <std::size_t SiteCount>
class Capture {
 static_assert(SiteCount>0&&SiteCount<=32);
 static constexpr uint32_t increment(uint32_t n){
  return n==std::numeric_limits<uint32_t>::max()?n:n+1;
 }
public:
 bool note_call(std::size_t site){
  if(site>=SiteCount)return false;
  calls_[site]=increment(calls_[site]);
  total_calls_=increment(total_calls_);
  return calls_[site]==1;
 }
 bool save_first_payload(std::size_t site,const Payload64& payload){
  if(site>=SiteCount||calls_[site]==0)return false;
  const uint32_t bit=uint32_t{1}<<site;
  if(payload_mask_&bit)return false;
  payloads_[site]=payload;
  payload_mask_|=bit;
  return true;
 }
 uint32_t calls(std::size_t site)const{return site<SiteCount?calls_[site]:0;}
 uint32_t total_calls()const{return total_calls_;}
 uint32_t payload_mask()const{return payload_mask_;}
 const Payload64* payload(std::size_t site)const{
  return site<SiteCount&&(payload_mask_&(uint32_t{1}<<site))?&payloads_[site]:nullptr;
 }
private:
 std::array<uint32_t,SiteCount> calls_{};
 std::array<Payload64,SiteCount> payloads_{};
 uint32_t total_calls_=0,payload_mask_=0;
};
} // namespace osmium::block_entity_geometry
