#include <pl/Mod.hpp>
#include "osmium/selftest.h"
#include "osmium/api.h"
#include "storage.h"
#include "menu.h"
#include <android/log.h>
#include <link.h>
#include <cstring>
#include <filesystem>
#include <sstream>
namespace {
struct Modules {bool minecraft=false,egl=false,gles=false;};
int inspect(dl_phdr_info* i,size_t,void* o){
    auto& m=*static_cast<Modules*>(o);const char* p=i->dlpi_name;if(!p)return 0;
    const char* slash=std::strrchr(p,'/');const char* b=slash?slash+1:p;
    if(std::strcmp(b,"libminecraftpe.so")==0)m.minecraft=true;
    if(std::strcmp(b,"libEGL.so")==0)m.egl=true;
    if(std::strcmp(b,"libGLESv2.so")==0||std::strcmp(b,"libGLESv3.so")==0)m.gles=true;return 0;
}
class OsmiumLevi {
    JavaVM* vm=nullptr;std::filesystem::path modRoot,root,fallback;std::string id;uint32_t tests=0;
    void locate(){
        if(root.empty())root=osmium::android::media_root(vm,modRoot);
        if(root.empty())__android_log_print(ANDROID_LOG_WARN,"Osmium","External media unavailable; using %s",fallback.c_str());
        else __android_log_print(ANDROID_LOG_INFO,"Osmium","External media root: %s",root.c_str());
    }
    void emit(const char* phase){
        Modules m;dl_iterate_phdr(inspect,&m);
        std::ostringstream s;s<<"version=1.0 phase="<<phase<<" selftest_mask="<<tests<<" minecraft="<<m.minecraft
          <<" egl="<<m.egl<<" gles="<<m.gles<<" current_context="<<osmium_probe_gles()<<" live_optimizations=0";
        osmium::android::log_line(root.empty()?fallback:root,s.str().c_str());
    }
public:
    static OsmiumLevi& instance(){static OsmiumLevi m;return m;}
    bool load(pl::mod::ModContext& c) noexcept{
        __android_log_print(ANDROID_LOG_INFO,"Osmium","osmium_mod.so lifecycle load");
        try{vm=c.javaVm();modRoot=c.modRootPath();id=c.id();fallback=c.dataDir();locate();tests=osmium_selftest();emit("load");return tests==OSMIUM_TEST_ALL;}
        catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","load failed");return false;}
    }
    bool enable() noexcept{
        try{locate();emit("enable");osmium::android::install_menu(id,root.empty()?fallback:root,tests);return tests==OSMIUM_TEST_ALL;}
        catch(...){__android_log_print(ANDROID_LOG_ERROR,"Osmium","enable failed");return false;}
    }
    bool disable() noexcept{try{osmium::android::disable_menu();emit("disable");}catch(...){}return true;}
    bool unload() noexcept{try{emit("unload");}catch(...){}return true;}
};
}
PL_REGISTER_MOD(OsmiumLevi,OsmiumLevi::instance());
