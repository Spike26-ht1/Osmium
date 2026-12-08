#include "buffer_reuse.h"
#include "../buffer_policy.hpp"
#include <GLES3/gl3.h>
#include <dlfcn.h>
#include <atomic>
#include <cstring>
#include <chrono>
#include <sstream>
namespace osmium::buffers {
namespace {
using Data=decltype(&glBufferData);
using Sub=decltype(&glBufferSubData);
Data original=nullptr;Sub sub=nullptr;void* target=nullptr;
std::atomic<bool> installed{false},requested{false};
std::atomic<unsigned> verified{0};
std::atomic<unsigned long long> calls{0},eligible{0},reused{0},bytes{0},forwarded{0},orphaned{0},rejected{0},reuse_ns{0},slow_reuse{0};
thread_local EGLContext ctx=EGL_NO_CONTEXT;
thread_local bool selected=false,extension_known=false,immutable_supported=false,proc_match=false;
thread_local unsigned budget=0;
void buffer_data(GLenum t,GLsizeiptr size,const void* data,GLenum usage){
 if(!original)return;
 if(!requested.load(std::memory_order_relaxed)||!selected||!proc_match||!budget){original(t,size,data,usage);return;}
 ++calls;
 if(!data){++orphaned;original(t,size,data,usage);return;}
 if(!reuse_candidate(t,size,true,usage)){++forwarded;original(t,size,data,usage);return;}
 ++eligible;--budget;
 if(!extension_known||eglGetCurrentContext()!=ctx){++rejected;original(t,size,data,usage);return;}
 GLint binding=0,actual=-1,current=0,mapped=1,access=-1,immutable=0;
 GLboolean feedback=GL_TRUE;
 glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&binding);
 if(!binding){++rejected;original(t,size,data,usage);return;}
 glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&feedback);
 glGetBufferParameteriv(t,GL_BUFFER_SIZE,&actual);
 glGetBufferParameteriv(t,GL_BUFFER_USAGE,&current);
 glGetBufferParameteriv(t,GL_BUFFER_MAPPED,&mapped);
 glGetBufferParameteriv(t,GL_BUFFER_ACCESS_FLAGS,&access);
 if(immutable_supported)glGetBufferParameteriv(t,0x821F,&immutable); // BUFFER_IMMUTABLE_STORAGE_EXT
 if(!reuse_store(size,usage,actual,static_cast<unsigned>(current),binding!=0,mapped!=0,immutable!=0,feedback!=GL_FALSE,access==0)){
 ++rejected;original(t,size,data,usage);return;
 }
 auto start=std::chrono::steady_clock::now();
 sub(t,0,size,data);
 auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
 reuse_ns.fetch_add(ns,std::memory_order_relaxed);
 if(ns>1000000)++slow_reuse;
 ++reused;bytes.fetch_add(static_cast<unsigned long long>(size),std::memory_order_relaxed);
}
}
void install(decltype(&pl_hook) hook,void* lib){
 if(installed||!hook||!lib)return;
 target=dlsym(lib,"glBufferData");sub=reinterpret_cast<Sub>(dlsym(lib,"glBufferSubData"));
 if(target&&sub&&hook(target,reinterpret_cast<void*>(&buffer_data),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL)==0&&original)installed=true;
}
void set_enabled(bool v){requested=v;}
bool available(){return installed.load();}
void suspend(){selected=false;budget=0;}
void frame(EGLContext current,bool world){
 selected=false;budget=0;
 if(!requested||!installed||!world||current==EGL_NO_CONTEXT)return;
 if(ctx!=current){
 ctx=current;extension_known=false;immutable_supported=false;proc_match=false;
 auto version=reinterpret_cast<const char*>(glGetString(GL_VERSION));
 if(!version||std::strncmp(version,"OpenGL ES 3.",12)!=0){verified=0;return;}
 proc_match=reinterpret_cast<void*>(eglGetProcAddress("glBufferData"))==target&&reinterpret_cast<void*>(eglGetProcAddress("glBufferSubData"))==reinterpret_cast<void*>(sub);
 if(!proc_match){verified=0;return;}
 GLint count=-1;glGetIntegerv(GL_NUM_EXTENSIONS,&count);
 if(count<0||count>4096)return;
 bool complete=true;for(GLint i=0;i<count;++i){auto e=reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS,i));if(!e){complete=false;break;}if(!std::strcmp(e,"GL_EXT_buffer_storage"))immutable_supported=true;}
 extension_known=complete;verified=complete?1:0;
 }
 if(!extension_known||!proc_match)return;
 selected=true;budget=4; // bound query and upload work per frame
}
std::string metrics(){std::ostringstream o;o<<" buffer_hook="<<installed.load()<<" buffer_verified="<<verified.load()<<" buffer_requested="<<requested.load()<<" buffer_calls="<<calls.load()<<" buffer_eligible="<<eligible.load()<<" buffer_reused="<<reused.load()<<" buffer_bytes="<<bytes.load()<<" buffer_orphans_preserved="<<orphaned.load()<<" buffer_forwarded="<<forwarded.load()<<" buffer_rejected="<<rejected.load()<<" buffer_reuse_cpu_ns="<<reuse_ns.load()<<" buffer_slow_reuse="<<slow_reuse.load();return o.str();}
}
