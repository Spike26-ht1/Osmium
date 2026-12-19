// Vita original, process-local diagnostic observations. Public GLES observers forward draws unchanged.
#include <pl/legacy/LegacyMod.h>
#include "vita_api.h"
#include "events.hpp"
#include "geometry.hpp"
#include "terrain_observer.hpp"
#include "semantic_observer.hpp"
#include <android/log.h>
#include <link.h>
#include <dlfcn.h>
#include <elf.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstddef>
#include <cstdint>
#include <string>
#include <mutex>
#include <thread>
#include <condition_variable>
#include <chrono>
#include <algorithm>
#include <map>
#include <array>
#include <vector>

extern "C" uint32_t vita_symbol_catalog_export(const char*,const char*,const char*);
extern "C" uint32_t vita_catalog_export(const char*,const char*,const char*);

#define VITA_EXPORT extern "C" __attribute__((visibility("default")))

namespace {
constexpr char kExpected[]="fe42af0577971740c92ff18cd32978ef4287d824";
constexpr char kTag[]="VitaAPI";
constexpr size_t kMaxNote=65536;
std::mutex lifecycle, stateMutex;
std::condition_variable wake;
std::thread worker;
bool loaded=false, stopping=false;
VitaGameIdentity identity{};
vita::Batch pending;
bool accepting=false;
std::chrono::steady_clock::time_point epoch;
VitaSymbolObservation symbols[5]{};
std::string logPath;
FILE* logFile=nullptr;

void writeLog(const char* fmt, ...) {
    char line[1024]{};
    va_list ap; va_start(ap,fmt);
    vsnprintf(line,sizeof line,fmt,ap); va_end(ap);
    __android_log_print(ANDROID_LOG_INFO,kTag,"%s",line);
    if(logFile){fprintf(logFile,"%s\n",line); fflush(logFile);}
}

bool ensureDir(const std::string& dir){
    if(dir.empty() || dir[0]!='/')return false;
    if(mkdir(dir.c_str(),0700)==0)return true;
    struct stat s{}; return lstat(dir.c_str(),&s)==0 && S_ISDIR(s.st_mode);
}

// Ask Android for this application's media directory; never guess a package name.
std::string externalMedia(JavaVM* vm) {
    if(!vm)return {};
    JNIEnv* e=nullptr; bool attached=false;
    jint s=vm->GetEnv(reinterpret_cast<void**>(&e),JNI_VERSION_1_6);
    if(s==JNI_EDETACHED){if(vm->AttachCurrentThread(&e,nullptr)!=JNI_OK)return {}; attached=true;}
    else if(s!=JNI_OK)return {};
    std::string result;
    if(e->PushLocalFrame(16)==0){
        do {
            jclass activity=e->FindClass("android/app/ActivityThread");
            if(!activity||e->ExceptionCheck())break;
            jmethodID current=e->GetStaticMethodID(activity,"currentApplication","()Landroid/app/Application;");
            if(!current||e->ExceptionCheck())break;
            jobject app=e->CallStaticObjectMethod(activity,current);
            if(!app||e->ExceptionCheck())break;
            jclass cls=e->GetObjectClass(app);
            if(!cls||e->ExceptionCheck())break;
            jmethodID method=e->GetMethodID(cls,"getExternalMediaDirs","()[Ljava/io/File;");
            if(!method||e->ExceptionCheck())break;
            auto dirs=static_cast<jobjectArray>(e->CallObjectMethod(app,method));
            if(!dirs||e->ExceptionCheck())break;
            const jsize n=e->GetArrayLength(dirs);
            for(jsize i=0;i<n;++i){
                jobject file=e->GetObjectArrayElement(dirs,i);
                if(e->ExceptionCheck())break;
                if(!file)continue;
                jclass fcls=e->GetObjectClass(file);
                if(!fcls||e->ExceptionCheck())break;
                jmethodID path=e->GetMethodID(fcls,"getAbsolutePath","()Ljava/lang/String;");
                if(!path||e->ExceptionCheck())break;
                auto jpath=static_cast<jstring>(e->CallObjectMethod(file,path));
                if(!jpath||e->ExceptionCheck())break;
                const char* chars=e->GetStringUTFChars(jpath,nullptr);
                if(!chars||e->ExceptionCheck())break;
                result=chars; e->ReleaseStringUTFChars(jpath,chars);
                if(!result.empty())break;
                e->DeleteLocalRef(jpath);e->DeleteLocalRef(fcls);e->DeleteLocalRef(file);
            }
        }while(false);
        if(e->ExceptionCheck())e->ExceptionClear();
        e->PopLocalFrame(nullptr);
    }else if(e->ExceptionCheck())e->ExceptionClear();
    if(attached)vm->DetachCurrentThread();
    return result;
}
std::string chooseLog(JavaVM* vm, const PLModInfo* info) {
    auto base=externalMedia(vm);
    if(!base.empty() && ensureDir(base) && ensureDir(base+"/VitaAPI") && ensureDir(base+"/VitaAPI/logs"))
        return base+"/VitaAPI/logs/vita-runtime.log";
    if(info && info->size>=offsetof(PLModInfo,mod_root_path)+sizeof(info->mod_root_path) && info->mod_root_path){
        base=info->mod_root_path;
        if(ensureDir(base) && ensureDir(base+"/logs"))return base+"/logs/vita-runtime.log";
    }
    return {};
}
bool safeAdd(uintptr_t a,uintptr_t b,uintptr_t& out){
    if(b>UINTPTR_MAX-a)return false;
    out=a+b;return true;
}
bool readable(const dl_phdr_info& obj, uintptr_t start,size_t size){
    uintptr_t end=0;if(!safeAdd(start,size,end))return false;
    for(size_t i=0;i<obj.dlpi_phnum;++i){
        const auto& p=obj.dlpi_phdr[i];
        uintptr_t b=0,e=0;
        if(p.p_type==PT_LOAD && (p.p_flags&PF_R) &&
           safeAdd(obj.dlpi_addr,p.p_vaddr,b) && safeAdd(b,p.p_memsz,e) && start>=b && end<=e)return true;
    }
    return false;
}
std::string findBuildId(const dl_phdr_info& obj) {
    if(!obj.dlpi_phdr)return {};
    for(size_t i=0;i<obj.dlpi_phnum;++i){
        const auto& p=obj.dlpi_phdr[i];
        uintptr_t addr=0;
        if(p.p_type!=PT_NOTE || p.p_filesz>kMaxNote || !safeAdd(obj.dlpi_addr,p.p_vaddr,addr) || !readable(obj,addr,p.p_filesz))continue;
        const auto* data=reinterpret_cast<const unsigned char*>(addr);
        const size_t n=p.p_filesz;
        size_t at=0;
        while(n-at>=12){
            uint32_t name=0,desc=0,type=0;
            memcpy(&name,data+at,4);memcpy(&desc,data+at+4,4);memcpy(&type,data+at+8,4);
            at+=12;
            const uint64_t a=(uint64_t(name)+3)&~uint64_t(3);
            const uint64_t b=(uint64_t(desc)+3)&~uint64_t(3);
            if(a>n-at || b>n-at-a)break;
            if(type==NT_GNU_BUILD_ID && name==4 && desc>0 && desc<=64 && memcmp(data+at,"GNU",4)==0){
                static constexpr char hex[]="0123456789abcdef";
                std::string id;id.reserve(desc*2);
                for(size_t j=0;j<desc;++j){auto c=data[at+a+j];id+=hex[c>>4];id+=hex[c&15];}
                return id;
            }
            at+=a+b;
        }
    }
    return {};
}
struct Observation{
    unsigned libraries=0, games=0;
    bool allocator=false, preloader=false;
    std::string build, path;
};
const char* baseName(const char* path){
    if(!path)return "";
    const char* slash=strrchr(path,'/');
    return slash?slash+1:path;
}
int visit(dl_phdr_info* obj,size_t,void* opaque){
    if(!obj || !opaque || !obj->dlpi_phdr)return 0;
    auto& obs=*static_cast<Observation*>(opaque);
    ++obs.libraries;
    const char* name=baseName(obj->dlpi_name);
    if(strcmp(name,"libminecraftpe.so")==0){++obs.games;obs.build=findBuildId(*obj);obs.path=obj->dlpi_name?obj->dlpi_name:"";}
    if(strcmp(name,"libMallocRedirect.so")==0)obs.allocator=true;
    if(strcmp(name,"libpreloader.so")==0)obs.preloader=true;
    return 0;
}

struct ModuleRecord { std::string name, build; uintptr_t base; unsigned segments; };
struct Inventory { std::vector<ModuleRecord> records; bool truncated=false; };
int inventoryVisit(dl_phdr_info* obj,size_t,void* data){
    if(!obj || !data || !obj->dlpi_phdr)return 0;
    auto& inventory=*static_cast<Inventory*>(data);
    if(inventory.records.size()>=1024){inventory.truncated=true;return 1;}
    try {
        unsigned segments=0;
        for(size_t i=0;i<obj->dlpi_phnum;++i)if(obj->dlpi_phdr[i].p_type==PT_LOAD)++segments;
        inventory.records.push_back({baseName(obj->dlpi_name),findBuildId(*obj),obj->dlpi_addr,segments});
        return 0;
    }catch(...){inventory.truncated=true;return 1;}
}
using ModuleMap=std::map<std::string,ModuleRecord>;
void inventoryChanges(ModuleMap& previous){
    Inventory inventory;
    dl_iterate_phdr(inventoryVisit,&inventory);
    ModuleMap current;
    for(const auto& record:inventory.records){
        const auto key=record.name+"@"+std::to_string(record.base);
        current.emplace(key,record);
        if(!previous.count(key))
            writeLog("module action=observed name=%s base=%p build_id=%s load_segments=%u",
                record.name.c_str(),reinterpret_cast<void*>(record.base),
                record.build.empty()?"unavailable":record.build.c_str(),record.segments);
    }
    if(!inventory.truncated){
        for(const auto& entry:previous)if(!current.count(entry.first))
            writeLog("module action=no_longer_observed name=%s base=%p",
                entry.second.name.c_str(),reinterpret_cast<void*>(entry.second.base));
        previous=std::move(current);
    }
    writeLog("inventory count=%zu truncated=%d; snapshot_only=1",inventory.records.size(),inventory.truncated);
}

void auditSymbols(){
    // Observe existing loader scope only; never load a library or call a target.
    const char* names[]={"eglSwapBuffers","eglGetCurrentContext","glViewport","glScissor","glTexImage2D"};
    for(unsigned id=0;id<5;++id){
        const char* name=names[id];
        dlerror();
        void* address=dlsym(RTLD_DEFAULT,name);
        const char* error=dlerror();
        Dl_info owner{};
        const bool found=!error && address && dladdr(address,&owner)!=0;
        VitaSymbolObservation result{};
        result.state=found?2:1;
        if(found)snprintf(result.owner,sizeof(result.owner),"%s",baseName(owner.dli_fname));
        {std::lock_guard<std::mutex> lock(stateMutex);symbols[id]=result;}
        writeLog("symbol name=%s found=%d address=%p owner=%s ABI_verified=0 hook_installed=0",
                 name,found,found?address:nullptr,found?baseName(owner.dli_fname):"unavailable");
    }
}
vita::SemanticObserver subjects;
vita::TerrainObserver terrain;
std::array<VitaMeshSummary,32> meshPending{};
unsigned meshCount=0,meshDropped=0;
void drainMeshes(){
 std::array<VitaMeshSummary,32> items{};unsigned count=0,dropped=0;
 {std::lock_guard<std::mutex> lock(stateMutex);items=meshPending;count=meshCount;dropped=meshDropped;meshCount=meshDropped=0;}
 if(dropped)writeLog("mesh dropped=%u",dropped);
 for(unsigned i=0;i<count;++i){
  const auto& m=items[i];
  writeLog("mesh producer_tag=%u vertices=%u triangles=%u degenerate=%u normals_px=%u nx=%u py=%u ny=%u pz=%u nz=%u other=%u bounds_min=%.4f,%.4f,%.4f bounds_max=%.4f,%.4f,%.4f",
   m.kind,m.vertices,m.triangles,m.degenerate,m.axis_triangles[0],m.axis_triangles[1],m.axis_triangles[2],m.axis_triangles[3],m.axis_triangles[4],m.axis_triangles[5],m.other_triangles,
   m.min_xyz[0],m.min_xyz[1],m.min_xyz[2],m.max_xyz[0],m.max_xyz[1],m.max_xyz[2]);
 }
}
void installSubjects(){
 struct Match{dl_phdr_info image{};unsigned count=0;} m;
 dl_iterate_phdr([](dl_phdr_info* obj,size_t,void* opaque)->int{
  if(!obj||!obj->dlpi_phdr||strcmp(baseName(obj->dlpi_name),"libminecraftpe.so")||findBuildId(*obj)!=kExpected)return 0;
  auto& found=*static_cast<Match*>(opaque);found.image=*obj;++found.count;return 0;
 },&m);
 if(m.count==1){subjects.install(m.image,writeLog);terrain.install(m.image,writeLog);}
 else writeLog("subject unavailable reason=identity_or_ambiguity");
}
void observe(){
    Observation obs;
    dl_iterate_phdr(visit,&obs);
    VitaGameIdentity next{};
    if(obs.games==1&&!obs.build.empty()){
        next.state=obs.build==kExpected?VITA_GAME_KNOWN_BUILD:VITA_GAME_OBSERVED;
        memcpy(next.build_id,obs.build.data(),std::min(obs.build.size(),sizeof(next.build_id)-1));
    }
    {std::lock_guard<std::mutex> lock(stateMutex);identity=next;}
    writeLog("runtime modules=%u games=%u build_id=%s state=%u allocator_present=%d preloader_present=%d",
             obs.libraries,obs.games,next.build_id[0]?next.build_id:"unavailable",next.state,obs.allocator,obs.preloader);
    writeLog("registries: private_game_hooks=subject_observation_only interface_calls=0");
}

void exportCatalog(){
    Observation obs;
    dl_iterate_phdr(visit,&obs);
    if(obs.games!=1 || obs.build.empty() || logPath.empty()){
        writeLog("catalog status=unavailable reason=identity_or_log_directory");return;
    }
    const auto slash=logPath.find_last_of('/');
    if(slash==std::string::npos)return;
    const std::string dir=logPath.substr(0,slash);
    std::string input=obs.path;
    struct stat st{};
    if(input.empty() || stat(input.c_str(),&st)!=0 || !S_ISREG(st.st_mode)){
        input=dir+"/libminecraftpe.so";
        writeLog("catalog source=fallback requires_matching_build=1");
    }
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const std::string output=dir+"/vita-classes-"+obs.build+"-"+std::to_string(stamp)+".tsv";
    writeLog("catalog phase=start build_id=%s",obs.build.c_str());
    const auto status=vita_catalog_export(input.c_str(),obs.build.c_str(),output.c_str());
    const std::string symbolOutput=dir+"/vita-symbols-"+obs.build+"-"+std::to_string(stamp)+".tsv";
    const auto symbolStatus=vita_symbol_catalog_export(input.c_str(),obs.build.c_str(),symbolOutput.c_str());
    writeLog("symbol_catalog status=%u output=%s evidence=elf_file",symbolStatus,symbolStatus==0?symbolOutput.c_str():"none");
    writeLog("catalog phase=complete status=%u output=%s; 0=success 1=argument 2=missing_file 3=permission 4=exists 5=ELF_or_build_mismatch 6=IO 7=panic",
             status,status==0?output.c_str():"none");
}

vita::Rates osmiumRates;
void drainEvents(bool finish){
    vita::Batch batch;
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        if(finish)accepting=false;
        batch=pending;pending={};
    }
    for(unsigned i=0;i<batch.size;++i){
        const auto& s=batch.items[i];
        double rate=0;
        if(s.source==1 && osmiumRates.update(s,rate)){
            writeLog("event=swap_interval source=1 elapsed_ms=%llu swaps_per_second=%.3f screens_seen=%u cap_at_end=%d requested_scale_at_end=%d",
                (unsigned long long)s.time_ms,rate,s.screens,s.cap,s.scale);
        }
        writeLog("event=graphics_sample source=%u elapsed_ms=%llu swaps=%llu failed_swaps=%llu hook_mask=%u",
            s.source,(unsigned long long)s.time_ms,(unsigned long long)s.swaps,(unsigned long long)s.failed,s.mask);
    }
    if(osmiumRates.intervals && (finish || batch.size)){
        const auto& r=osmiumRates;
        writeLog("event=graphics_summary source=1 final=%d intervals=%u mean_sps=%.3f lowest_interval_sps=%.3f low_start_ms=%llu low_end_ms=%llu failure_delta=%llu resets=%u",
          finish,r.intervals,r.mean(),r.low,(unsigned long long)r.worst_start,(unsigned long long)r.worst_end,(unsigned long long)r.failures,r.resets);
    }
    if(batch.dropped)writeLog("event=overflow dropped=%u",batch.dropped);
}
void monitor(){
    osmiumRates={};
    try {
        observe();
        auditSymbols();
        installSubjects();
        writeLog("geometry GLES observer disabled reason=no_draw_callbacks_in_0.8_device_test");
        exportCatalog();
        ModuleMap modules;
        inventoryChanges(modules);
        writeLog("coverage symbols=elf_catalog classes=offline_candidates events=mod_graphics_only gfx_resources=native_vertex_and_cpu_mesh_pack_observation semantic_identity=subject_routes_not_draw_correlation");
        const auto started=epoch;
        for(unsigned i=0;i<120;++i){
            {std::lock_guard<std::mutex> lock(stateMutex);if(stopping)break;}
            if(i>0 && i%6==0){inventoryChanges(modules);auditSymbols();}
            drainEvents(false);
            subjects.drain(writeLog);terrain.drain(writeLog);drainMeshes();
            const auto m=vita_memory_snapshot();
            struct timespec cpu{};
            const bool cpuOk=clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&cpu)==0;
            const auto ms=cpuOk?uint64_t(cpu.tv_sec)*1000+uint64_t(cpu.tv_nsec)/1000000:0;
            const auto elapsed=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-started).count();
            writeLog("sample=%u elapsed_ms=%lld valid=%u process_rss_kib=%llu process_virtual_kib=%llu threads=%llu cpu_valid=%d process_cpu_ms=%llu",
                     i,(long long)elapsed,m.valid,(unsigned long long)m.rss_kib,(unsigned long long)m.virtual_kib,(unsigned long long)m.threads,cpuOk,(unsigned long long)ms);
            std::unique_lock<std::mutex> lock(stateMutex);
            if(wake.wait_for(lock,std::chrono::seconds(5),[]{return stopping;}))break;
            if(identity.state==0){lock.unlock();observe();installSubjects();}
        }
        subjects.disable();terrain.disable();subjects.drain(writeLog);terrain.drain(writeLog);
        drainEvents(true);drainMeshes();
        writeLog("monitor stopped");
    }catch(...){subjects.disable();terrain.disable();drainEvents(true);writeLog("monitor error; disabled");}
}
void stop(){
    subjects.disable();terrain.disable();
    {std::lock_guard<std::mutex> lock(stateMutex); stopping=true;}
    wake.notify_all();
    if(worker.joinable())worker.join();
    {std::lock_guard<std::mutex> lock(stateMutex);identity={};for(auto& symbol:symbols)symbol={};}
}
}
VITA_EXPORT VitaSubjectStats vita_subject_stats_v1(uint32_t route){return subjects.snapshot(route);}
VITA_EXPORT uint32_t vita_analyze_mesh_v1(uint32_t kind,const float* xyz,uint32_t vertices,const uint32_t* indices,uint32_t index_count,VitaMeshSummary* out){
    if(!out)return 0;
    VitaMeshSummary local{};bool ok=vita::analyze_mesh(kind,xyz,vertices,indices,index_count,local);
    *out=ok?local:VitaMeshSummary{};
    if(ok){std::lock_guard<std::mutex> guard(stateMutex);if(accepting&&!stopping){
        if(meshCount<meshPending.size())meshPending[meshCount++]=local;else if(meshDropped<UINT32_MAX)++meshDropped;
    }}
    return ok?1:0;
}
VITA_EXPORT uint32_t vita_submit_graphics_v1(uint32_t source,uint64_t swaps,uint64_t failed,uint32_t mask){
    return vita_submit_graphics_v2(source,swaps,failed,mask,0,-1,-1);
}
VITA_EXPORT uint32_t vita_submit_graphics_v2(uint32_t source,uint64_t swaps,uint64_t failed,uint32_t mask,uint32_t screens,int32_t cap,int32_t scale){
    std::lock_guard<std::mutex> lock(stateMutex);
    if(!accepting||stopping||!source)return 0;
    const auto now=std::chrono::steady_clock::now();
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(now-epoch).count();
    return pending.push({source,static_cast<uint64_t>(ms),swaps,failed,mask,screens,cap,scale})?1:0;
}
VITA_EXPORT VitaSymbolObservation vita_symbol_observation(uint32_t id){
    std::lock_guard<std::mutex> lock(stateMutex);
    return id<5?symbols[id]:VitaSymbolObservation{};
}
VITA_EXPORT VitaGameIdentity vita_game_identity(){
    std::lock_guard<std::mutex> lock(stateMutex);return identity;
}
VITA_EXPORT bool PLMod_Load(JavaVM* vm,const PLModInfo* info){
    std::lock_guard<std::mutex> lock(lifecycle);
    if(loaded)return true;
    try {
        logPath=chooseLog(vm,info);
        if(!logPath.empty())logFile=fopen(logPath.c_str(),"w");
        loaded=true;writeLog("Vita API 0.11.0 ABI %u; load; log=%s",vita_api_version(),logFile?logPath.c_str():"logcat only");
        return true;
    }catch(...){return false;}
}
VITA_EXPORT bool PLMod_Enable(){
    std::lock_guard<std::mutex> lock(lifecycle);
    if(!loaded)return false;
    if(worker.joinable())return true;
    {std::lock_guard<std::mutex> state(stateMutex);stopping=false;epoch=std::chrono::steady_clock::now();pending={};meshCount=meshDropped=0;accepting=true;}
    try {worker=std::thread(monitor);return true;}catch(...){std::lock_guard<std::mutex> state(stateMutex);accepting=false;return false;}
}
VITA_EXPORT bool PLMod_Disable(){
    std::lock_guard<std::mutex> lock(lifecycle);stop();return true;
}
VITA_EXPORT bool PLMod_Unload(){
    std::lock_guard<std::mutex> lock(lifecycle);stop();writeLog("unload");
    if(logFile){fclose(logFile);logFile=nullptr;}loaded=false;return true;
}
