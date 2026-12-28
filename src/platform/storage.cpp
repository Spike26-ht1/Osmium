#include "storage.h"
#include <android/log.h>
#include <fstream>
#include <mutex>
#include <cstring>
namespace fs=std::filesystem;
namespace osmium::android {
namespace {
std::mutex runtime_log_mutex;
std::ofstream runtime_log_file;
fs::path runtime_log_path;
std::size_t runtime_log_bytes=0;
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
}

void log_open(const fs::path& root) noexcept{
 try{
  std::lock_guard guard(runtime_log_mutex);
  if(runtime_log_file.is_open())runtime_log_file.close();
  if(root.empty())return;
  const auto dir=root/"logs";
  std::error_code ec;
  fs::create_directories(dir,ec);
  if(ec)return;
  runtime_log_path=dir/"osmium.log";
  auto size=fs::file_size(runtime_log_path,ec);
  runtime_log_bytes=(!ec&&size<64u*1024u)?static_cast<std::size_t>(size):0;
  if(ec||size>=64u*1024u){
   std::ofstream reset(runtime_log_path,std::ios::trunc);
   if(!reset)return;
  }
  runtime_log_file.open(runtime_log_path,std::ios::out|std::ios::app);
 }catch(...){}
}
void log_close() noexcept{
 try{std::lock_guard guard(runtime_log_mutex);if(runtime_log_file.is_open()){runtime_log_file.flush();runtime_log_file.close();}}catch(...){}
}
namespace {
void write_runtime_log(int priority,const char* level,const char* line) noexcept{
 if(!line)return;
 __android_log_print(priority,"Osmium","[%s] %s",level,line);
 try{
  std::lock_guard guard(runtime_log_mutex);
  if(runtime_log_file){
  const std::size_t bytes=std::strlen(level)+std::strlen(line)+4;
  if(runtime_log_bytes+bytes>64u*1024u){
   runtime_log_file.close();
   runtime_log_file.open(runtime_log_path,std::ios::out|std::ios::trunc);
   runtime_log_bytes=0;
  }
  if(runtime_log_file){runtime_log_file<<'['<<level<<"] "<<line<<'\n';runtime_log_file.flush();runtime_log_bytes+=bytes;}
 }
 }catch(...){}
}
}
void log_info(const char* line) noexcept{write_runtime_log(ANDROID_LOG_INFO,"INFO",line);}
void log_warn(const char* line) noexcept{write_runtime_log(ANDROID_LOG_WARN,"WARN",line);}
void log_error(const char* line) noexcept{write_runtime_log(ANDROID_LOG_ERROR,"ERROR",line);}
bool open_url(JavaVM* vm,const char* url){
 if(!url||(std::strcmp(url,"https://www.tiktok.com/@brspike26?_r=1&_t=ZS-9CEo0LI1O4s")&&std::strcmp(url,"https://discord.gg/rMgdpTFFVg")))return false;
 Env env(vm);auto* e=env.e;if(!e)return false;
 if(e->PushLocalFrame(24)<0){ok(e);return false;}
 bool result=[&](){
  auto at=e->FindClass("android/app/ActivityThread");if(!ok(e)||!at)return false;
  auto get=e->GetStaticMethodID(at,"currentApplication","()Landroid/app/Application;");if(!ok(e)||!get)return false;
  auto app=e->CallStaticObjectMethod(at,get);if(!ok(e)||!app)return false;
  auto uri=e->FindClass("android/net/Uri");if(!ok(e)||!uri)return false;
  auto parse=e->GetStaticMethodID(uri,"parse","(Ljava/lang/String;)Landroid/net/Uri;");if(!ok(e)||!parse)return false;
  auto text=e->NewStringUTF(url);if(!ok(e)||!text)return false;
  auto u=e->CallStaticObjectMethod(uri,parse,text);if(!ok(e)||!u)return false;
  auto intent=e->FindClass("android/content/Intent");if(!ok(e)||!intent)return false;
  auto ctor=e->GetMethodID(intent,"<init>","(Ljava/lang/String;Landroid/net/Uri;)V");if(!ok(e)||!ctor)return false;
  auto action=e->NewStringUTF("android.intent.action.VIEW");if(!ok(e)||!action)return false;
  auto item=e->NewObject(intent,ctor,action,u);if(!ok(e)||!item)return false;
  auto flags=e->GetMethodID(intent,"addFlags","(I)Landroid/content/Intent;");if(!ok(e)||!flags)return false;
  e->CallObjectMethod(item,flags,jint(0x10000000));if(!ok(e))return false;
  auto context=e->FindClass("android/content/Context");if(!ok(e)||!context)return false;
  auto start=e->GetMethodID(context,"startActivity","(Landroid/content/Intent;)V");if(!ok(e)||!start)return false;
  e->CallVoidMethod(app,start,item);return ok(e);
 }();
 ok(e);e->PopLocalFrame(nullptr);return result;
}

}
