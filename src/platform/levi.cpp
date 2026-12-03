#include <pl/Mod.hpp>
#include "osmium/selftest.h"
#include "osmium/api.h"
#include <android/log.h>
#include <link.h>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
namespace {
struct Modules {bool minecraft=false,egl=false,gles=false;};
int inspect(dl_phdr_info* info,size_t,void* opaque){
    auto& m=*static_cast<Modules*>(opaque);
    const char* path=info->dlpi_name;
    if(!path)return 0;
    const char* slash=std::strrchr(path,'/');
    const char* base=slash?slash+1:path;
    if(std::strcmp(base,"libminecraftpe.so")==0)m.minecraft=true;
    if(std::strcmp(base,"libEGL.so")==0)m.egl=true;
    if(std::strcmp(base,"libGLESv2.so")==0||std::strcmp(base,"libGLESv3.so")==0)m.gles=true;
    return 0;
}
void emit(const char* phase,const std::filesystem::path& dir,uint32_t tests){
    Modules m;dl_iterate_phdr(inspect,&m);
    // Current context is thread-specific. Absence during lifecycle is normal.
    const int context=osmium_probe_gles();
    __android_log_print(ANDROID_LOG_INFO,"Osmium","1.0 phase=%s selftest=%u/15 minecraft=%d egl=%d gles=%d current_context=%d live_optimizations=0",
        phase,tests,int(m.minecraft),int(m.egl),int(m.gles),context);
    std::error_code ec;std::filesystem::create_directories(dir,ec);
    if(ec){__android_log_print(ANDROID_LOG_WARN,"Osmium","Cannot create diagnostics directory");return;}
    std::ofstream out(dir/"first-test.txt",std::ios::app);
    if(!out){__android_log_print(ANDROID_LOG_WARN,"Osmium","Cannot write diagnostics");return;}
    out<<"version=1.0 phase="<<phase<<" selftest_mask="<<tests
       <<" minecraft="<<m.minecraft<<" egl="<<m.egl<<" gles="<<m.gles
       <<" current_context="<<context<<" live_optimizations=0\n";
}
class OsmiumLevi {
    std::filesystem::path dir;
    uint32_t tests=0;
public:
    static OsmiumLevi& instance(){static OsmiumLevi mod;return mod;}
    bool load(pl::mod::ModContext& c) noexcept {
        try {
            dir=c.dataDir();
            tests=osmium_selftest();
            emit("load",dir,tests);
            return tests==OSMIUM_TEST_ALL;
        }catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","load failed");return false;}
    }
    bool enable() noexcept {
        try{emit("enable",dir,tests);return tests==OSMIUM_TEST_ALL;}
        catch(...){return false;}
    }
    bool disable() noexcept {
        try{emit("disable",dir,tests);}catch(...){}
        return true;
    }
    bool unload() noexcept {
        try{emit("unload",dir,tests);}catch(...){}
        return true;
    }
};
}
PL_REGISTER_MOD(OsmiumLevi,OsmiumLevi::instance());
