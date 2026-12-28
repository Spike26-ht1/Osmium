#include "native_settings.h"
#include <fstream>
#include <iterator>
#include <vector>
#include <system_error>
#include <fcntl.h>
#include <unistd.h>
namespace fs=std::filesystem;
namespace osmium::android {
namespace {
struct Env {JavaVM* vm;JNIEnv* e=nullptr;bool attached=false;explicit Env(JavaVM* v):vm(v){if(!v)return;auto r=v->GetEnv(reinterpret_cast<void**>(&e),JNI_VERSION_1_6);if(r==JNI_EDETACHED){attached=v->AttachCurrentThread(&e,nullptr)==JNI_OK;if(!attached)e=nullptr;}else if(r!=JNI_OK)e=nullptr;}~Env(){if(attached)vm->DetachCurrentThread();}};
bool clean(JNIEnv* e){if(!e->ExceptionCheck())return true;e->ExceptionClear();return false;}
bool replace_file(const fs::path& path,const std::string& bytes){
 std::string pattern=path.string()+".osmium-XXXXXX";std::vector<char> buf(pattern.begin(),pattern.end());buf.push_back(0);
 int fd=mkstemp(buf.data());if(fd<0)return false;
 bool ok=true;std::size_t pos=0;while(pos<bytes.size()){auto n=write(fd,bytes.data()+pos,bytes.size()-pos);if(n<0&&errno==EINTR)continue;if(n<=0){ok=false;break;}pos+=static_cast<std::size_t>(n);}
 if(ok&&fsync(fd)!=0)ok=false;if(close(fd)!=0)ok=false;
 if(ok&&rename(buf.data(),path.c_str())!=0)ok=false;if(!ok)unlink(buf.data());return ok;
}
}
fs::path game_options(JavaVM* vm){
 Env env(vm);auto e=env.e;if(!e||e->PushLocalFrame(48)<0){if(e)clean(e);return {};}
 auto find=[&](const char* n){auto c=e->FindClass(n);return clean(e)?c:nullptr;};
 auto stat=[&](jclass c,const char* n,const char* sig){if(!c)return (jmethodID)nullptr;auto m=e->GetStaticMethodID(c,n,sig);return clean(e)?m:nullptr;};
 auto meth=[&](jclass c,const char* n,const char* sig){if(!c)return (jmethodID)nullptr;auto m=e->GetMethodID(c,n,sig);return clean(e)?m:nullptr;};
 auto query=[&]()->fs::path{
  // Read the active launcher's profile from its actual public Java methods.
  auto at=find("android/app/ActivityThread");auto appm=stat(at,"currentApplication","()Landroid/app/Application;");if(!appm)return {};
  auto app=e->CallStaticObjectMethod(at,appm);if(!clean(e)||!app)return {};
  auto mc=find("org/levimc/launcher/core/mods/ModManager");auto mi=stat(mc,"getInstance","()Lorg/levimc/launcher/core/mods/ModManager;");auto mv=meth(mc,"getCurrentVersion","()Lorg/levimc/launcher/core/versions/GameVersion;");if(!mi||!mv)return {};
  auto manager=e->CallStaticObjectMethod(mc,mi);if(!clean(e)||!manager)return {};
  auto version=e->CallObjectMethod(manager,mv);if(!clean(e)||!version)return {};
  auto vc=e->GetObjectClass(version);if(!clean(e)||!vc)return {};
  auto field=e->GetFieldID(vc,"versionIsolation","Z");if(!clean(e)||!field)return {};jboolean isolated=e->GetBooleanField(version,field);if(!clean(e))return {};
  auto lc=find("org/levimc/launcher/core/minecraft/MinecraftLauncher");auto profilem=stat(lc,"getStorageProfileId","(Lorg/levimc/launcher/core/versions/GameVersion;)Ljava/lang/String;");if(!profilem)return {};
  auto profile=e->CallStaticObjectMethod(lc,profilem,version);if(!clean(e)||!profile)return {};
  auto sc=find("org/levimc/launcher/util/LauncherStorage");auto storage=stat(sc,"getStorageGameDataDir","(Landroid/content/Context;Ljava/lang/String;ZZ)Ljava/io/File;");
  auto fc=find("java/io/File");auto pathm=meth(fc,"getAbsolutePath","()Ljava/lang/String;");if(!storage||!pathm)return {};
  std::vector<fs::path> candidates;
  for(int ext=0;ext<2;++ext){
   auto file=e->CallStaticObjectMethod(sc,storage,app,profile,isolated,jboolean(ext));if(!clean(e)||!file)continue;
   auto jstr=static_cast<jstring>(e->CallObjectMethod(file,pathm));if(!clean(e)||!jstr)continue;
   auto chars=e->GetStringUTFChars(jstr,nullptr);if(!clean(e)||!chars)continue;fs::path path=fs::path(chars)/"minecraftpe/options.txt";e->ReleaseStringUTFChars(jstr,chars);
   std::error_code ec;if(!path.is_absolute()||!fs::is_regular_file(path,ec)||ec)continue;
   auto canonical=fs::canonical(path,ec);if(ec)continue;
   if(candidates.empty()||candidates.front()!=canonical)candidates.push_back(canonical);
  }return candidates.size()==1?candidates.front():fs::path{};
 };
 fs::path result;try{result=query();}catch(...){}clean(e);e->PopLocalFrame(nullptr);return result;
}
bool read_options(const fs::path& path,std::string& out){
 if(path.empty())return false;std::error_code ec;auto size=fs::file_size(path,ec);if(ec||size==0||size>1024*1024)return false;
 std::ifstream f(path,std::ios::binary);if(!f)return false;out.assign(std::istreambuf_iterator<char>(f),{});return !f.bad()&&out.size()==size&&out.find('\0')==std::string::npos;
}
bool commit_options(const fs::path& path,const std::string& before,const std::string& after){
 std::string latest;if(!read_options(path,latest)||latest!=before)return false;
 auto backup=path;backup+=".osmium-backup";std::error_code ec;
 // Preserve the first original as recovery material. Do not overwrite it.
 if(!fs::exists(backup,ec)&&!replace_file(backup,before))return false;
 if(ec)return false;
 if(!read_options(path,latest)||latest!=before)return false;
 return replace_file(path,after)&&read_options(path,latest)&&latest==after;
}
}