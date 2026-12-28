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
 // Call-scoped references only. A nested preview restores the previous view.
 struct View {void* subject;void* context;int type;uintptr_t caller;};
 inline static thread_local View* current=nullptr;
 struct Restore {View* previous;~Restore(){current=previous;}};
 using World=void(*)(void*,void*,void*,uint32_t);
 using Type=int(*)(void*);
 World worldOriginal=nullptr;
 Block renderOriginal=nullptr;
 Type typeOriginal=nullptr;
 struct Row {std::atomic<uint64_t> calls{0},bands[4]{};};
 Row rows[5][5]{};
 std::atomic<uint64_t> otherCaller{0},differentOwner{0},chestBands[4]{},chestSamples{0};
 struct Site {std::atomic<uintptr_t> offset{0};std::atomic<uint64_t> calls{0},sheep{0};};
 Site sites[16]{};
 void site(const View& v){
  if(!v.caller||v.caller>=0x13893750)return;
  for(auto& r:sites){
   uintptr_t key=r.offset.load();
   if(!key&&r.offset.compare_exchange_strong(key,v.caller))key=v.caller;
   if(key==v.caller){++r.calls;if(v.type==4877)++r.sheep;return;}
  }
 }
 bool chestProof=false;
 void observe(unsigned route,const View& v){
  auto& row=rows[route][subject_group(v.type)];
  auto n=row.calls.fetch_add(1,std::memory_order_relaxed);
  if(n%31)return;
  void *pos=nullptr,*storage=nullptr;
  float xyz[3]{},eye[3]{};
  unsigned band=3;
  if(v.subject&&v.context&&read(v.subject,0x230,pos)&&pos&&read(pos,0,xyz)&&
     read(v.context,0xa8,storage)&&storage&&read(storage,0x2c,eye))band=distance_band(xyz,eye);
  ++row.bands[band];
 }
 static __attribute__((noinline)) int naturalType(void* subject){
  auto* o=instance;
  if(!o||!o->typeOriginal)return 0;
  int t=o->typeOriginal(subject);
  auto* v=current;
  if(v&&subject&&v->subject==subject){
   auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)))-o->base;
   if(pc==0xa0ff284||pc==0x9861b30||pc==0xa119670||pc==0xa119680||pc==0xa119908)v->type=t;
  }
  return t;
 }
 static __attribute__((noinline)) void world(void* a,void* ctx,void* subject,uint32_t flags){
  auto* o=instance;if(!o||!o->worldOriginal)return;
  auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)))-o->base;
  Restore restore{current};
  View v{subject,ctx,0,pc};
  current=o->enabled.load()&&pc==0xadb6340&&flags==0?&v:nullptr;
  o->worldOriginal(a,ctx,subject,flags);
  if(current==&v)o->observe(0,v);
 }
 static __attribute__((noinline)) void render(void* a,void* ctx,void* packet){
  auto* o=instance;if(!o||!o->renderOriginal)return;
  auto pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)))-o->base;
  Restore restore{current};
  View v{nullptr,ctx,0,pc};
  if(o->enabled.load()&&packet&&read(packet,0,v.subject)&&v.subject){
   if(current&&current->subject==v.subject)v.type=current->type;
   current=&v;
  }else current=nullptr;
  o->renderOriginal(a,ctx,packet);
  if(current==&v){
   o->site(v);
   o->observe(pc==0xa0ff3e0?1:2,v);
   if(pc!=0xa0ff3e0)++o->otherCaller;
  }
 }
 void report(Log log){
  for(auto& r:sites)if(r.calls.load())log("visibility renderer_return_rva=0x%llx calls=%llu sheep=%llu",(unsigned long long)r.offset.load(),(unsigned long long)r.calls.load(),(unsigned long long)r.sheep.load());
  const char* routes[]={"world","render_dispatch","render_other","normal","alternate"};
  const char* groups[]={"sheep","item","player","other","unknown"};
  for(unsigned i=0;i<5;++i)for(unsigned j=0;j<5;++j){
   auto& r=rows[i][j];if(!r.calls.load())continue;
   log("visibility route=%s kind=%s calls=%llu sampled_le24=%llu sampled_24to48=%llu sampled_gt48=%llu invalid=%llu",routes[i],groups[j],(unsigned long long)r.calls.load(),(unsigned long long)r.bands[0].load(),(unsigned long long)r.bands[1].load(),(unsigned long long)r.bands[2].load(),(unsigned long long)r.bands[3].load());
  }
  log("visibility unmatched_pass=%llu other_renderer_calls=%llu chest_transform_samples=%llu magnitude_le24=%llu magnitude_24to48=%llu magnitude_gt48=%llu invalid=%llu space=unconfirmed",(unsigned long long)differentOwner.load(),(unsigned long long)otherCaller.load(),(unsigned long long)chestSamples.load(),(unsigned long long)chestBands[0].load(),(unsigned long long)chestBands[1].load(),(unsigned long long)chestBands[2].load(),(unsigned long long)chestBands[3].load());
 }
 template<unsigned I>static __attribute__((noinline)) void actor(void* a,void* b,void* pass,void* d,void* subject){
  auto* o=instance;if(!o||!o->actors[I])return;
  if(o->enabled.load(std::memory_order_acquire)){
   auto& c=o->counters[I];++c.calls;
   uintptr_t pc=reinterpret_cast<uintptr_t>(__builtin_extract_return_addr(__builtin_return_address(0)));
   const auto& sites=I?alternate_calls:normal_calls;bool exact=false;
   if(pc>=o->base)for(auto r:sites)if(pc-o->base==r+4)exact=true;
   if(exact&&a&&b&&pass&&subject){
    if(current&&current->subject==subject)o->observe(3+I,*current);
    else ++o->differentOwner;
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
     if(read(renderer,0,table)&&table==o->base+block_proofs[I].table){s.status=2;++c.valid;
      if constexpr(I==2){
       if(o->chestProof){
        void* offset=nullptr;float xyz[3]{},zero[3]{};
        unsigned band=read(payload,24,offset)&&offset&&read(offset,0,xyz)?distance_band(xyz,zero):3;
        ++o->chestBands[band];++o->chestSamples;
       }
      }}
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
  constexpr uint32_t wf58b9c8[]={0xa9bf7bfd,0x910003fd,0xf9400809,0x5294832a,0x72a9ed6a,0xa943a12b,0xcb0b0108,0xd343fd08,0x51000508,0x8a0a010c,0xb9401808,0x8b0c0d6b,0xf940292c,0xf940016b,0xb100057f,0x54000460,0x8b0b158b,0xb940096d,0x6b0a01bf,0x54ffff41,0xf9402d29,0xeb09017f,0x54000380,0xf9400969,0xb4000349,0xa940b12a,0xd34b450b,0xcb0a018c,0xeb8c0d7f,0x540002a2,0xf86b794a,0xb400026a,0x9240450b,0x120e3508,0x9240296b,0xb86b794a,0x321f43eb,0x4a080148,0x6b0b011f,0x54000168,0xd344fd48,0xf9402929,0x927d2908,0xf8686928,0xb40000c8,0x92404549,0x92401929,0xb8697900,0xa8c17bfd,0xd65f03c0,0x9618f29f};
  constexpr uint32_t wa100cb4[]={0xd10243ff,0x6d032beb,0x6d0423e9,0xa9057bfd,0xf90033f7,0xa90757f6,0xa9084ff4,0x910143fd,0xd53bd057,0xaa0103f5,0xaa0003f6,0xf94016e8,0xaa0103e0,0xaa0203e1,0x2a0303f3,0xaa0203f4};
  constexpr uint32_t wadb632c[]={0xf9402fe0,0xf9400282,0xaa1303e1,0x2a1f03e3,0x97cd2a5e,0x35fffc15};
  constexpr uint32_t wa1190f0[]={0xd10543ff,0xfd0063ec,0x6d0d2beb,0x6d0e23e9,0xa90f7bfd,0xa9106ffc,0xa91167fa,0xa9125ff8,0xa91357f6,0xa9144ff4,0x9103c3fd,0xd53bd048,0xaa0203f3,0xaa0103f4,0xf90003e8,0xaa0003f5};
  constexpr uint32_t wa119180[]={0xf9400276};
  constexpr uint32_t wa29e9f0[]={0xf9405408,0x9100b100,0xd65f03c0};
  constexpr uint32_t wa0ff3c8[]={0xf9400308,0xf9400d08,0x910003e2,0xaa1803e0,0xaa1403e1,0xd63f0100};
  constexpr uint32_t w9fb054c[]={0xa9406277,0xaa0003f5,0xf9400e7c,0xf9401a7b};
  constexpr uint32_t w9fb067c[]={0x2d400782,0x1e220320,0x2d401404,0x2d419810,0xbd400b83,0xbd400807};
  bool ready=access&&words(im,0xf58b9c8,wf58b9c8)&&words(im,0xa100cb4,wa100cb4)&&words(im,0xadb632c,wadb632c)&&words(im,0xa1190f0,wa1190f0)&&words(im,0xa119180,wa119180)&&words(im,0xa29e9f0,wa29e9f0)&&words(im,0xa0ff3c8,wa0ff3c8);
  constexpr uint32_t edgea0ff280[]={0x955231d2};ready=ready&&words(im,0xa0ff280,edgea0ff280);
  constexpr uint32_t edge9861b2c[]={0x9574a7a7};ready=ready&&words(im,0x9861b2c,edge9861b2c);
  constexpr uint32_t edgea11966c[]={0x9551c8d7};ready=ready&&words(im,0xa11966c,edgea11966c);
  constexpr uint32_t edgea11967c[]={0x9551c8d3};ready=ready&&words(im,0xa11967c,edgea11967c);
  constexpr uint32_t edgea119904[]={0x9551c831};ready=ready&&words(im,0xa119904,edgea119904);
  chestProof=words(im,0x9fb054c,w9fb054c)&&words(im,0x9fb067c,w9fb067c);
  log("visibility proof=%d chest_transform_proof=%d observation_only=1",int(ready),int(chestProof));
  if(ready&&attach(hook,base+type_rva,&naturalType,typeOriginal,"natural_type",log)){
   if(attach(hook,base+0xa1190f0,&render,renderOriginal,"actor_renderer",log))mask.fetch_or(1u<<9);
   if(attach(hook,base+0xa100cb4,&world,worldOriginal,"world_list",log))mask.fetch_or(1u<<10);
  }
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
  report(log);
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
