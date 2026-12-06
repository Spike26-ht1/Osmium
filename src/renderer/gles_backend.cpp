#include "gles_backend.h"
#include "mesh.h"
#include "capture_model.h"
#include "osmium/terrain_scene.h"
#include <map>
#include <cstring>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <chrono>
#include <cstddef>
#include <memory>
#include <thread>
namespace osmium::renderer {
namespace {
constexpr char vs[]=R"(#version 300 es
precision highp float;
precision highp int;
layout(location=0) in vec3 p;
layout(location=1) in vec2 uv;
layout(location=2) in uint layer;
layout(location=3) in vec4 tint;
uniform mat4 mvp;
out vec2 texUV;
flat out uint texLayer;
out vec4 color;
void main(){gl_Position=mvp*vec4(p,1.0);texUV=uv;texLayer=layer;color=tint;}
)";
constexpr char fs[]=R"(#version 300 es
precision highp float;
precision highp int;
precision highp sampler2DArray;
in vec2 texUV;
flat in uint texLayer;
in vec4 color;
uniform sampler2DArray tiles;
uniform int cutout;
out vec4 frag;
void main(){vec4 c=texture(tiles,vec3(texUV,float(texLayer)))*color;if(cutout!=0&&c.a<0.5)discard;frag=vec4(c.rgb,1.0);}
)";
GLuint shader(GLenum kind,const char* text){auto s=glCreateShader(kind);if(!s)return 0;glShaderSource(s,1,&text,nullptr);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){glDeleteShader(s);return 0;}return s;}
GLuint program(){GLuint a=shader(GL_VERTEX_SHADER,vs),b=shader(GL_FRAGMENT_SHADER,fs),p=0;if(a&&b){p=glCreateProgram();if(p){glAttachShader(p,a);glAttachShader(p,b);glLinkProgram(p);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);p=0;}}}if(a)glDeleteShader(a);if(b)glDeleteShader(b);return p;}
// Own buffers only. No overwrite before the prior fence signals.
struct Arena{
    struct Slot{GLuint v=0,i=0;GLsync fence=nullptr;size_t vb=0,ib=0;bool poisoned=false;};
    std::array<Slot,3> slots{};unsigned cursor=0;
    static constexpr size_t budget=4*1024*1024;
    EGLContext owner=eglGetCurrentContext();
    Slot* acquire(size_t vb,size_t ib){
        if(owner==EGL_NO_CONTEXT||owner!=eglGetCurrentContext()||vb>budget||ib>budget-vb)return nullptr;
        for(unsigned k=0;k<slots.size();++k){auto& s=slots[(cursor+k)%slots.size()];if(s.poisoned)continue;
            if(s.fence){auto status=glClientWaitSync(s.fence,0,0);if(status==GL_TIMEOUT_EXPIRED)continue;if(status!=GL_ALREADY_SIGNALED&&status!=GL_CONDITION_SATISFIED){s.poisoned=true;continue;}glDeleteSync(s.fence);s.fence=nullptr;}
            if(!s.v)glGenBuffers(1,&s.v);if(!s.i)glGenBuffers(1,&s.i);if(!s.v||!s.i){s.poisoned=true;continue;}
            glBindBuffer(GL_ARRAY_BUFFER,s.v);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,s.i);
            bool resizeBoth=std::max(vb,s.vb)+std::max(ib,s.ib)>budget;
            if(vb>s.vb||resizeBoth){glBufferData(GL_ARRAY_BUFFER,GLsizeiptr(vb),nullptr,GL_STREAM_DRAW);s.vb=vb;}
            if(ib>s.ib||resizeBoth){glBufferData(GL_ELEMENT_ARRAY_BUFFER,GLsizeiptr(ib),nullptr,GL_STREAM_DRAW);s.ib=ib;}
            if(glGetError()!=GL_NO_ERROR){s.poisoned=true;continue;}cursor=(cursor+k+1)%slots.size();return &s;
        }return nullptr;
    }
    void retire(Slot& s){auto next=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);if(s.fence)glDeleteSync(s.fence);s.fence=next;if(!next)s.poisoned=true;glFlush();}
    size_t bytes()const{size_t n=0;for(auto& s:slots)n+=s.vb+s.ib;return n;}
    ~Arena(){if(owner!=eglGetCurrentContext())return;for(auto& s:slots){if(s.fence)glDeleteSync(s.fence);if(s.v)glDeleteBuffers(1,&s.v);if(s.i)glDeleteBuffers(1,&s.i);}}
};
struct Context{
    EGLDisplay display=EGL_NO_DISPLAY;EGLSurface surface=EGL_NO_SURFACE;EGLContext context=EGL_NO_CONTEXT;bool owned=false;
    bool start(bool borrow,uint32_t width,uint32_t height){
        if(eglGetCurrentContext()!=EGL_NO_CONTEXT)return false;
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);if(display==EGL_NO_DISPLAY)return false;
        if(borrow){if(!eglQueryString(display,EGL_VERSION))return false;}else{if(!eglInitialize(display,nullptr,nullptr))return false;owned=true;}
        if(!eglBindAPI(EGL_OPENGL_ES_API))return false;
        EGLConfig cfg{};EGLint n=0;const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};
        if(!eglChooseConfig(display,attrs,&cfg,1,&n)||n<1)return false;
        const EGLint size[]={EGL_WIDTH,EGLint(width),EGL_HEIGHT,EGLint(height),EGL_NONE},version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        surface=eglCreatePbufferSurface(display,cfg,size);context=eglCreateContext(display,cfg,EGL_NO_CONTEXT,version);
        return surface!=EGL_NO_SURFACE&&context!=EGL_NO_CONTEXT&&eglMakeCurrent(display,surface,surface,context);
    }
    bool bind(){return eglGetCurrentContext()==EGL_NO_CONTEXT&&eglMakeCurrent(display,surface,surface,context);}
    bool release(){return eglGetCurrentContext()==context&&eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);}
    ~Context(){if(display==EGL_NO_DISPLAY)return;if(context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context)eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);if(owned)eglTerminate(display);}
};
}
// Packed relative positions permit a single indexed batch per material pass.
struct GpuVertex {int16_t x,y,z;uint8_t u,v;uint16_t layer;uint8_t rgba[4],face,reserved;};
static_assert(sizeof(GpuVertex)==16);
struct Batch {
    std::vector<GpuVertex> vertices;
    std::vector<uint32_t> opaque,cutout;std::vector<uint16_t> shortIndices;
};
bool clip_visible(const OsmiumMeshViewV1& mesh,const OsmiumGlesFrameV1& f){
    if(f.special_camera)return true;
    double lo[3],hi[3];for(int i=0;i<3;++i){lo[i]=double(mesh.origin[i])-f.relative_origin[i];hi[i]=lo[i]+16;}
    if(std::isfinite(f.distance)&&f.distance>0){
        double d2=0;bool valid=true;for(int i=0;i<3;++i){double c=f.camera_relative[i];if(!std::isfinite(c)){valid=false;break;}double d=c<lo[i]?lo[i]-c:c>hi[i]?c-hi[i]:0;d2+=d*d;}
        if(valid&&d2>double(f.distance)*f.distance)return false;
    }
    unsigned outside=63;
    for(unsigned k=0;k<8;++k){double p[4]={k&1?hi[0]:lo[0],k&2?hi[1]:lo[1],k&4?hi[2]:lo[2],1},q[4]{};
        for(int j=0;j<4;++j)for(int i=0;i<4;++i)q[j]+=f.view_projection[i*4+j]*p[i];
        unsigned bits=0;for(unsigned j=0;j<3;++j){if(q[j]<-q[3])bits|=1u<<(j*2);if(q[j]>q[3])bits|=2u<<(j*2);}outside&=bits;
    }
    return !outside;
}
}
using namespace osmium::renderer;
struct BatchKey {
    uint64_t owner=0,world=0;int32_t dimension=0;std::array<int32_t,3> origin{};std::array<uint64_t,16> builds{};unsigned count=0;
    bool operator==(const BatchKey&)const=default;
};
struct OsmiumGlesV1 {
    Context context;std::unique_ptr<Arena> arena;Batch batch;
    BatchKey resident{};Arena::Slot* residentSlot=nullptr;
    const std::thread::id owner=std::this_thread::get_id();
    GLuint p=0,vao=0,texture=0;uint32_t width=0,height=0,layers=0;uint64_t material=0,textureBytes=0;
    ~OsmiumGlesV1(){
        if(eglGetCurrentContext()!=context.context)context.bind();
        if(context.context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context.context){
            arena.reset();if(texture)glDeleteTextures(1,&texture);if(vao)glDeleteVertexArrays(1,&vao);if(p)glDeleteProgram(p);context.release();
        }
    }
};
extern "C" {
OsmiumGlesV1* osmium_renderer_gles_create(const OsmiumGlesConfigV1* c){
    if(!c||c->struct_size!=sizeof(*c)||!c->width||!c->height||c->width>2048||c->height>2048||
       !c->texture_width||!c->texture_height||c->texture_width>2048||c->texture_height>2048||
       !c->texture_layers||c->texture_layers>256||!c->material_generation||!c->texture_rgba||c->borrow_display>1)return nullptr;
    uint64_t bytes=uint64_t(c->texture_width)*c->texture_height*c->texture_layers*4;
    if(bytes>16*1024*1024||c->texture_bytes!=bytes)return nullptr;
    try{
        auto o=std::make_unique<OsmiumGlesV1>();
        if(!o->context.start(c->borrow_display!=0,c->width,c->height))return nullptr;
        GLint maxLayer=0,maxTexture=0;glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS,&maxLayer);glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxTexture);
        if(maxLayer<int(c->texture_layers)||maxTexture<int(c->texture_width)||maxTexture<int(c->texture_height))return nullptr;
        o->p=program();if(!o->p)return nullptr;
        glGenVertexArrays(1,&o->vao);glBindVertexArray(o->vao);glGenTextures(1,&o->texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,o->texture);
        glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,GLsizei(c->texture_width),GLsizei(c->texture_height),GLsizei(c->texture_layers),0,GL_RGBA,GL_UNSIGNED_BYTE,c->texture_rgba);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_REPEAT);
        if(!o->vao||!o->texture||glGetError()!=GL_NO_ERROR)return nullptr;
        o->width=c->width;o->height=c->height;o->layers=c->texture_layers;o->material=c->material_generation;o->textureBytes=bytes;
        o->arena=std::make_unique<Arena>();if(!o->context.release())return nullptr;
        return o.release();
    }catch(...){return nullptr;}
}
int osmium_renderer_gles_destroy(OsmiumGlesV1* o){if(!o||o->owner!=std::this_thread::get_id()||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 0;delete o;return 1;}
int osmium_renderer_gles_draw(OsmiumGlesV1* o,const OsmiumGlesFrameV1* f,OsmiumGlesStatsV1* stats,uint8_t* pixels,size_t bytes){
    if(!o||!f||!stats||f->struct_size!=sizeof(*f)||stats->struct_size!=sizeof(*stats)||o->owner!=std::this_thread::get_id()||
       !f->source||!f->world_generation||f->mesh_count>16||(!f->meshes&&f->mesh_count)||f->special_camera>1||
       (pixels&&bytes<size_t(o->width)*o->height*4)||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 0;
    for(float v:f->view_projection)if(!std::isfinite(v))return 0;
    *stats={};stats->struct_size=sizeof(*stats);stats->texture_bytes=o->textureBytes;
    auto start=std::chrono::steady_clock::now();auto& batch=o->batch;
    BatchKey key{};key.owner=osmium_renderer_instance_id(f->source);key.world=f->world_generation;key.dimension=f->dimension;std::copy_n(f->relative_origin,3,key.origin.begin());
    try{
        std::array<OsmiumMeshViewV1,16> views{};std::array<bool,16> keep{};size_t nv=0,no=0,nc=0;
        for(unsigned i=0;i<f->mesh_count;++i){
            auto& v=views[i];v.struct_size=sizeof(v);auto* mesh=f->meshes[i];
            if(!osmium_renderer_mesh_current(f->source,mesh)||!osmium_renderer_mesh_view(mesh,&v)||v.status||!v.halo_complete||
               v.world_generation!=f->world_generation||v.dimension!=f->dimension||v.material_generation!=o->material||uint64_t(v.opaque_indices)+v.cutout_indices!=v.indices)return 0;
            for(unsigned j=0;j<i;++j)if(std::equal(v.origin,v.origin+3,views[j].origin))return 0;
            if(!clip_visible(v,*f)){++stats->culled;continue;}
            for(int j=0;j<3;++j){int64_t d=int64_t(v.origin[j])-f->relative_origin[j];if(d< -32768||d>32767-16)return 0;}
            nv+=v.vertices;no+=v.opaque_indices;nc+=v.cutout_indices;
            if(nv*sizeof(GpuVertex)+(no+nc)*sizeof(uint32_t)>Arena::budget)return 0;
            keep[i]=true;key.builds[key.count++]=v.build_generation;++stats->sections;
        }
        bool reuse=o->residentSlot&&!o->residentSlot->poisoned&&o->resident==key&&(no+nc)>0;
        bool compact=nv<=65536;size_t indexSize=compact?2:4;
        if(!reuse){batch.vertices.clear();batch.opaque.clear();batch.cutout.clear();batch.shortIndices.clear();
        batch.vertices.reserve(nv);batch.opaque.reserve(no);batch.cutout.reserve(nc);
        for(unsigned i=0;i<f->mesh_count;++i)if(keep[i]){
            const auto& v=views[i];uint32_t base=uint32_t(batch.vertices.size());
            for(unsigned j=0;j<v.vertices;++j){
                auto& x=v.vertex_data[j];if(x.layer>=o->layers)return 0;
                GpuVertex out{int16_t(int64_t(v.origin[0])-f->relative_origin[0]+x.x),int16_t(int64_t(v.origin[1])-f->relative_origin[1]+x.y),int16_t(int64_t(v.origin[2])-f->relative_origin[2]+x.z),x.u,x.v,x.layer,{},x.face,0};
                std::memcpy(out.rgba,x.rgba,4);batch.vertices.push_back(out);
            }
            for(unsigned j=0;j<v.indices;++j){uint32_t index=v.index_data[j];if(index>=v.vertices)return 0;(j<v.opaque_indices?batch.opaque:batch.cutout).push_back(base+index);}
        }
        if(compact){batch.shortIndices.reserve(no+nc);for(auto x:batch.opaque)batch.shortIndices.push_back(uint16_t(x));for(auto x:batch.cutout)batch.shortIndices.push_back(uint16_t(x));}
        }
        // Reject changes before submission; provider must serialize edits
        // with frame ownership for future in-game handoff.
        for(unsigned i=0;i<f->mesh_count;++i)if(!osmium_renderer_mesh_current(f->source,f->meshes[i]))return 0;
        if(!o->context.bind())return -1;
        struct Release{Context& ctx;~Release(){ctx.release();}} release{o->context};
        glBindVertexArray(o->vao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,o->texture);
        Arena::Slot* slot=nullptr;size_t vb=nv*sizeof(GpuVertex),ib=(no+nc)*indexSize;
        if(ib){
            if(reuse){slot=o->residentSlot;glBindBuffer(GL_ARRAY_BUFFER,slot->v);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,slot->i);}
            else{o->residentSlot=nullptr;slot=o->arena->acquire(vb,ib);if(!slot)return 0;
            glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(vb),batch.vertices.data());
            if(compact)glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,GLsizeiptr(ib),batch.shortIndices.data());
            else{if(no)glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,GLsizeiptr(no*4),batch.opaque.data());
            if(nc)glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,GLintptr(no*4),GLsizeiptr(nc*4),batch.cutout.data());}
            if(glGetError()!=GL_NO_ERROR){slot->poisoned=true;return -1;}
            }
            glVertexAttribPointer(0,3,GL_SHORT,GL_FALSE,sizeof(GpuVertex),reinterpret_cast<void*>(offsetof(GpuVertex,x)));
            glVertexAttribPointer(1,2,GL_UNSIGNED_BYTE,GL_FALSE,sizeof(GpuVertex),reinterpret_cast<void*>(offsetof(GpuVertex,u)));
            glVertexAttribIPointer(2,1,GL_UNSIGNED_SHORT,sizeof(GpuVertex),reinterpret_cast<void*>(offsetof(GpuVertex,layer)));
            glVertexAttribPointer(3,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(GpuVertex),reinterpret_cast<void*>(offsetof(GpuVertex,rgba)));
            for(unsigned i=0;i<4;++i)glEnableVertexAttribArray(i);
        }
        glUseProgram(o->p);glUniformMatrix4fv(glGetUniformLocation(o->p,"mvp"),1,GL_FALSE,f->view_projection);
        glUniform1i(glGetUniformLocation(o->p,"tiles"),0);auto cut=glGetUniformLocation(o->p,"cutout");
        glViewport(0,0,GLsizei(o->width),GLsizei(o->height));glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glFrontFace(GL_CCW);glDisable(GL_BLEND);glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
        glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        if(no){glUniform1i(cut,0);glDrawElements(GL_TRIANGLES,GLsizei(no),compact?GL_UNSIGNED_SHORT:GL_UNSIGNED_INT,nullptr);++stats->draws;}
        if(nc){glUniform1i(cut,1);glDrawElements(GL_TRIANGLES,GLsizei(nc),compact?GL_UNSIGNED_SHORT:GL_UNSIGNED_INT,reinterpret_cast<void*>(uintptr_t(no)*indexSize));++stats->draws;}
        if(slot)o->arena->retire(*slot);else glFlush();
        stats->vertices=uint32_t(nv);stats->indices=uint32_t(no+nc);stats->opaque_indices=uint32_t(no);stats->cutout_indices=uint32_t(nc);
        stats->reserved_buffer_bytes=o->arena->bytes();stats->upload_bytes=reuse?0:vb+ib;
        stats->cpu_submit_us=uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count());
        if(pixels)glReadPixels(0,0,GLsizei(o->width),GLsizei(o->height),GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        if(glGetError()!=GL_NO_ERROR){o->residentSlot=nullptr;return -1;}
        if(slot&&!slot->poisoned){o->resident=key;o->residentSlot=slot;}
        return 1;
    }catch(...){o->residentSlot=nullptr;return -1;}
}
}
namespace osmium::renderer {
LabReport run_lab(bool borrow){
    LabReport report;auto begin=std::chrono::steady_clock::now();
    std::unique_ptr<OsmiumRendererV1,decltype(&osmium_renderer_destroy)> engine(osmium_renderer_create(1),osmium_renderer_destroy);
    if(!engine||!osmium_renderer_begin_world(engine.get(),1)){report.result=-1;return report;}
    std::vector<OsmiumVoxelV1> voxels(OSMIUM_VOXEL_COUNT);for(auto& x:voxels)x.kind=OSMIUM_AIR;
    for(int z=1;z<=16;++z)for(int y=1;y<=16;++y)for(int x=1;x<=16;++x)fill_cube(voxels[x+18*y+324*z],OSMIUM_OPAQUE_CUBE,0,40,200,80);
    OsmiumSectionV1 input{sizeof(input),OSMIUM_SNAPSHOT_CERTIFIED,1,1,1,0,{0,0,0},1,voxels.data()};
    if(!osmium_renderer_submit(engine.get(),&input,0)){report.result=-2;return report;}
    std::unique_ptr<OsmiumMeshV1,decltype(&osmium_renderer_mesh_release)> mesh(nullptr,osmium_renderer_mesh_release);
    for(unsigned i=0;i<200&&!mesh;++i){mesh.reset(osmium_renderer_take(engine.get()));if(!mesh)std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    OsmiumMeshViewV1 view{};view.struct_size=sizeof(view);
    if(!mesh||!osmium_renderer_mesh_view(mesh.get(),&view)||view.status||view.quads!=6){report.result=-3;return report;}
    report.faces=view.visible_faces;report.vertices=view.vertices;report.indices=view.indices;
    report.cpu_us=uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count());
    uint8_t tex[]={255,255,255,255};OsmiumGlesConfigV1 config{sizeof(config),64,64,1,1,1,uint32_t(borrow),1,tex,sizeof(tex)};
    std::unique_ptr<OsmiumGlesV1,decltype(&osmium_renderer_gles_destroy)> target(osmium_renderer_gles_create(&config),osmium_renderer_gles_destroy);
    if(!target){report.result=-4;return report;}
    auto* h=mesh.get();const OsmiumMeshV1* list[]={h};OsmiumGlesFrameV1 frame{};frame.struct_size=sizeof(frame);frame.mesh_count=1;frame.world_generation=1;frame.source=engine.get();frame.meshes=list;
    const float matrix[]={.1f,0,0,0,0,.1f,0,0,0,0,.05f,0,-.8f,-.8f,-.8f,1};std::copy_n(matrix,16,frame.view_projection);
    std::array<uint8_t,64*64*4> pixels{};OsmiumGlesStatsV1 stats{};stats.struct_size=sizeof(stats);
    int result=osmium_renderer_gles_draw(target.get(),&frame,&stats,pixels.data(),pixels.size());
    report.draws=stats.draws;report.gpu_bytes=stats.reserved_buffer_bytes;
    for(unsigned i=0;i<64*64;++i)if(pixels[i*4+1]>150&&pixels[i*4]<80)++report.pixels;
    report.result=result==1&&report.pixels>1000&&pixels[(32+32*64)*4+1]>150?1:-7;return report;
}

CaptureReport render_capture_model(const OsmiumNativeSectionV1& s,bool borrow){
    CaptureReport out;out.ticket=s.capture_ticket;
    std::vector<OsmiumVoxelV1> cells;unsigned occupied=0;
    if(!make_capture_model(s,cells,occupied)){out.result=-1;return out;}
    out.occupied=occupied;
    std::unique_ptr<OsmiumRendererV1,decltype(&osmium_renderer_destroy)> engine(osmium_renderer_create(1),osmium_renderer_destroy);
    if(!engine||!osmium_renderer_begin_world(engine.get(),s.world_generation)){out.result=-2;return out;}
    // Certification here describes only the original symbolic diagnostic model.
    OsmiumSectionV1 input{sizeof(input),OSMIUM_SNAPSHOT_CERTIFIED,s.world_generation,1,1,0,{0,0,0},1,cells.data()};
    if(!osmium_renderer_submit(engine.get(),&input,0)){out.result=-3;return out;}
    std::unique_ptr<OsmiumMeshV1,decltype(&osmium_renderer_mesh_release)> mesh(nullptr,osmium_renderer_mesh_release);
    for(unsigned i=0;i<200&&!mesh;++i){mesh.reset(osmium_renderer_take(engine.get()));if(!mesh)std::this_thread::sleep_for(std::chrono::milliseconds(2));}
    OsmiumMeshViewV1 view{};view.struct_size=sizeof(view);
    if(!mesh||!osmium_renderer_mesh_view(mesh.get(),&view)||view.status){out.result=-4;return out;}
    uint8_t tex[]={255,255,255,255};OsmiumGlesConfigV1 cfg{sizeof(cfg),128,128,1,1,1,uint32_t(borrow),1,tex,sizeof(tex)};
    std::unique_ptr<OsmiumGlesV1,decltype(&osmium_renderer_gles_destroy)> target(osmium_renderer_gles_create(&cfg),osmium_renderer_gles_destroy);
    if(!target){out.result=-5;return out;}
    const OsmiumMeshV1* list[]={mesh.get()};OsmiumGlesFrameV1 f{};f.struct_size=sizeof(f);f.mesh_count=1;f.world_generation=s.world_generation;f.source=engine.get();f.meshes=list;
    // Orthographic isometric view of the symbolic section, not game camera.
    const float mat[]={.05f,-.025f,.02f,0,0,.055f,.02f,0,-.05f,-.025f,.02f,0,0,-.04f,-.48f,1};
    std::copy_n(mat,16,f.view_projection);f.special_camera=1;
    std::array<uint8_t,128*128*4> pixels{};OsmiumGlesStatsV1 st{};st.struct_size=sizeof(st);
    if(osmium_renderer_gles_draw(target.get(),&f,&st,pixels.data(),pixels.size())!=1){out.result=-6;return out;}
    out.vertices=st.vertices;out.indices=st.indices;out.draws=st.draws;out.upload=st.upload_bytes;
    for(unsigned i=0;i<128*128;++i)if(pixels[4*i]||pixels[4*i+1]||pixels[4*i+2])++out.pixels;
    if(osmium_renderer_gles_draw(target.get(),&f,&st,nullptr,0)!=1){out.result=-7;return out;}
    out.secondUpload=st.upload_bytes;out.result=(occupied==0?out.pixels==0:out.pixels>0)&&!out.secondUpload?1:-8;
    return out;
}
}

namespace osmium::renderer {
namespace {
constexpr char terrainVs[]=R"(#version 300 es
precision highp float;
layout(location=0) in vec3 position;
layout(location=1) in vec2 uv;
layout(location=2) in vec2 lightUv;
layout(location=3) in vec4 color;
uniform mat4 vp;
out vec2 texUV,lightUV;
out vec4 tint;
void main(){gl_Position=vp*vec4(position,1.0);texUV=uv;lightUV=lightUv;tint=color;}
)";
constexpr char terrainFs[]=R"(#version 300 es
precision highp float;
in vec2 texUV,lightUV;
in vec4 tint;
uniform sampler2D atlas,lightmap;
uniform int mode;
uniform float cutoff;
out vec4 frag;
void main(){
    vec4 base=texture(atlas,texUV)*tint;
    if(mode==1&&base.a<cutoff)discard;
    vec3 rgb=base.rgb*texture(lightmap,lightUV).rgb;
    frag=vec4(rgb,mode==2?base.a:1.0);
}
)";
GLuint terrain_program(){
    auto a=shader(GL_VERTEX_SHADER,terrainVs),b=shader(GL_FRAGMENT_SHADER,terrainFs);GLuint p=0;
    if(a&&b){p=glCreateProgram();if(p){glAttachShader(p,a);glAttachShader(p,b);glLinkProgram(p);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);p=0;}}}
    if(a)glDeleteShader(a);if(b)glDeleteShader(b);return p;
}
struct TerrainRun {uint32_t material,pass,first,count;};
struct TerrainBatch {
    std::vector<OsmiumTerrainVertexV1> vertices;std::vector<uint32_t> indices;std::vector<TerrainRun> runs;
};
bool make_batch(const OsmiumTerrainFrameV1* frame,const OsmiumTerrainCameraV1& camera,TerrainBatch& out){
    std::map<const OsmiumTerrainVertexV1*,uint32_t,std::less<>> bases;
    out.vertices.clear();out.indices.clear();out.runs.clear();
    for(unsigned i=0;i<osmium_terrain_frame_count(frame);++i){
        OsmiumTerrainDrawViewV1 d{};d.struct_size=sizeof(d);
        if(!osmium_terrain_frame_draw(frame,i,&d)||!d.vertices||!d.indices||!d.index_count)return false;
        auto it=bases.find(d.vertices);uint32_t base;
        size_t extra=it==bases.end()?size_t(d.vertex_count)*sizeof(OsmiumTerrainVertexV1):0;
        size_t bytes=out.vertices.size()*sizeof(OsmiumTerrainVertexV1)+out.indices.size()*4;
        if(bytes>Arena::budget||extra>Arena::budget-bytes||size_t(d.index_count)*4>Arena::budget-bytes-extra)return false;
        if(it==bases.end()){
            base=uint32_t(out.vertices.size());bases.emplace(d.vertices,base);
            for(unsigned k=0;k<d.vertex_count;++k){
                auto v=d.vertices[k];for(unsigned j=0;j<3;++j){double x=double(d.origin[j])-camera.relative_origin[j]+v.position[j];if(std::abs(x)>32768)return false;v.position[j]=float(x);}
                out.vertices.push_back(v);
            }
        }else base=it->second;
        if(out.runs.empty()||out.runs.back().material!=d.material||out.runs.back().pass!=d.pass)out.runs.push_back({d.material,d.pass,uint32_t(out.indices.size()),0});
        for(unsigned j=0;j<d.index_count;++j){if(d.indices[j]>=d.vertex_count)return false;out.indices.push_back(base+d.indices[j]);}
        out.runs.back().count+=d.index_count;
    }return true;
}
struct TexturePair{GLuint atlas=0,light=0;uint32_t twoSided=0;float cutoff=0;size_t bytes=0;};
bool texture_image(GLuint& object,unsigned w,unsigned h,const uint8_t* data,bool linear){
    glGenTextures(1,&object);if(!object)return false;glBindTexture(GL_TEXTURE_2D,object);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,GLsizei(w),GLsizei(h),0,GL_RGBA,GL_UNSIGNED_BYTE,data);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,linear?GL_LINEAR:GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,linear?GL_LINEAR:GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    return glGetError()==GL_NO_ERROR;
}
void delete_pair(TexturePair& p){if(p.atlas)glDeleteTextures(1,&p.atlas);if(p.light)glDeleteTextures(1,&p.light);p={};}
bool same_batch(const TerrainBatch& a,const TerrainBatch& b){
    static_assert(sizeof(OsmiumTerrainVertexV1)==32);
    return a.vertices.size()==b.vertices.size()&&a.indices==b.indices&&(a.vertices.empty()||!std::memcmp(a.vertices.data(),b.vertices.data(),a.vertices.size()*sizeof(OsmiumTerrainVertexV1)));
}
}
}
struct OsmiumTerrainGpuV1{
    Context context;std::unique_ptr<Arena> arena;TerrainBatch batch,resident;Arena::Slot* slot=nullptr;
    std::map<uint32_t,TexturePair> textures;
    uint64_t owner=0,world=0,epoch=0;size_t textureLimit=0,textureBytes=0;unsigned width=0,height=0;
    GLuint p=0,vao=0;GLint vp=-1,mode=-1,cutoff=-1;
    const std::thread::id thread=std::this_thread::get_id();
    void clear_textures(){for(auto& [id,t]:textures)delete_pair(t);textures.clear();textureBytes=0;}
    ~OsmiumTerrainGpuV1(){
        if(eglGetCurrentContext()!=context.context)context.bind();
        if(context.context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context.context){arena.reset();clear_textures();if(vao)glDeleteVertexArrays(1,&vao);if(p)glDeleteProgram(p);context.release();}
    }
};
extern "C" {
OsmiumTerrainGpuV1* osmium_terrain_gpu_create(const OsmiumTerrainGpuConfigV1* cfg){
    if(!cfg||cfg->struct_size!=sizeof(*cfg)||!cfg->width||!cfg->height||cfg->width>2048||cfg->height>2048||cfg->borrow_display>1||cfg->texture_limit<1024||cfg->texture_limit>128u*1024*1024||eglGetCurrentContext()!=EGL_NO_CONTEXT)return nullptr;
    try{
        auto o=std::make_unique<OsmiumTerrainGpuV1>();if(!o->context.start(cfg->borrow_display!=0,cfg->width,cfg->height))return nullptr;
        o->width=cfg->width;o->height=cfg->height;o->textureLimit=cfg->texture_limit;o->p=terrain_program();if(!o->p)return nullptr;
        glUseProgram(o->p);o->vp=glGetUniformLocation(o->p,"vp");o->mode=glGetUniformLocation(o->p,"mode");o->cutoff=glGetUniformLocation(o->p,"cutoff");
        auto atlas=glGetUniformLocation(o->p,"atlas"),light=glGetUniformLocation(o->p,"lightmap");
        if(o->vp<0||o->mode<0||o->cutoff<0||atlas<0||light<0)return nullptr;
        glUniform1i(atlas,0);glUniform1i(light,1);glGenVertexArrays(1,&o->vao);if(!o->vao||glGetError()!=GL_NO_ERROR)return nullptr;
        o->arena=std::make_unique<Arena>();if(!o->context.release())return nullptr;return o.release();
    }catch(...){return nullptr;}
}
int osmium_terrain_gpu_destroy(OsmiumTerrainGpuV1* o){if(!o||o->thread!=std::this_thread::get_id()||eglGetCurrentContext()!=EGL_NO_CONTEXT)return 0;delete o;return 1;}
int osmium_terrain_gpu_render(OsmiumTerrainGpuV1* o,OsmiumTerrainSceneV1* scene,const OsmiumTerrainFrameV1* frame,OsmiumTerrainGpuStatsV1* stats,uint8_t* pixels,size_t bytes){
    if(!o||!scene||!frame||!stats||stats->struct_size!=sizeof(*stats)||o->thread!=std::this_thread::get_id()||eglGetCurrentContext()!=EGL_NO_CONTEXT||(pixels&&bytes<size_t(o->width)*o->height*4))return 0;
    *stats={};stats->struct_size=sizeof(*stats);OsmiumTerrainCameraV1 camera{};camera.struct_size=sizeof(camera);uint64_t owner=0,rev=0;
    if(!osmium_terrain_frame_current(scene,frame)||!osmium_terrain_frame_camera(frame,&camera,&owner,&rev))return 0;
    try{
        if(!make_batch(frame,camera,o->batch)||!osmium_terrain_frame_current(scene,frame))return 0;
        if(!o->context.bind())return -1;
        struct Release{Context& c;~Release(){c.release();}} release{o->context};
        if(o->owner!=owner||o->world!=camera.world||o->epoch!=camera.material_epoch){o->clear_textures();o->owner=owner;o->world=camera.world;o->epoch=camera.material_epoch;}
        for(auto& run:o->batch.runs)if(!o->textures.count(run.material)){
            OsmiumTerrainMaterialV1 m{};m.struct_size=sizeof(m);if(!osmium_terrain_frame_material(frame,run.material,&m)||m.pass!=run.pass)return 0;
            size_t cost=m.atlas_bytes+m.light_bytes;if(cost>o->textureLimit-o->textureBytes)return 0;
            GLint max=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&max);if(max<=0||m.atlas_width>unsigned(max)||m.atlas_height>unsigned(max)||m.light_width>unsigned(max)||m.light_height>unsigned(max))return 0;
            auto& t=o->textures.try_emplace(run.material).first->second;t.twoSided=m.two_sided;t.cutoff=m.alpha_cutoff;t.bytes=cost;
            glActiveTexture(GL_TEXTURE0);
            if(!texture_image(t.atlas,m.atlas_width,m.atlas_height,m.atlas_rgba,m.linear_filter!=0)||!texture_image(t.light,m.light_width,m.light_height,m.light_rgba,true)){delete_pair(t);o->textures.erase(run.material);return -1;}
            o->textureBytes+=cost;
        }
        auto& b=o->batch;size_t vb=b.vertices.size()*sizeof(OsmiumTerrainVertexV1),ib=b.indices.size()*4;
        bool reuse=ib&&o->slot&&!o->slot->poisoned&&same_batch(b,o->resident);
        Arena::Slot* selected=nullptr;glBindVertexArray(o->vao);
        if(ib){
            if(reuse){selected=o->slot;glBindBuffer(GL_ARRAY_BUFFER,selected->v);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,selected->i);}
            else{o->slot=nullptr;selected=o->arena->acquire(vb,ib);if(!selected)return 0;glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(vb),b.vertices.data());glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,GLsizeiptr(ib),b.indices.data());if(glGetError()!=GL_NO_ERROR){selected->poisoned=true;return -1;}}
            glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(OsmiumTerrainVertexV1),reinterpret_cast<void*>(offsetof(OsmiumTerrainVertexV1,position)));
            glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(OsmiumTerrainVertexV1),reinterpret_cast<void*>(offsetof(OsmiumTerrainVertexV1,uv)));
            glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,sizeof(OsmiumTerrainVertexV1),reinterpret_cast<void*>(offsetof(OsmiumTerrainVertexV1,light_uv)));
            glVertexAttribPointer(3,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(OsmiumTerrainVertexV1),reinterpret_cast<void*>(offsetof(OsmiumTerrainVertexV1,color)));
            for(unsigned i=0;i<4;++i)glEnableVertexAttribArray(i);
        }
        glViewport(0,0,GLsizei(o->width),GLsizei(o->height));glUseProgram(o->p);glUniformMatrix4fv(o->vp,1,GL_FALSE,camera.vp);
        glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);glFrontFace(GL_CCW);glCullFace(GL_BACK);glDisable(GL_BLEND);glDisable(GL_PRIMITIVE_RESTART_FIXED_INDEX);
        glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        for(auto& run:b.runs){
            auto& t=o->textures.at(run.material);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,t.atlas);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,t.light);
            glUniform1i(o->mode,GLint(run.pass));glUniform1f(o->cutoff,t.cutoff);if(t.twoSided)glDisable(GL_CULL_FACE);else glEnable(GL_CULL_FACE);
            if(run.pass==OSMIUM_TERRAIN_TRANSLUCENT){glDepthMask(GL_FALSE);glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);++stats->translucent_draws;}
            else{glDepthMask(GL_TRUE);glDisable(GL_BLEND);if(run.pass==OSMIUM_TERRAIN_CUTOUT)++stats->cutout_draws;else ++stats->opaque_draws;}
            glDrawElements(GL_TRIANGLES,GLsizei(run.count),GL_UNSIGNED_INT,reinterpret_cast<void*>(uintptr_t(run.first)*4));++stats->draws;
        }
        if(selected)o->arena->retire(*selected);else glFlush();
        stats->vertices=uint32_t(b.vertices.size());stats->indices=uint32_t(b.indices.size());stats->upload_bytes=reuse?0:vb+ib;stats->buffer_bytes=o->arena->bytes();stats->texture_bytes=o->textureBytes;
        if(pixels)glReadPixels(0,0,GLsizei(o->width),GLsizei(o->height),GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        if(glGetError()!=GL_NO_ERROR){o->slot=nullptr;return -1;}
        if(selected&&!selected->poisoned&&!reuse){o->resident.vertices.swap(b.vertices);o->resident.indices.swap(b.indices);o->slot=selected;}return 1;
    }catch(...){o->slot=nullptr;return -1;}
}
}
