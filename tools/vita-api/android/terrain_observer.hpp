#pragma once
#include "terrain_policy.hpp"
#include "mesh_capture.hpp"
#include "semantic_proof.hpp"
#include <android/log.h>
#include <pl/legacy/LegacyHook.h>
#include <link.h>
#include <dlfcn.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <mutex>
#include <cstring>
namespace vita {
class TerrainObserver {
 using Log=void(*)(const char*,...);
 using Writer=void(*)(void*,float,float,float,float,float);
 // CPU packer uses x0..x5, no hidden result; the verified caller does not use x0 after return.
 using Pack=void(*)(void*,void*,void*,void*,void*,void*);
 Writer writerOriginal=nullptr;Pack packOriginal=nullptr;
 static TerrainObserver* instance;
 uintptr_t base=0;void* pin=nullptr;void* loader=nullptr;bool attempted=false;
 std::atomic<bool> enabled{false};
 std::atomic<uint32_t> mask{0};
 std::atomic<uint64_t> vertex_samples{0},vertex_valid{0},quad_samples{0},quad_valid{0},pack_calls{0},pack_samples{0},pack_valid{0},indexed_valid{0},native_triangle_valid{0},live_samples{0},live_valid{0},live_indexed_valid{0},dropped{0};
 std::atomic<uint64_t> face_samples[9]{},face_valid[9]{};
 struct Sample {uint32_t kind=0,group=0,stride=0,count=0,points=0,prefix=0,topology=0;uintptr_t rva=0;std::array<VertexInput,4> vertices{};VitaMeshSummary mesh{};IndexSummary indices{};std::array<uint32_t,12> prefixIndices{};};
 std::mutex mutex;std::array<Sample,48> queue{};unsigned size=0;unsigned quotas[4]{},faceQuotas[9]{};
 static bool span(const dl_phdr_info& im,uintptr_t rva,size_t len,unsigned flags){
  for(unsigned i=0;i<im.dlpi_phnum;++i){const auto& p=im.dlpi_phdr[i];if(p.p_type==PT_LOAD&&(p.p_flags&flags)==flags&&rva>=p.p_vaddr&&rva-p.p_vaddr<=p.p_memsz&&len<=p.p_memsz-(rva-p.p_vaddr))return true;}return false;
 }
 template<class T,size_t N>static bool verify(const dl_phdr_info& im,uintptr_t rva,const T(&p)[N],unsigned flags=PF_R|PF_X){
  return span(im,rva,sizeof(p),flags)&&!memcmp(reinterpret_cast<const void*>(im.dlpi_addr+rva),p,sizeof(p));
 }
 static bool copy(const void* p,void* out,size_t bytes){
  auto a=reinterpret_cast<uintptr_t>(p)&0x00ffffffffffffffULL;
  if(!a||!bytes||bytes>0x00ffffffffffffffULL-a)return false;
  iovec l{out,bytes},r{reinterpret_cast<void*>(a),bytes};
  return syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)==ssize_t(bytes);
 }
 uintptr_t site(uintptr_t ret)const{return ret>=base+4?ret-base-4:0;}
 void enqueue(const Sample& s){
  std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
  const unsigned bucket=s.kind==2&&s.group==1?3:s.kind;
  if(!lock||s.kind>=3||size>=queue.size()||quotas[bucket]>=(s.kind==1?18u:10u)||(s.kind==1&&(s.group>=9||faceQuotas[s.group]>=2))){++dropped;return;}
  ++quotas[bucket];if(s.kind==1)++faceQuotas[s.group];queue[size++]=s;
 }
 static __attribute__((noinline)) void writer(void* builder,float x,float y,float z,float u,float v){
  auto* o=instance;if(!o||!o->writerOriginal)return;
  bool capture_live=false;
  if(o->enabled.load(std::memory_order_relaxed)){
   const auto rva=o->site(reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))));
   const VertexInput vertex{x,y,z,u,v};
   thread_local uint32_t seq=0;
   thread_local QuadCapture quad{};
   thread_local uint32_t quadSeq[9]{};
   const bool block_site=(rva>=quad_sites[0][0]&&rva<=quad_sites[2][3])||(rva>=quad_sites[3][0]&&rva<=quad_sites[8][3]);
   if(!block_site)quad.next=0;
   if(block_site&&(o->mask.load(std::memory_order_relaxed)&4u)&&quad.push(rva,reinterpret_cast<uintptr_t>(builder),vertex)){
    if((quadSeq[quad.group]++&(quad.group<3?63u:4095u))==0){
     ++o->quad_samples;++o->face_samples[quad.group];Sample s{};s.kind=1;s.group=quad.group;s.vertices=quad.input;
     if(summarize_quad(s.vertices,s.mesh)){++o->quad_valid;++o->face_valid[quad.group];o->enqueue(s);capture_live=(o->mask.load(std::memory_order_relaxed)&16u)!=0;}
    }
   }
   if((seq++&32767u)==0){
    ++o->vertex_samples;
    if(builder&&valid_vertex(vertex)){++o->vertex_valid;Sample s{};s.kind=0;s.rva=rva;s.vertices[0]=vertex;o->enqueue(s);}
   }
  }
  o->writerOriginal(builder,x,y,z,u,v);
  if(capture_live&&builder){const auto b=reinterpret_cast<uintptr_t>(builder)&0x00ffffffffffffffULL;if(b&&b<=0x00ffffffffffffffULL-112)o->sample_pack(reinterpret_cast<void*>(b+8),true);}
 }
 static bool gather_positions(const VectorRange& v,const uint32_t* indices,unsigned n,float* xyz){
  if(!n||n>96)return false;
  if(!indices)return copy(reinterpret_cast<const void*>(v.begin),xyz,n*12);
  iovec local[96]{},remote[96]{};
  const uintptr_t start=v.begin&0x00ffffffffffffffULL;
  for(unsigned i=0;i<n;++i){local[i]={xyz+i*3,12};remote[i]={reinterpret_cast<void*>(start+uintptr_t(indices[i])*12),12};}
  return syscall(SYS_process_vm_readv,getpid(),local,n,remote,n,0)==ssize_t(n*12);
 }
 void sample_pack(void* aggregate,bool live=false){
  if(live)++live_samples;else ++pack_samples;
  if(!aggregate)return;
  const auto ptr=reinterpret_cast<uintptr_t>(aggregate)&0x00ffffffffffffffULL;
  if(!ptr||ptr>0x00ffffffffffffffULL-104)return;
  uint8_t mode=0;VectorRange positions{},indices{};uint32_t nv=0,ni=0;
  if(!copy(reinterpret_cast<void*>(ptr),&mode,1)||!copy(reinterpret_cast<void*>(ptr+8),&positions,sizeof(positions))||
     !copy(reinterpret_cast<void*>(ptr+80),&indices,sizeof(indices))||!vector_count(positions,12,nv)||!vector_count(indices,4,ni)||!nv)return;
  Sample s{};s.kind=2;s.group=live?1u:0u;s.topology=mode;s.points=nv;s.count=ni;
  uint32_t ix[96]{};float xyz[96*3]{};
  unsigned n=std::min(ni?ni:nv,96u);
  if(ni){if(!copy(reinterpret_cast<void*>(indices.begin),ix,n*4)||!valid_index_prefix(ix,n,nv))return;s.indices=summarize_index_prefix(ix,n);for(unsigned j=0;j<std::min(n,12u);++j)s.prefixIndices[j]=ix[j];}
  if(!gather_positions(positions,ni?ix:nullptr,n,xyz))return;
  for(unsigned j=0;j<n*3;++j)if(!std::isfinite(xyz[j])||std::abs(xyz[j])>32000000.f)return;
  s.prefix=n;
  if(mode==2&&n>=3){if(summarize_native_triangle_prefix(xyz,n-n%3,s.mesh)&&!live)++native_triangle_valid;}
  if(live){++live_valid;if(ni)++live_indexed_valid;}else{++pack_valid;if(ni)++indexed_valid;}
  for(unsigned j=0;j<std::min(4u,n);++j)s.vertices[j]={xyz[j*3],xyz[j*3+1],xyz[j*3+2],0,0};
  enqueue(s);
 }
 static __attribute__((noinline)) void pack(void* a,void* b,void* c,void* d,void* e,void* f){
  auto* o=instance;if(!o||!o->packOriginal)return;
  if(o->enabled.load(std::memory_order_relaxed)&&o->site(reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))))==0x11744a18){
   auto n=o->pack_calls.fetch_add(1,std::memory_order_relaxed);
   if((n&31u)==0)o->sample_pack(a);
  }
  o->packOriginal(a,b,c,d,e,f);
 }
 template<class F>bool attach(decltype(&pl_hook) hook,uintptr_t rva,F replacement,F& original,const char* name,Log log){
  int rc=hook(reinterpret_cast<void*>(base+rva),reinterpret_cast<void*>(replacement),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL);
  log("terrain hook=%s address=%p resolved=1 installed=%d rc=%d",name,reinterpret_cast<void*>(base+rva),rc==0&&original,rc);
  return rc==0&&original;
 }
public:
 void disable(){enabled=false;}
 void install(const dl_phdr_info& im,Log log){
  if(attempted){enabled.store(base==im.dlpi_addr&&(mask.load()&9));return;}
  attempted=true;base=im.dlpi_addr;instance=this;
  Dl_info info{};if(dladdr(reinterpret_cast<void*>(&writer),&info)&&info.dli_fname)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
  loader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
  auto hook=reinterpret_cast<decltype(&pl_hook)>(dlsym(loader?loader:RTLD_DEFAULT,"pl_hook"));
  if(!pin||!hook){log("terrain unavailable pin=%d hook=%d",pin!=nullptr,hook!=nullptr);return;}
  const bool vertex=verify(im,vertex_at,vertex_proof)&&verify(im,vertex_storage_at,vertex_storage_proof);
  const bool rare=vertex&&verify(im,block_entry_at,block_entry_proof)&&verify(im,block_label_ref_at,block_label_ref_proof)&&verify(im,block_label_at,block_label,PF_R)&&verify(im,quad_sites[0][0],quad_span_0)&&verify(im,quad_sites[1][0],quad_span_1)&&verify(im,quad_sites[2][0],quad_span_2);
  const bool common=vertex&&verify(im,block_label_at,block_label,PF_R)&&verify(im,face_parent_at,face_parent_proof)&&verify(im,face_label_ref_at,face_label_ref_proof)&&verify(im,face_entry_0_at,face_entry_0_proof)&&verify(im,face_first_0_at,face_first_0_proof)&&verify(im,face_last_0_at,face_last_0_proof)&&verify(im,face_edge_0_at,face_edge_0_proof)&&verify(im,face_entry_1_at,face_entry_1_proof)&&verify(im,face_first_1_at,face_first_1_proof)&&verify(im,face_last_1_at,face_last_1_proof)&&verify(im,face_edge_1_at,face_edge_1_proof)&&verify(im,face_entry_2_at,face_entry_2_proof)&&verify(im,face_first_2_at,face_first_2_proof)&&verify(im,face_last_2_at,face_last_2_proof)&&verify(im,face_edge_2_at,face_edge_2_proof)&&verify(im,face_entry_3_at,face_entry_3_proof)&&verify(im,face_first_3_at,face_first_3_proof)&&verify(im,face_last_3_at,face_last_3_proof)&&verify(im,face_edge_3_at,face_edge_3_proof)&&verify(im,face_entry_4_at,face_entry_4_proof)&&verify(im,face_first_4_at,face_first_4_proof)&&verify(im,face_last_4_at,face_last_4_proof)&&verify(im,face_edge_4_at,face_edge_4_proof)&&verify(im,face_entry_5_at,face_entry_5_proof)&&verify(im,face_first_5_at,face_first_5_proof)&&verify(im,face_last_5_at,face_last_5_proof)&&verify(im,face_edge_5_at,face_edge_5_proof)&&verify(im,face_jump_3_at,face_jump_3_proof);
  const bool packed=verify(im,pack_entry_at,pack_entry_proof)&&verify(im,pack_counts_at,pack_counts_proof)&&verify(im,pack_index_copy_at,pack_index_copy_proof)&&verify(im,pack_edge_at,pack_edge_proof)&&verify(im,pack_mode_at,pack_mode_proof)&&verify(im,pack_mode_read_at,pack_mode_read_proof);
  const bool live=packed&&vertex&&verify(im,writer_position_at,writer_position_proof)&&verify(im,builder_finish_position_at,builder_finish_position_proof)&&verify(im,builder_finish_edge_at,builder_finish_edge_proof)&&verify(im,builder_pack_copy_at,builder_pack_copy_proof);
  log("terrain proof vertex=%d rare_face=%d common_face=%d native_pack=%d live_builder=%d legacy_index=disabled_no_callbacks",vertex,rare,common,packed,live);
  if(vertex&&attach(hook,vertex_at,&writer,writerOriginal,"vertex_xyz_uv",log)){mask.fetch_or(1);if(rare&&common){mask.fetch_or(4);if(live)mask.fetch_or(16);}}
  if(packed&&attach(hook,pack_entry_at,&pack,packOriginal,"native_mesh_pack",log))mask.fetch_or(8);
  enabled.store((mask.load()&9)!=0,std::memory_order_release);
 }
 void drain(Log log){
  if(!attempted)return;
  log("terrain totals mask=%u vertex_sampled=%llu vertex_valid=%llu block_quad_sampled=%llu block_quad_valid=%llu pack_calls=%llu pack_samples=%llu pack_valid=%llu indexed_valid=%llu native_triangle_valid=%llu live_samples=%llu live_valid=%llu live_indexed_valid=%llu dropped=%llu",
   mask.load(),(unsigned long long)vertex_samples.load(),(unsigned long long)vertex_valid.load(),(unsigned long long)quad_samples.load(),(unsigned long long)quad_valid.load(),(unsigned long long)pack_calls.load(),(unsigned long long)pack_samples.load(),(unsigned long long)pack_valid.load(),(unsigned long long)indexed_valid.load(),(unsigned long long)native_triangle_valid.load(),(unsigned long long)live_samples.load(),(unsigned long long)live_valid.load(),(unsigned long long)live_indexed_valid.load(),(unsigned long long)dropped.load());
  for(unsigned g=0;g<9;++g)if(face_samples[g].load())log("terrain face_route group=%u samples=%llu valid=%llu",g,(unsigned long long)face_samples[g].load(),(unsigned long long)face_valid[g].load());
  std::array<Sample,48> q{};unsigned n=0;{std::lock_guard<std::mutex> lock(mutex);q=queue;n=size;size=0;for(auto& x:quotas)x=0;for(auto& x:faceQuotas)x=0;}
  for(unsigned i=0;i<n;++i){const auto& s=q[i];
   if(s.kind==0){const auto& v=s.vertices[0];log("terrain vertex source=unclassified site_rva=%llx xyz=%.4f,%.4f,%.4f uv=%.5f,%.5f",(unsigned long long)s.rva,v.x,v.y,v.z,v.u,v.v);}
   else if(s.kind==1){const auto& m=s.mesh;
    log("terrain block_quad_candidate group=%u vertices=4 inferred_triangles=2 degenerate=%u axis=%u,%u,%u,%u,%u,%u other=%u bounds_min=%.4f,%.4f,%.4f bounds_max=%.4f,%.4f,%.4f",s.group,m.degenerate,m.axis_triangles[0],m.axis_triangles[1],m.axis_triangles[2],m.axis_triangles[3],m.axis_triangles[4],m.axis_triangles[5],m.other_triangles,m.min_xyz[0],m.min_xyz[1],m.min_xyz[2],m.max_xyz[0],m.max_xyz[1],m.max_xyz[2]);
    for(unsigned j=0;j<4;++j){const auto& v=s.vertices[j];log("terrain block_quad_vertex group=%u vertex=%u xyz=%.4f,%.4f,%.4f uv=%.5f,%.5f",s.group,j,v.x,v.y,v.z,v.u,v.v);}
   }else if(s.kind==2){
    const auto& z=s.indices;const auto& m=s.mesh;
    log("terrain native_mesh source=%s primitive=%u positions=%u indices=%u prefix=%u index_min=%u index_max=%u quad_like_groups=%u mode2_triangles=%u degenerate=%u axis=%u,%u,%u,%u,%u,%u other=%u",s.group==1?"block_writer_partial":"pack_unclassified",s.topology,s.points,s.count,s.prefix,z.min,z.max,z.quad_like,m.triangles,m.degenerate,m.axis_triangles[0],m.axis_triangles[1],m.axis_triangles[2],m.axis_triangles[3],m.axis_triangles[4],m.axis_triangles[5],m.other_triangles);
    if(s.count){const auto& x=s.prefixIndices;log("terrain native_mesh_indices source=%s prefix_count=%u values=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",s.group==1?"block_writer_partial":"pack_unclassified",std::min(s.prefix,12u),x[0],x[1],x[2],x[3],x[4],x[5],x[6],x[7],x[8],x[9],x[10],x[11]);}
    for(unsigned j=0;j<std::min(4u,s.prefix);++j){const auto& v=s.vertices[j];log("terrain native_mesh_position source=%s sample=%u xyz=%.4f,%.4f,%.4f",s.group==1?"block_writer_partial":"pack_unclassified",j,v.x,v.y,v.z);}
   }
  }
 }
};
inline TerrainObserver* TerrainObserver::instance=nullptr;
}
