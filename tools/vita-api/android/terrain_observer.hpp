#pragma once
#include "terrain_policy.hpp"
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
 // Entry loads w2/w4 and x3 into its local record. x0 is forwarded unchanged
 // as a return register, regardless of whether its caller uses the result.
 using Index=uintptr_t(*)(uintptr_t,uintptr_t,uint32_t,const void*,uint32_t,uintptr_t,uintptr_t);
 Writer writerOriginal=nullptr;Index indexOriginal=nullptr;
 static TerrainObserver* instance;
 uintptr_t base=0;void* pin=nullptr;void* loader=nullptr;bool attempted=false;
 std::atomic<bool> enabled{false};
 std::atomic<uint32_t> mask{0};
 std::atomic<uint64_t> vertex_samples{0},vertex_valid{0},quad_samples{0},quad_valid{0},index_calls{0},index_elements{0},index_samples{0},index_valid{0},dropped{0};
 struct Sample {uint32_t kind=0,group=0,stride=0,count=0;uintptr_t rva=0;std::array<VertexInput,4> vertices{};VitaMeshSummary mesh{};IndexSummary indices{};};
 std::mutex mutex;std::array<Sample,32> queue{};unsigned size=0;unsigned quotas[3]{};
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
  if(!lock||s.kind>=3||size>=queue.size()||quotas[s.kind]>=10){++dropped;return;}
  ++quotas[s.kind];queue[size++]=s;
 }
 static __attribute__((noinline)) void writer(void* builder,float x,float y,float z,float u,float v){
  auto* o=instance;if(!o||!o->writerOriginal)return;
  if(o->enabled.load(std::memory_order_relaxed)){
   const auto rva=o->site(reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))));
   const VertexInput vertex{x,y,z,u,v};
   thread_local uint32_t seq=0;
   thread_local QuadCapture quad{};
   thread_local uint32_t quadSeq=0;
   const bool block_site=rva>=quad_sites[0][0]&&rva<=quad_sites[2][3];
   if(!block_site)quad.next=0;
   if(block_site&&(o->mask.load(std::memory_order_relaxed)&4u)&&quad.push(rva,reinterpret_cast<uintptr_t>(builder),vertex)){
    if((quadSeq++&63u)==0){
     ++o->quad_samples;Sample s{};s.kind=1;s.group=quad.group;s.vertices=quad.input;
     if(summarize_quad(s.vertices,s.mesh)){++o->quad_valid;o->enqueue(s);}
    }
   }
   if((seq++&4095u)==0){
    ++o->vertex_samples;
    if(builder&&valid_vertex(vertex)){++o->vertex_valid;Sample s{};s.kind=0;s.rva=rva;s.vertices[0]=vertex;o->enqueue(s);}
   }
  }
  o->writerOriginal(builder,x,y,z,u,v);
 }
 static __attribute__((noinline)) uintptr_t index(uintptr_t a,uintptr_t b,uint32_t stride,const void* data,uint32_t count,uintptr_t label,uintptr_t flags){
  auto* o=instance;if(!o||!o->indexOriginal)return 0;
  if(o->enabled.load(std::memory_order_relaxed)&&o->site(reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0))))==index_call_at){
   uint64_t n=o->index_calls.fetch_add(1,std::memory_order_relaxed);
   o->index_elements.fetch_add(count,std::memory_order_relaxed);
   if((n&15u)==0){
    ++o->index_samples;
    if(a&&data&&count&&count<=0x1000000&&(stride==2||stride==4)){
     Sample s{};s.kind=2;s.stride=stride;s.count=count;
     unsigned take=std::min<unsigned>(count,96);
     uint32_t indices[96]{};uint16_t small[96]{};
     bool valid=stride==2?copy(data,small,take*2):copy(data,indices,take*4);
     if(valid){if(stride==2)for(unsigned i=0;i<take;++i)indices[i]=small[i];
      s.indices=summarize_index_prefix(indices,take);++o->index_valid;o->enqueue(s);}
    }
   }
  }
  return o->indexOriginal(a,b,stride,data,count,label,flags);
 }
 template<class F>bool attach(decltype(&pl_hook) hook,uintptr_t rva,F replacement,F& original,const char* name,Log log){
  int rc=hook(reinterpret_cast<void*>(base+rva),reinterpret_cast<void*>(replacement),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL);
  log("terrain hook=%s address=%p resolved=1 installed=%d rc=%d",name,reinterpret_cast<void*>(base+rva),rc==0&&original,rc);
  return rc==0&&original;
 }
public:
 void disable(){enabled=false;}
 void install(const dl_phdr_info& im,Log log){
  if(attempted){enabled.store(base==im.dlpi_addr&&(mask.load()&3));return;}
  attempted=true;base=im.dlpi_addr;instance=this;
  Dl_info info{};if(dladdr(reinterpret_cast<void*>(&writer),&info)&&info.dli_fname)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
  loader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
  auto hook=reinterpret_cast<decltype(&pl_hook)>(dlsym(loader?loader:RTLD_DEFAULT,"pl_hook"));
  if(!pin||!hook){log("terrain unavailable pin=%d hook=%d",pin!=nullptr,hook!=nullptr);return;}
  const bool vertex=verify(im,vertex_at,vertex_proof)&&verify(im,vertex_storage_at,vertex_storage_proof);
  const bool quad=vertex&&verify(im,block_entry_at,block_entry_proof)&&verify(im,block_label_ref_at,block_label_ref_proof)&&verify(im,block_label_at,block_label,PF_R)&&verify(im,quad_sites[0][0],quad_span_0)&&verify(im,quad_sites[1][0],quad_span_1)&&verify(im,quad_sites[2][0],quad_span_2);
  const bool idx=verify(im,index_entry_at,index_entry_proof)&&verify(im,index_edge_at,index_edge_proof)&&verify(im,index_label_at,index_label,PF_R);
  log("terrain proof vertex=%d block_quad_sites=%d chunk_indices=%d",vertex,quad,idx);
  if(vertex&&attach(hook,vertex_at,&writer,writerOriginal,"vertex_xyz_uv",log)){mask.fetch_or(1);if(quad)mask.fetch_or(4);}
  if(idx&&attach(hook,index_entry_at,&index,indexOriginal,"chunk_index_buffer",log))mask.fetch_or(2);
  enabled.store((mask.load()&3)!=0,std::memory_order_release);
 }
 void drain(Log log){
  if(!attempted)return;
  log("terrain totals mask=%u vertex_sampled=%llu vertex_valid=%llu block_quad_sampled=%llu block_quad_valid=%llu chunk_index_calls=%llu chunk_index_elements=%llu index_sampled=%llu index_valid=%llu dropped=%llu",
   mask.load(),(unsigned long long)vertex_samples.load(),(unsigned long long)vertex_valid.load(),(unsigned long long)quad_samples.load(),(unsigned long long)quad_valid.load(),(unsigned long long)index_calls.load(),(unsigned long long)index_elements.load(),(unsigned long long)index_samples.load(),(unsigned long long)index_valid.load(),(unsigned long long)dropped.load());
  std::array<Sample,32> q{};unsigned n=0;{std::lock_guard<std::mutex> lock(mutex);q=queue;n=size;size=0;for(auto& x:quotas)x=0;}
  for(unsigned i=0;i<n;++i){const auto& s=q[i];
   if(s.kind==0){const auto& v=s.vertices[0];log("terrain vertex source=unclassified site_rva=%llx xyz=%.4f,%.4f,%.4f uv=%.5f,%.5f",(unsigned long long)s.rva,v.x,v.y,v.z,v.u,v.v);}
   else if(s.kind==1){const auto& m=s.mesh;
    log("terrain block_quad_candidate group=%u vertices=4 inferred_triangles=2 degenerate=%u axis=%u,%u,%u,%u,%u,%u other=%u bounds_min=%.4f,%.4f,%.4f bounds_max=%.4f,%.4f,%.4f",s.group,m.degenerate,m.axis_triangles[0],m.axis_triangles[1],m.axis_triangles[2],m.axis_triangles[3],m.axis_triangles[4],m.axis_triangles[5],m.other_triangles,m.min_xyz[0],m.min_xyz[1],m.min_xyz[2],m.max_xyz[0],m.max_xyz[1],m.max_xyz[2]);
    for(unsigned j=0;j<4;++j){const auto& v=s.vertices[j];log("terrain block_quad_vertex group=%u vertex=%u xyz=%.4f,%.4f,%.4f uv=%.5f,%.5f",s.group,j,v.x,v.y,v.z,v.u,v.v);}
   }else if(s.kind==2){const auto& z=s.indices;log("terrain chunk_index_buffer count=%u stride=%u prefix_count=%u prefix_min=%u prefix_max=%u six_index_groups=%u quad_like=%u repeated_index_triangles=%u",s.count,s.stride,std::min(s.count,96u),z.min,z.max,z.groups,z.quad_like,z.degenerate);}
  }
 }
};
inline TerrainObserver* TerrainObserver::instance=nullptr;
}
