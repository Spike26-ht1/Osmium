#include "live_state.h"
#include "../client_render_policy.hpp"
#include <GLES3/gl3.h>
#include <atomic>
#include <sstream>
#include <dlfcn.h>
namespace osmium::live8 {
namespace {
decltype(&glBlitFramebuffer) original=nullptr;
void* address=nullptr;
std::atomic<bool> attempted{false},installed{false};
std::atomic<int> surface_w{0},surface_h{0},source_w{0},source_h{0},destination_w{0},destination_h{0};
std::atomic<unsigned long long> transfers{0},matching_transfers{0};
thread_local EGLContext context=EGL_NO_CONTEXT,verified_context=EGL_NO_CONTEXT;
thread_local bool selected=false,verified=false;
thread_local unsigned budget=0,frames=0;
void blit(GLint x0,GLint y0,GLint x1,GLint y1,GLint dx0,GLint dy0,GLint dx1,GLint dy1,GLbitfield mask,GLenum filter){
 if(selected&&budget&&(mask&GL_COLOR_BUFFER_BIT)&&x0==0&&y0==0&&dx0==0&&dy0==0&&x1>0&&y1>0&&dx1>0&&dy1>0){
  int sw=surface_w.load(std::memory_order_relaxed),sh=surface_h.load(std::memory_order_relaxed);
  if(dx1==sw&&dy1==sh&&eglGetCurrentContext()==context){
   --budget;++transfers;GLint src=-1,dst=-1;
   glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&src);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&dst);
   if(osmium::presentation_transfer(src,dst,x1,y1,dx1,dy1)){
    source_w=x1;source_h=y1;destination_w=dx1;destination_h=dy1;++matching_transfers;
   }
  }
 }
 original(x0,y0,x1,y1,dx0,dy0,dx1,dy1,mask,filter);
}
}
void install(decltype(&pl_hook) hook,void* lib){
 if(!hook||!lib||attempted.exchange(true))return;
 address=dlsym(lib,"glBlitFramebuffer");
 installed=address&&hook(address,reinterpret_cast<void*>(&blit),reinterpret_cast<void**>(&original),PL_HOOK_PRIORITY_NORMAL)==0&&original;
}
void set_mask(unsigned){}
unsigned mask(){return 0;}
unsigned available(){return 0;}
void suspend(){selected=false;budget=0;}
void set_surface_size(int w,int h){if(w>0&&h>0){if(surface_w.exchange(w)!=w||surface_h.load()!=h){source_w=0;source_h=0;destination_w=0;destination_h=0;}surface_h=h;}}
void frame(EGLContext current,bool world){
 selected=false;budget=0;
 if(!world||current==EGL_NO_CONTEXT||!installed)return;
 context=current;if(verified_context!=current){verified_context=current;verified=reinterpret_cast<void*>(eglGetProcAddress("glBlitFramebuffer"))==address;source_w=0;source_h=0;}
 if(verified&&++frames%60==1){selected=true;budget=2;}
}
std::string resolution_summary(){
 std::ostringstream o;o<<"Surface "<<surface_w.load()<<"x"<<surface_h.load();
 if(source_w.load()>0&&source_h.load()>0)o<<" | Final color blit "<<source_w.load()<<"x"<<source_h.load()<<" -> "<<destination_w.load()<<"x"<<destination_h.load();
 else o<<" | Final color blit not observed";
 return o.str();
}
std::string metrics(){
 std::ostringstream o;o<<" live_requested=0 live_hook_mask=0 live_proc_mask=0 singleton_routes=0 render_surface_width="<<surface_w.load()<<" render_surface_height="<<surface_h.load()<<" resolution_blit_hook="<<installed.load()<<" resolution_blit_samples="<<transfers.load()<<" resolution_blit_matches="<<matching_transfers.load()<<" resolution_blit_src_width="<<source_w.load()<<" resolution_blit_src_height="<<source_h.load()<<" resolution_blit_dst_width="<<destination_w.load()<<" resolution_blit_dst_height="<<destination_h.load();return o.str();
}
}
