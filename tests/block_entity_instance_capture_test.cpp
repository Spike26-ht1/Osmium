#include "block_entity_instance_capture.hpp"
#include <array>
#include <cassert>
#include <cstdint>
using namespace osmium::block_entity_instance;
static Sample make(uint64_t epoch,uint64_t callback,uintptr_t owner,uintptr_t descriptor,
 uintptr_t transform,uintptr_t auxiliary,uint8_t kind,int32_t mesh,int32_t slot,uint64_t hash){
 Sample s{};s.world_epoch=epoch;s.callback_id=callback;s.owner=owner;
 s.range_begin=0x1000;s.range_end=0x1100;s.descriptor=descriptor;
 s.transform_buffer=transform;s.auxiliary_buffer=auxiliary;
 s.mesh_index=mesh;s.instance_slot=slot;s.flags=1;s.value=7;s.kind=kind;s.transform_hash=hash;return s;
}
int main(){
 CaptureTable<4> table;std::size_t index=99;
 auto a=make(1,1,0x200,0x300,0x400,0x500,0,0,0,0xabc);
 assert(table.record(a,&index)==RecordResult::Created&&index==0);
 auto b=make(1,2,0x201,0x300,0x400,0x500,1,2,8,0xdef);
 assert(table.record(b,&index)==RecordResult::Existing&&index==0);
 GroupSnapshot view{};assert(table.snapshot(0,view));
 assert(view.calls==2&&view.kind_mask==3u&&view.callback_transitions==2);
 assert(view.owner_transitions==1&&view.transform_transitions==1);
 assert(view.mesh_index_min==0&&view.mesh_index_max==2);
 assert(view.instance_slot_min==0&&view.instance_slot_max==8);
 assert(table.shared_kind_groups()==1);
 auto other=make(1,3,0x202,0x300,0x401,0x501,0,3,9,0xdef);
 assert(table.record(other,&index)==RecordResult::Created&&index==1);
 auto epoch=make(2,4,0x203,0x300,0x400,0x500,0,4,10,0xdef);
 assert(table.record(epoch,&index)==RecordResult::Created&&index==2);
 auto invalid=a;invalid.instance_slot=-1;assert(table.record(invalid)==RecordResult::Invalid);
 assert(table.invalid_count()==1);
 CaptureTable<1> bounded;assert(bounded.record(a)==RecordResult::Created);
 assert(bounded.record(other)==RecordResult::Full&&bounded.overflow_count()==1);
 std::array<uint32_t,16> x{},y{};y[15]=1;
 assert(hash_transform(x)!=hash_transform(y)&&hash_transform(x)==hash_transform(x));
 return 0;
}
