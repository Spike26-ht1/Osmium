#pragma once
#include "semantic_proof.hpp"
#include "semantic_policy.hpp"
#include "../include/vita_api.h"
#include <android/log.h>
#include <pl/legacy/LegacyHook.h>
#include <link.h>
#include <dlfcn.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <atomic>
#include <mutex>
#include <array>
#include <cstring>
#include <utility>
namespace vita {
class SemanticObserver{
 using Actor=void(*)(void*,void*,void*,void*,void*);
 using Block=void(*)(void*,void*,void*);
 using Log=void(*)(const char*,...);
 static constexpr unsigned N=9;
 Actor actors[2]{};Block blocks[7]{};
 struct Counters {std::atomic<uint64_t> calls{0},accepted{0},samples{0},valid{0},reject{0};};
 Counters counters[N]{};
 struct Sample {uint32_t route=0,category=0,status=0;float position[3]{},bounds[6]{};};
 std::mutex mutex;std::array<Sample,32> queue{};unsigned size=0;std::atomic<uint64_t> drops{0};
 std::atomic<bool> enabled{false};
 std::atomic<uint32_t> mask{0};
 uintptr_t base=0;void* pin=nullptr;void* loader=nullptr;bool attempted=false;
 static SemanticObserver* instance;
 static bool span(const dl_phdr_info& im,uintptr_t rva,size_t length,unsigned flags,bool relro=false){
  for(unsigned i=0;i<im.dlpi_phnum;++i){const auto& p=im.dlpi_phdr[i];
   if((relro?p.p_type==PT_GNU_RELRO:p.p_type==PT_LOAD&&(p.p_flags&flags)==flags)&&rva>=p.p_vaddr&&rva-p.p_vaddr<=p.p_memsz&&length<=p.p_memsz-(rva-p.p_vaddr))return true;
  }return false;
 }
 template<size_t M>static bool words(const dl_phdr_info& im,uintptr_t rva,const uint32_t(&w)[M]){
  return span(im,rva,sizeof(w),PF_R|PF_X)&&!memcmp(reinterpret_cast<const void*>(im.dlpi_addr+rva),w,sizeof(w));
 }
 template<class T>static bool read(const void* addr,uintptr_t offset,T& value){
  auto a=reinterpret_cast<uintptr_t>(addr)&0x00ffffffffffffffULL;
  if(!a||offset>0x00ffffffffffffffULL-a||sizeof(T)>0x00ffffffffffffffULL-a-offset)return false;
  iovec l{&value,sizeof(T)},r{reinterpret_cast<void*>(a+offset),sizeof(T)};
  return syscall(SYS_process_vm_readv,getpid(),&l,1,&r,1,0)==ssize_t(sizeof(T));
 }
 void enqueue(const Sample& s){
  std::unique_lock<std::mutex> lock(mutex,std::try_to_lock);
  if(!lock||size>=queue.size()){++drops;return;}queue[size++]=s;
 }
 template<unsigned I>static __attribute__((noinline)) void actor(void* a,void* b,void* pass,void* d,void* subject){
  auto* o=instance;if(!o||!o->actors[I])return;
  if(o->enabled.load(std::memory_order_acquire)){
   auto& c=o->counters[I];++c.calls;
   uintptr_t pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
   const auto& sites=I?alternate_calls:normal_calls;bool exact=false;
   if(pc>=o->base)for(auto r:sites)if(pc-o->base==r+4)exact=true;
   if(exact&&a&&b&&pass&&subject){
    auto n=c.accepted.fetch_add(1,std::memory_order_relaxed);
    if((n&127u)==0){
     ++c.samples;Sample s{};s.route=I;
     std::array<void*,2> components{};
     if(read(subject,0x230,components)&&components[0]&&components[1]&&read(subject,0x228,s.category)&&
        read(components[0],0,s.position)&&read(components[1],0,s.bounds)&&valid_bounds(s.position,s.bounds)){s.status=1;++c.valid;}
     else {s.status=0;++c.reject;}
     o->enqueue(s);
    }
   }
  }
  o->actors[I](a,b,pass,d,subject);
 }
 template<unsigned I>static void block(void* renderer,void* context,void* payload){
  auto* o=instance;if(!o||!o->blocks[I])return;
  if(o->enabled.load(std::memory_order_acquire)){
   auto& c=o->counters[I+2];++c.calls;
   if(renderer&&context&&payload){
    const auto n=c.accepted.fetch_add(1,std::memory_order_relaxed);
    if((n&63u)==0){
     ++c.samples;Sample s{};s.route=I+2;uintptr_t table=0;
     if(read(renderer,0,table)&&table==o->base+block_proofs[I].table){s.status=2;++c.valid;}
     else ++c.reject;
     o->enqueue(s);
    }
   }
  }
  o->blocks[I](renderer,context,payload);
 }
 template<class F>bool attach(decltype(&pl_hook) hook,uintptr_t target,F replacement,F& orig,const char* name,Log log){
  int rc=hook(reinterpret_cast<void*>(target),reinterpret_cast<void*>(replacement),reinterpret_cast<void**>(&orig),PL_HOOK_PRIORITY_NORMAL);
  log("subject hook=%s address=%p resolved=1 installed=%d rc=%d",name,reinterpret_cast<void*>(target),rc==0&&orig,rc);
  return rc==0&&orig;
 }
 template<unsigned I>void installBlock(const dl_phdr_info& im,decltype(&pl_hook) hook,Log log){
  const auto& p=block_proofs[I];uintptr_t table[6]{};
  bool proof=words(im,p.entry,p.entry_words)&&words(im,p.ctor,p.ctor_words)&&words(im,p.asset,p.asset_words)&&
   span(im,p.asset_string,strlen(p.text)+1,PF_R)&&!memcmp(reinterpret_cast<void*>(base+p.asset_string),p.text,strlen(p.text)+1)&&
   span(im,p.table,sizeof(table),PF_R)&&span(im,p.table,sizeof(table),0,true)&&read(reinterpret_cast<void*>(base+p.table),0,table)&&
   table[2]==base+0xa28ea0c&&table[3]==base+p.entry&&table[4]==base+0x9fabeb4&&table[5]==base+0x9fabeb8;
  log("subject route=%s proof=%d evidence=vtable_material_entry",p.name,proof);
  if(proof&&attach(hook,base+p.entry,&block<I>,blocks[I],p.name,log))mask.fetch_or(1u<<(I+2));
 }
public:
 void disable(){enabled=false;}
 void install(const dl_phdr_info& im,Log log){
  if(attempted){enabled.store(base==im.dlpi_addr&&mask.load()!=0);return;}
  attempted=true;base=im.dlpi_addr;instance=this;
  Dl_info info{};if(dladdr(reinterpret_cast<void*>(&actor<0>),&info)&&info.dli_fname)pin=dlopen(info.dli_fname,RTLD_NOW|RTLD_NOLOAD);
  loader=dlopen("libpreloader.so",RTLD_NOW|RTLD_NOLOAD);
  auto hook=reinterpret_cast<decltype(&pl_hook)>(dlsym(loader?loader:RTLD_DEFAULT,"pl_hook"));
  if(!pin||!hook){log("subject unavailable pin=%d hook=%d",pin!=nullptr,hook!=nullptr);return;}
  bool access=words(im,position_rva,position_words)&&words(im,bounds_rva,bounds_words)&&words(im,category_rva,category_words)&&words(im,type_rva,type_words);
  bool normal=access&&words(im,normal_rva,normal_words),alt=access&&words(im,alternate_rva,alternate_words);
  for(unsigned i=0;i<5;++i){
   normal=normal&&words(im,normal_calls[i]-4,normal_edges[i])&&branch_target(normal_calls[i],normal_edges[i][1])==normal_rva;
   alt=alt&&words(im,alternate_calls[i]-4,alternate_edges[i])&&branch_target(alternate_calls[i],alternate_edges[i][1])==alternate_rva;
  }
  log("subject actor_proof normal=%d alternate=%d accessors=%d",normal,alt,access);
  if(normal&&attach(hook,base+normal_rva,&actor<0>,actors[0],"actor_normal",log))mask.fetch_or(1);
  if(alt&&attach(hook,base+alternate_rva,&actor<1>,actors[1],"actor_alternate",log))mask.fetch_or(2);
  installBlock<0>(im,hook,log);installBlock<1>(im,hook,log);installBlock<2>(im,hook,log);
  installBlock<3>(im,hook,log);installBlock<4>(im,hook,log);installBlock<5>(im,hook,log);installBlock<6>(im,hook,log);
  log("subject coverage mask=%u beacon=owned_by_osmium_if_installed draw_geometry_correlation=unresolved",mask.load());
  enabled.store(mask.load()!=0,std::memory_order_release);
 }
 VitaSubjectStats snapshot(unsigned route)const{
  if(route>=N)return {};
  auto& c=counters[route];return {route,(mask.load()>>route)&1u,c.calls.load(),c.accepted.load(),c.samples.load(),c.valid.load(),c.reject.load()};
 }
 void drain(Log log){
  for(unsigned i=0;i<N;++i){auto s=snapshot(i);if(!s.installed)continue;
   log("subject totals route=%u name=%s calls=%llu eligible=%llu samples=%llu valid=%llu rejected=%llu",i,i==0?"actor_normal":i==1?"actor_alternate":block_proofs[i-2].name,(unsigned long long)s.calls,(unsigned long long)s.eligible,(unsigned long long)s.samples,(unsigned long long)s.valid,(unsigned long long)s.rejected);
  }
  std::array<Sample,32> q{};unsigned n=0;{std::lock_guard<std::mutex> lock(mutex);q=queue;n=size;size=0;}
  for(unsigned i=0;i<n;++i){auto& s=q[i];if(s.status==1)
   log("subject sample route=%u category_mask=%u evidence=actor_position_aabb pos=%.3f,%.3f,%.3f min=%.3f,%.3f,%.3f max=%.3f,%.3f,%.3f",s.route,s.category,s.position[0],s.position[1],s.position[2],s.bounds[0],s.bounds[1],s.bounds[2],s.bounds[3],s.bounds[4],s.bounds[5]);
   else log("subject sample route=%u evidence=%s",s.route,s.status==2?"block_renderer_vtable":"rejected");
  }
  if(drops.load())log("subject queue_dropped=%llu",(unsigned long long)drops.load());
 }
};
inline SemanticObserver* SemanticObserver::instance=nullptr;
}
