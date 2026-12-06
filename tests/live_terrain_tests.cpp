#include "renderer/live_terrain.h"
#include <array>
#include <iostream>
#include <cstddef>
#include <cstring>
using namespace osmium::renderer::live;
#define CHECK(x) do{if(!(x)){std::cerr<<"Failed: " #x << '\n';return 1;}}while(0)
namespace {
GLuint original=0;unsigned calls=0;bool switched=false;
void draw(GLenum m,GLsizei n,GLenum t,const void* p){GLint id=0;glGetIntegerv(GL_CURRENT_PROGRAM,&id);switched=GLuint(id)!=original;++calls;glDrawElements(m,n,t,p);}
GLuint compile(GLenum kind,const char* s){GLuint id=glCreateShader(kind);glShaderSource(id,1,&s,nullptr);glCompileShader(id);GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);if(!ok){char log[4096];glGetShaderInfoLog(id,sizeof(log),nullptr,log);std::cerr<<log;return 0;}return id;}
constexpr char vertex[]=R"(#version 300 es
precision highp float;
in vec3 a_position;
in vec4 a_color0;
in vec2 a_texcoord0,a_texcoord1;
uniform mat4 u_model[1],u_viewProj;
uniform vec4 ViewPositionAndTime,FogAndDistanceControl,RenderChunkFogAlpha;
out vec4 col;
out vec2 uv,lm;
out float fog;
void main(){vec4 p=u_model[0]*vec4(a_position,1.0);gl_Position=u_viewProj*p;col=a_color0;uv=a_texcoord0;lm=a_texcoord1;
fog=clamp((length(ViewPositionAndTime.xyz-p.xyz)/FogAndDistanceControl.z+RenderChunkFogAlpha.x-FogAndDistanceControl.x)/(FogAndDistanceControl.y-FogAndDistanceControl.x),0.0,1.0);}
)";
constexpr char fragment[]=R"(#version 300 es
precision highp float;
in vec4 col;in vec2 uv,lm;in float fog;
uniform vec4 FogColor;
uniform sampler2D s_MatTexture,s_LightMapTexture;
out vec4 frag;
void main(){frag=mix(texture(s_MatTexture,uv)*texture(s_LightMapTexture,lm)*col,FogColor,fog);}
)";
struct Vertex{uint16_t position[4];uint8_t color[4];uint16_t uv[2],light[2];};
static_assert(sizeof(Vertex)==20);
}
int main(){
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);CHECK(d!=EGL_NO_DISPLAY&&eglInitialize(d,nullptr,nullptr)&&eglBindAPI(EGL_OPENGL_ES_API));
    EGLint cfgAttrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE};EGLConfig cfg{};EGLint count=0;
    CHECK(eglChooseConfig(d,cfgAttrs,&cfg,1,&count)&&count>0);
    EGLint sz[]={EGL_WIDTH,32,EGL_HEIGHT,32,EGL_NONE},ver[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLSurface surf=eglCreatePbufferSurface(d,cfg,sz);EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ver);
    CHECK(surf!=EGL_NO_SURFACE&&ctx!=EGL_NO_CONTEXT&&eglMakeCurrent(d,surf,surf,ctx));
    GLuint a=compile(GL_VERTEX_SHADER,vertex),b=compile(GL_FRAGMENT_SHADER,fragment);CHECK(a&&b);
    original=glCreateProgram();glAttachShader(original,a);glAttachShader(original,b);glLinkProgram(original);GLint ok=0;glGetProgramiv(original,GL_LINK_STATUS,&ok);CHECK(ok);
    glDeleteShader(a);glDeleteShader(b);glUseProgram(original);
    const float model[]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},vp[]={1,0,0,0,0,1,0,0,0,0,-1.001f,-1,0,0,-.2f,0};
    auto loc=[&](const char* name){return glGetUniformLocation(original,name);};
    glUniformMatrix4fv(loc("u_model[0]"),1,GL_FALSE,model);glUniformMatrix4fv(loc("u_viewProj"),1,GL_FALSE,vp);
    glUniform4f(loc("ViewPositionAndTime"),0,0,0,0);glUniform4f(loc("FogAndDistanceControl"),1,2,100,100);
    glUniform4f(loc("RenderChunkFogAlpha"),0,0,0,0);glUniform4f(loc("FogColor"),0,0,1,1);glUniform1i(loc("s_MatTexture"),0);glUniform1i(loc("s_LightMapTexture"),1);
    Vertex verts[]={{{0xbc00,0xbc00,0xc000,0},{255,255,255,255},{0,0},{0,0}},{{0x3c00,0xbc00,0xc000,0},{255,255,255,255},{0,0},{0,0}},{{0,0x3c00,0xc000,0},{255,255,255,255},{0,0},{0,0}}};
    uint16_t ix[]={0,1,2};GLuint vao=0,vbo=0,ebo=0,tex[2]{};
    glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenBuffers(1,&vbo);glBindBuffer(GL_ARRAY_BUFFER,vbo);glBufferData(GL_ARRAY_BUFFER,sizeof(verts),verts,GL_STATIC_DRAW);
    glGenBuffers(1,&ebo);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);glBufferData(GL_ELEMENT_ARRAY_BUFFER,sizeof(ix),ix,GL_STATIC_DRAW);
    const char* attrs[]={"a_position","a_color0","a_texcoord0","a_texcoord1"};GLint sizes[]={3,4,2,2};GLenum types[]={GL_HALF_FLOAT,GL_UNSIGNED_BYTE,GL_UNSIGNED_SHORT,GL_UNSIGNED_SHORT};
    size_t offsets[]={offsetof(Vertex,position),offsetof(Vertex,color),offsetof(Vertex,uv),offsetof(Vertex,light)};
    for(unsigned i=0;i<4;++i){GLint loc=glGetAttribLocation(original,attrs[i]);CHECK(loc>=0);glVertexAttribPointer(GLuint(loc),sizes[i],types[i],i?GL_TRUE:GL_FALSE,sizeof(Vertex),reinterpret_cast<void*>(offsets[i]));glEnableVertexAttribArray(GLuint(loc));}
    glGenTextures(2,tex);uint8_t tiles[2][4]={{200,40,20,255},{255,255,255,255}};
    for(unsigned i=0;i<2;++i){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,tex[i]);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,tiles[i]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);}
    glViewport(0,0,32,32);glEnable(GL_DEPTH_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    CHECK(glGetError()==GL_NO_ERROR);
    set_enabled(false);boundary(ctx,true);CHECK(!replace(draw,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr)&&calls==0);
    set_enabled(true);set_budget(1);boundary(ctx,true);
    CHECK(replace(draw,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr)&&calls==1&&switched);
    GLint p=0;glGetIntegerv(GL_CURRENT_PROGRAM,&p);CHECK(GLuint(p)==original);
    std::array<uint8_t,4> pix{};glReadPixels(16,16,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pix.data());
    std::cout<<"Live terrain pixel "<<unsigned(pix[0])<<","<<unsigned(pix[1])<<","<<unsigned(pix[2])<<" "<<report()<<'\n';
    CHECK(pix[0]>195&&pix[1]>35&&pix[1]<45&&pix[2]>15&&pix[2]<25&&glGetError()==GL_NO_ERROR);
    CHECK(!replace(draw,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr)&&calls==1);
    boundary(ctx,true);glEnable(GL_BLEND);CHECK(!replace(draw,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr)&&calls==1);glDisable(GL_BLEND);
    set_enabled(false);boundary(ctx,true);CHECK(!replace(draw,GL_TRIANGLES,3,GL_UNSIGNED_SHORT,nullptr));
    glGetIntegerv(GL_CURRENT_PROGRAM,&p);CHECK(GLuint(p)==original);
    glDeleteTextures(2,tex);glDeleteBuffers(1,&vbo);glDeleteBuffers(1,&ebo);glDeleteVertexArrays(1,&vao);glUseProgram(0);glDeleteProgram(original);
    eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(d,ctx);eglDestroySurface(d,surf);eglTerminate(d);
}
