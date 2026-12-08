#include "storage.h"
#include <android/log.h>
#include <fstream>
#include <mutex>
#include <vector>
#include <string>
namespace fs=std::filesystem;
namespace osmium::android {
namespace {
struct Env {
    JavaVM* vm; JNIEnv* e=nullptr; bool attached=false;
    explicit Env(JavaVM* v):vm(v){
        if(!vm)return;
        auto rc=vm->GetEnv(reinterpret_cast<void**>(&e),JNI_VERSION_1_6);
        if(rc==JNI_EDETACHED){attached=vm->AttachCurrentThread(&e,nullptr)==JNI_OK;if(!attached)e=nullptr;}
        else if(rc!=JNI_OK)e=nullptr;
    }
    ~Env(){if(attached)vm->DetachCurrentThread();}
};
bool ok(JNIEnv* e){if(!e->ExceptionCheck())return true;e->ExceptionClear();return false;}
std::vector<fs::path> app_media(JavaVM* vm){
    Env env(vm);auto* e=env.e;std::vector<fs::path> result;
    if(!e)return result;
    if(e->PushLocalFrame(32)<0){ok(e);return result;}
    auto query=[&]{
        jobject context=nullptr;
        auto state=e->FindClass("org/levimc/launcher/core/minecraft/MinecraftActivityState");
        if(ok(e)&&state){
            auto get=e->GetStaticMethodID(state,"getCurrentActivity","()Landroid/app/Activity;");
            if(ok(e)&&get){context=e->CallStaticObjectMethod(state,get);if(!ok(e))context=nullptr;}
        }
        if(!context){
            auto at=e->FindClass("android/app/ActivityThread");
            if(!ok(e)||!at)return;
            auto get=e->GetStaticMethodID(at,"currentApplication","()Landroid/app/Application;");
            if(!ok(e)||!get)return;
            context=e->CallStaticObjectMethod(at,get);
            if(!ok(e)||!context)return;
        }
        auto cl=e->FindClass("android/content/Context");
        if(!ok(e)||!cl)return;
        auto method=e->GetMethodID(cl,"getExternalMediaDirs","()[Ljava/io/File;");
        if(!ok(e)||!method)return;
        auto arr=static_cast<jobjectArray>(e->CallObjectMethod(context,method));
        if(!ok(e)||!arr)return;
        auto f=e->FindClass("java/io/File");if(!ok(e)||!f)return;
        auto path=e->GetMethodID(f,"getAbsolutePath","()Ljava/lang/String;");if(!ok(e)||!path)return;
        auto n=e->GetArrayLength(arr);
        for(jsize i=0;i<n;++i){
            auto item=e->GetObjectArrayElement(arr,i);if(!ok(e)||!item)continue;
            auto val=static_cast<jstring>(e->CallObjectMethod(item,path));
            if(ok(e)&&val){
                auto chars=e->GetStringUTFChars(val,nullptr);
                if(ok(e)&&chars){result.emplace_back(chars);e->ReleaseStringUTFChars(val,chars);}
                e->DeleteLocalRef(val);
            }
            e->DeleteLocalRef(item);
        }
    };
    try{query();}catch(...){ok(e);e->PopLocalFrame(nullptr);throw;}
    ok(e);e->PopLocalFrame(nullptr);return result;
}
bool writable(const fs::path& p){
    std::error_code ec;
    fs::create_directories(p/"logs",ec);if(ec)return false;
    std::ofstream f(p/"logs"/"latest.log",std::ios::app);return bool(f);
}
}
fs::path media_root(JavaVM* vm,const fs::path& modRoot){
    auto candidates=app_media(vm);
    // Prefer an existing launcher-named directory on the same media volume,
    // but never request broad storage permission or create a sibling app root.
    std::vector<fs::path> paths;
    for(auto& p:candidates){
        if(!p.is_absolute())continue;
        auto media=p.parent_path();
        for(auto name:{"Levilauncher","LeviLauncher"}){
            std::error_code ec;auto candidate=media/name;
            if(fs::is_directory(candidate,ec)&&!ec)paths.push_back(candidate/"Osmium");
        }
        paths.push_back(p/"Osmium");
    }
    for(auto p=modRoot;!p.empty()&&p!=p.parent_path();p=p.parent_path()){
        if(p.parent_path().filename()=="media"){paths.push_back(p/"Osmium");break;}
    }
    for(auto& p:paths)if(writable(p))return p;
    return {};
}
void log_line(const fs::path& root,const char* line){
    static std::mutex mutex; std::lock_guard lock(mutex);
    __android_log_print(ANDROID_LOG_INFO,"Osmium","%s",line);
    if(root.empty())return;
    std::error_code ec;fs::create_directories(root/"logs",ec);if(ec)return;
    std::ofstream f(root/"logs"/"latest.log",std::ios::app);
    if(f)f<<line<<'\n';
}
}
