#include "gles_backend.h"
#include "mesh.h"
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
    void retire(Slot& s){s.fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);if(!s.fence)s.poisoned=true;glFlush();}
    size_t bytes()const{size_t n=0;for(auto& s:slots)n+=s.vb+s.ib;return n;}
    ~Arena(){if(owner!=eglGetCurrentContext())return;for(auto& s:slots){if(s.fence)glDeleteSync(s.fence);if(s.v)glDeleteBuffers(1,&s.v);if(s.i)glDeleteBuffers(1,&s.i);}}
};
struct Context{
    EGLDisplay display=EGL_NO_DISPLAY;EGLSurface surface=EGL_NO_SURFACE;EGLContext context=EGL_NO_CONTEXT;bool owned=false;
    bool start(bool borrow){
        if(eglGetCurrentContext()!=EGL_NO_CONTEXT)return false;
        display=eglGetDisplay(EGL_DEFAULT_DISPLAY);if(display==EGL_NO_DISPLAY)return false;
        if(borrow){if(!eglQueryString(display,EGL_VERSION))return false;}else{if(!eglInitialize(display,nullptr,nullptr))return false;owned=true;}
        if(!eglBindAPI(EGL_OPENGL_ES_API))return false;
        EGLConfig cfg{};EGLint n=0;const EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};
        if(!eglChooseConfig(display,attrs,&cfg,1,&n)||n<1)return false;
        const EGLint size[]={EGL_WIDTH,64,EGL_HEIGHT,64,EGL_NONE},version[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        surface=eglCreatePbufferSurface(display,cfg,size);context=eglCreateContext(display,cfg,EGL_NO_CONTEXT,version);
        return surface!=EGL_NO_SURFACE&&context!=EGL_NO_CONTEXT&&eglMakeCurrent(display,surface,surface,context);
    }
    ~Context(){if(display==EGL_NO_DISPLAY)return;if(context!=EGL_NO_CONTEXT&&eglGetCurrentContext()==context)eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);if(context!=EGL_NO_CONTEXT)eglDestroyContext(display,context);if(surface!=EGL_NO_SURFACE)eglDestroySurface(display,surface);if(owned)eglTerminate(display);}
};
}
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
    Context ctx;if(!ctx.start(borrow)){report.result=-4;return report;}
    GLuint p=program();if(!p){report.result=-5;return report;}
    GLuint vao=0,texture=0;glGenVertexArrays(1,&vao);glBindVertexArray(vao);
    glGenTextures(1,&texture);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D_ARRAY,texture);
    const uint8_t tex[]={255,255,255,255};
    glTexImage3D(GL_TEXTURE_2D_ARRAY,0,GL_RGBA8,1,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,tex);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D_ARRAY,GL_TEXTURE_WRAP_T,GL_REPEAT);
    {
        Arena arena;auto vb=size_t(view.vertices)*sizeof(OsmiumVertexV1),ib=size_t(view.indices)*sizeof(uint32_t);auto* slot=arena.acquire(vb,ib);
        if(!slot)report.result=-6;else{
            glBufferSubData(GL_ARRAY_BUFFER,0,GLsizeiptr(vb),view.vertex_data);glBufferSubData(GL_ELEMENT_ARRAY_BUFFER,0,GLsizeiptr(ib),view.index_data);
            glVertexAttribPointer(0,3,GL_UNSIGNED_BYTE,GL_FALSE,sizeof(OsmiumVertexV1),reinterpret_cast<void*>(offsetof(OsmiumVertexV1,x)));
            glVertexAttribPointer(1,2,GL_UNSIGNED_BYTE,GL_FALSE,sizeof(OsmiumVertexV1),reinterpret_cast<void*>(offsetof(OsmiumVertexV1,u)));
            glVertexAttribIPointer(2,1,GL_UNSIGNED_SHORT,sizeof(OsmiumVertexV1),reinterpret_cast<void*>(offsetof(OsmiumVertexV1,layer)));
            glVertexAttribPointer(3,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(OsmiumVertexV1),reinterpret_cast<void*>(offsetof(OsmiumVertexV1,rgba)));for(unsigned i=0;i<4;++i)glEnableVertexAttribArray(i);
            glUseProgram(p);const float matrix[]={.1f,0,0,0,0,.1f,0,0,0,0,.05f,0,-.8f,-.8f,-.8f,1};
            glUniformMatrix4fv(glGetUniformLocation(p,"mvp"),1,GL_FALSE,matrix);glUniform1i(glGetUniformLocation(p,"tiles"),0);auto cut=glGetUniformLocation(p,"cutout");
            glViewport(0,0,64,64);glEnable(GL_DEPTH_TEST);glEnable(GL_CULL_FACE);glCullFace(GL_BACK);glFrontFace(GL_CCW);glDisable(GL_BLEND);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            if(view.opaque_indices){glUniform1i(cut,0);glDrawElements(GL_TRIANGLES,GLsizei(view.opaque_indices),GL_UNSIGNED_INT,nullptr);++report.draws;}
            if(view.cutout_indices){glUniform1i(cut,1);glDrawElements(GL_TRIANGLES,GLsizei(view.cutout_indices),GL_UNSIGNED_INT,reinterpret_cast<void*>(uintptr_t(view.opaque_indices)*4));++report.draws;}
            arena.retire(*slot);report.gpu_bytes=arena.bytes();
            // Synchronous readback is limited to this explicit isolated lab.
            std::array<uint8_t,64*64*4> pixels{};glReadPixels(0,0,64,64,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            for(unsigned i=0;i<64*64;++i)if(pixels[i*4+1]>150&&pixels[i*4]<80)++report.pixels;
            report.result=report.pixels>1000&&pixels[(32+32*64)*4+1]>150&&glGetError()==GL_NO_ERROR?1:-7;
        }
    }
    glDeleteTextures(1,&texture);glDeleteVertexArrays(1,&vao);glDeleteProgram(p);return report;
}
}
