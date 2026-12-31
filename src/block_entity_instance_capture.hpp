#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace osmium::block_entity_instance {
enum class Kind : uint8_t { Chest=0, Shulker=1 };
struct Sample {
 uint64_t world_epoch=0, callback_id=0;
 uintptr_t owner=0, range_begin=0, range_end=0, descriptor=0;
 uintptr_t transform_buffer=0, auxiliary_buffer=0;
 int32_t mesh_index=-1, instance_slot=-1;
 uint32_t flags=0, value=0;
 uint8_t kind=0;
 uint64_t transform_hash=0;
};
struct GroupSnapshot {
 uint64_t world_epoch=0;
 uintptr_t descriptor=0, transform_buffer=0, auxiliary_buffer=0, first_owner=0;
 uint64_t calls=0, callback_transitions=0, owner_transitions=0, transform_transitions=0;
 uint32_t kind_mask=0, flags_or=0, value_min=0, value_max=0;
 int32_t mesh_index_min=0, mesh_index_max=0, instance_slot_min=0, instance_slot_max=0;
 uint64_t first_transform_hash=0, last_transform_hash=0;
};
enum class RecordResult:uint8_t { Existing,Created,Invalid,Full };

template<std::size_t Capacity=32>
class CaptureTable {
 static_assert(Capacity>0);
 struct Entry {
  std::atomic<uint32_t> state{0}; // 0 empty, 1 initializing, 2 published
  uint64_t world_epoch=0;
  uintptr_t descriptor=0,transform_buffer=0,auxiliary_buffer=0,first_owner=0;
  std::atomic<uint64_t> calls{0},last_callback{0},callback_transitions{0};
  std::atomic<uintptr_t> last_owner{0};
  std::atomic<uint64_t> owner_transitions{0},last_transform_hash{0},transform_transitions{0};
  std::atomic<uint32_t> kind_mask{0},flags_or{0};
  std::atomic<uint32_t> value_min{std::numeric_limits<uint32_t>::max()},value_max{0};
  std::atomic<int32_t> mesh_index_min{std::numeric_limits<int32_t>::max()};
  std::atomic<int32_t> mesh_index_max{std::numeric_limits<int32_t>::min()};
  std::atomic<int32_t> instance_slot_min{std::numeric_limits<int32_t>::max()};
  std::atomic<int32_t> instance_slot_max{std::numeric_limits<int32_t>::min()};
  uint64_t first_transform_hash=0;
 };
 template<typename T> static void min(std::atomic<T>& a,T v){
  T old=a.load(std::memory_order_relaxed);
  while(v<old&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
 }
 template<typename T> static void max(std::atomic<T>& a,T v){
  T old=a.load(std::memory_order_relaxed);
  while(v>old&&!a.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
 }
 static bool valid(const Sample& s){
  return s.world_epoch&&s.callback_id&&s.owner&&s.range_begin&&s.range_end>=s.range_begin&&
   s.descriptor&&s.transform_buffer&&s.mesh_index>=0&&s.instance_slot>=0&&s.kind<2;
 }
 static bool matches(const Entry& e,const Sample& s){
  return e.world_epoch==s.world_epoch&&e.descriptor==s.descriptor&&
   e.transform_buffer==s.transform_buffer&&e.auxiliary_buffer==s.auxiliary_buffer;
 }
 static void update(Entry& e,const Sample& s){
  e.calls.fetch_add(1,std::memory_order_relaxed);
  e.kind_mask.fetch_or(uint32_t{1}<<s.kind,std::memory_order_relaxed);
  e.flags_or.fetch_or(s.flags,std::memory_order_relaxed);
  min(e.value_min,s.value);max(e.value_max,s.value);
  min(e.mesh_index_min,s.mesh_index);max(e.mesh_index_max,s.mesh_index);
  min(e.instance_slot_min,s.instance_slot);max(e.instance_slot_max,s.instance_slot);
  const auto old_callback=e.last_callback.exchange(s.callback_id,std::memory_order_relaxed);
  if(old_callback!=s.callback_id)e.callback_transitions.fetch_add(1,std::memory_order_relaxed);
  const auto old_owner=e.last_owner.exchange(s.owner,std::memory_order_relaxed);
  if(old_owner&&old_owner!=s.owner)e.owner_transitions.fetch_add(1,std::memory_order_relaxed);
  const auto old_hash=e.last_transform_hash.exchange(s.transform_hash,std::memory_order_relaxed);
  if(old_hash&&old_hash!=s.transform_hash)e.transform_transitions.fetch_add(1,std::memory_order_relaxed);
 }
public:
 RecordResult record(const Sample& s,std::size_t* index=nullptr){
  if(!valid(s)){invalid_.fetch_add(1,std::memory_order_relaxed);return RecordResult::Invalid;}
  for(std::size_t i=0;i<Capacity;++i){
   auto& e=entries_[i];
   if(e.state.load(std::memory_order_acquire)==2&&matches(e,s)){
    update(e,s);total_.fetch_add(1,std::memory_order_relaxed);
    if(index) *index=i;
    return RecordResult::Existing;
   }
  }
  for(std::size_t i=0;i<Capacity;++i){
   auto& e=entries_[i];uint32_t expected=0;
   if(!e.state.compare_exchange_strong(expected,1,std::memory_order_acq_rel))continue;
   e.world_epoch=s.world_epoch;e.descriptor=s.descriptor;
   e.transform_buffer=s.transform_buffer;e.auxiliary_buffer=s.auxiliary_buffer;
   e.first_owner=s.owner;e.first_transform_hash=s.transform_hash;
   e.calls.store(0,std::memory_order_relaxed);e.last_callback.store(0,std::memory_order_relaxed);
   e.callback_transitions.store(0,std::memory_order_relaxed);
   e.last_owner.store(s.owner,std::memory_order_relaxed);e.owner_transitions.store(0,std::memory_order_relaxed);
   e.last_transform_hash.store(s.transform_hash,std::memory_order_relaxed);
   e.transform_transitions.store(0,std::memory_order_relaxed);
   e.kind_mask.store(0,std::memory_order_relaxed);e.flags_or.store(0,std::memory_order_relaxed);
   e.value_min.store(std::numeric_limits<uint32_t>::max(),std::memory_order_relaxed);
   e.value_max.store(0,std::memory_order_relaxed);
   e.mesh_index_min.store(std::numeric_limits<int32_t>::max(),std::memory_order_relaxed);
   e.mesh_index_max.store(std::numeric_limits<int32_t>::min(),std::memory_order_relaxed);
   e.instance_slot_min.store(std::numeric_limits<int32_t>::max(),std::memory_order_relaxed);
   e.instance_slot_max.store(std::numeric_limits<int32_t>::min(),std::memory_order_relaxed);
   update(e,s);e.state.store(2,std::memory_order_release);
   groups_.fetch_add(1,std::memory_order_relaxed);total_.fetch_add(1,std::memory_order_relaxed);
   if(index) *index=i;
   return RecordResult::Created;
  }
  overflow_.fetch_add(1,std::memory_order_relaxed);return RecordResult::Full;
 }
 bool snapshot(std::size_t i,GroupSnapshot& out)const{
  if(i>=Capacity) return false;
  const auto& e=entries_[i];
  if(e.state.load(std::memory_order_acquire)!=2)return false;
  out.world_epoch=e.world_epoch;out.descriptor=e.descriptor;
  out.transform_buffer=e.transform_buffer;out.auxiliary_buffer=e.auxiliary_buffer;
  out.first_owner=e.first_owner;out.calls=e.calls.load(std::memory_order_relaxed);
  out.callback_transitions=e.callback_transitions.load(std::memory_order_relaxed);
  out.owner_transitions=e.owner_transitions.load(std::memory_order_relaxed);
  out.transform_transitions=e.transform_transitions.load(std::memory_order_relaxed);
  out.kind_mask=e.kind_mask.load(std::memory_order_relaxed);out.flags_or=e.flags_or.load(std::memory_order_relaxed);
  out.value_min=e.value_min.load(std::memory_order_relaxed);out.value_max=e.value_max.load(std::memory_order_relaxed);
  out.mesh_index_min=e.mesh_index_min.load(std::memory_order_relaxed);out.mesh_index_max=e.mesh_index_max.load(std::memory_order_relaxed);
  out.instance_slot_min=e.instance_slot_min.load(std::memory_order_relaxed);out.instance_slot_max=e.instance_slot_max.load(std::memory_order_relaxed);
  out.first_transform_hash=e.first_transform_hash;out.last_transform_hash=e.last_transform_hash.load(std::memory_order_relaxed);
  return true;
 }
 std::size_t group_count()const{return groups_.load(std::memory_order_relaxed);}
 uint64_t total_calls()const{return total_.load(std::memory_order_relaxed);}
 uint64_t invalid_count()const{return invalid_.load(std::memory_order_relaxed);}
 uint64_t overflow_count()const{return overflow_.load(std::memory_order_relaxed);}
 std::size_t shared_kind_groups()const{
  std::size_t n=0;
  for(std::size_t i=0;i<Capacity;++i){
   GroupSnapshot s{};
   if(snapshot(i,s)&&s.kind_mask==3u) ++n;
  }
  return n;
 }
private:
 std::array<Entry,Capacity> entries_{};
 std::atomic<std::size_t> groups_{0};
 std::atomic<uint64_t> total_{0},invalid_{0},overflow_{0};
};
inline uint64_t hash_transform(const std::array<uint32_t,16>& words){
 uint64_t h=1469598103934665603ull;
 for(uint32_t w:words)for(unsigned b=0;b<4;++b){h^=static_cast<uint8_t>(w>>(b*8));h*=1099511628211ull;}
 return h;
}
} // namespace osmium::block_entity_instance
