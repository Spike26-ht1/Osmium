#include "live_terrain.h"
#include "native_render_policy.h"
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <sstream>
#include <algorithm>
namespace osmium::renderer::live {
namespace {
using namespace osmium::renderer::native;
std::atomic<bool> requested{false};
std::atomic<unsigned> maxDraws{32};
std::atomic<uint64_t> replaced{0},indices{0},rejected{0},compileFailed{0},eligibleFrames{0},attempts{0},scanned{0},contracts{0};
constexpr char vs[]=R"(#version 300 es
precision highp float;
precision highp int;
in vec3 position;
in vec4 color;
in vec2 packedUV,packedLight;
uniform mat4 model,viewProjection;
uniform vec3 fogEye,fogRange;
uniform float fogAlpha;
out highp vec3 tint;
out highp vec2 lm;
centroid out highp vec2 uv;
out highp float fog;
void main(){
    vec4 p=model*vec4(position,1.0);
    gl_Position=viewProjection*p;
    uvec2 u=uvec2(round(clamp(packedUV,0.0,1.0)*65535.0));
    vec2 signUV=mix(vec2(-1.0),vec2(1.0),vec2((u>>15u)&uvec2(1u)));
    uv=vec2(u&uvec2(32767u))*(2.0/65535.0)+signUV/32768.0;
    uint light=uint(round(clamp(packedLight.y,0.0,1.0)*65535.0));
    lm=vec2((light>>4u)&15u,light&15u)/15.0;
    tint=color.rgb;
    fog=clamp((length(fogEye-p.xyz)/fogRange.z+fogAlpha-fogRange.x)/(fogRange.y-fogRange.x),0.0,1.0);
}
)";
constexpr char fs[]=R"(#version 300 es
precision highp float;
in highp vec3 tint;
in highp vec2 lm;
centroid in highp vec2 uv;
in highp float fog;
uniform sampler2D atlas,lightmap;
uniform vec3 fogColor;
layout(location=0) out vec4 outputColor;
void main(){
    vec4 tile=texture(atlas,uv);
    if(tile.a<0.5)discard;
    outputColor=vec4(mix(tile.rgb*tint*texture(lightmap,lm).rgb,fogColor,fog),tile.a);
}
)";
struct Contract {
    GLint model=-1,view=-1,proj=-1,vp=-1,eye=-1,fog=-1,fogAlpha=-1,fogColor=-1,sub=-1,mesh=-1,atlas=-1,light=-1;
    std::array<GLint,4> attr{};
};
struct Program {
    GLuint id=0;std::array<GLint,4> attr{};
    GLint model=-1,vp=-1,eye=-1,range=-1,alpha=-1,color=-1,atlas=-1,light=-1;
};
struct Entry{GLuint native=0;bool valid=false;Contract c{};};
thread_local EGLContext owner=EGL_NO_CONTEXT;
thread_local bool active=false,inside=false;
thread_local unsigned used=0,checks=0,entryCount=0;
thread_local std::array<Entry,32> entries{};
thread_local Program program{};
thread_local bool failed=false;
GLuint compile(GLenum kind,const char* s){
    auto id=glCreateShader(kind);if(!id)return 0;
    glShaderSource(id,1,&s,nullptr);glCompileShader(id);GLint ok=0;glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){glDeleteShader(id);return 0;}return id;
}
bool make_program(const std::array<GLint,4>& attr){
    if(program.id)return program.attr==attr;
    if(failed)return false;
    GLuint a=compile(GL_VERTEX_SHADER,vs),b=compile(GL_FRAGMENT_SHADER,fs),p=0;
    if(a&&b){p=glCreateProgram();if(p){
        glAttachShader(p,a);glAttachShader(p,b);
        const char* names[]={"position","color","packedUV","packedLight"};
        for(unsigned i=0;i<4;++i)glBindAttribLocation(p,GLuint(attr[i]),names[i]);
        glLinkProgram(p);GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);p=0;}
    }}
    if(a)glDeleteShader(a);if(b)glDeleteShader(b);
    if(!p){failed=true;++compileFailed;return false;}
    Program q{};q.id=p;q.attr=attr;
    q.model=glGetUniformLocation(p,"model");q.vp=glGetUniformLocation(p,"viewProjection");
    q.eye=glGetUniformLocation(p,"fogEye");q.range=glGetUniformLocation(p,"fogRange");q.alpha=glGetUniformLocation(p,"fogAlpha");
    q.color=glGetUniformLocation(p,"fogColor");q.atlas=glGetUniformLocation(p,"atlas");q.light=glGetUniformLocation(p,"lightmap");
    if(q.model<0||q.vp<0||q.eye<0||q.range<0||q.alpha<0||q.color<0||q.atlas<0||q.light<0){glDeleteProgram(p);failed=true;++compileFailed;return false;}
    program=q;return true;
}
// Recognize only simple standalone terrain uniforms. Additional active
// uniforms (seasons, dithering, lighting variants, etc.) force fallback.
// This is NOT proof of shader equivalence; the opt-in is approximate.
bool inspect(GLuint p,Contract& c){
    GLint n=0;glGetProgramiv(p,GL_ACTIVE_UNIFORMS,&n);if(n<5||n>14)return false;
    for(GLuint i=0;i<GLuint(n);++i){
        char name[96]{};GLsizei len=0;GLint size=0;GLenum type=0;
        glGetActiveUniform(p,i,sizeof(name),&len,&size,&type,name);
        if(len<=0||len>=GLsizei(sizeof(name)-1)||size<=0)return false;
        GLint block=-2;glGetActiveUniformsiv(p,1,&i,GL_UNIFORM_BLOCK_INDEX,&block);if(block!=-1)return false;
        auto loc=glGetUniformLocation(p,name);if(loc<0)return false;
        auto assign=[&](GLint& dst,GLenum expected,bool array=false){if(type!=expected||(!array&&size!=1)||dst>=0)return false;dst=loc;return true;};
        bool ok=false;
        if(!std::strcmp(name,"u_model[0]")||!std::strcmp(name,"u_model"))ok=assign(c.model,GL_FLOAT_MAT4,true);
        else if(!std::strcmp(name,"u_view"))ok=assign(c.view,GL_FLOAT_MAT4);
        else if(!std::strcmp(name,"u_proj"))ok=assign(c.proj,GL_FLOAT_MAT4);
        else if(!std::strcmp(name,"u_viewProj"))ok=assign(c.vp,GL_FLOAT_MAT4);
        else if(!std::strcmp(name,"ViewPositionAndTime"))ok=assign(c.eye,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"FogAndDistanceControl"))ok=assign(c.fog,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"RenderChunkFogAlpha"))ok=assign(c.fogAlpha,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"FogColor"))ok=assign(c.fogColor,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"SubPixelOffset"))ok=assign(c.sub,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"MeshContext"))ok=assign(c.mesh,GL_FLOAT_VEC4);
        else if(!std::strcmp(name,"s_MatTexture"))ok=assign(c.atlas,GL_SAMPLER_2D);
        else if(!std::strcmp(name,"s_LightMapTexture"))ok=assign(c.light,GL_SAMPLER_2D);
        if(!ok)return false;
    }
    if(c.model<0||c.eye<0||c.fog<0||c.fogAlpha<0||c.fogColor<0||c.atlas<0||c.light<0||
       ((c.view<0||c.proj<0)&&c.vp<0))return false;
    glGetProgramiv(p,GL_ACTIVE_ATTRIBUTES,&n);if(n!=4)return false;
    for(GLuint i=0;i<GLuint(n);++i){char name[64]{};GLsizei len=0;GLint size=0;GLenum type=0;glGetActiveAttrib(p,i,sizeof(name),&len,&size,&type,name);if(size!=1)return false;
        if(!std::strcmp(name,"a_position")){if(type!=GL_FLOAT_VEC3)return false;}
        else if(!std::strcmp(name,"a_color0")){if(type!=GL_FLOAT_VEC4)return false;}
        else if(!std::strcmp(name,"a_texcoord0")||!std::strcmp(name,"a_texcoord1")){if(type!=GL_FLOAT_VEC2)return false;}
        else return false;
    }
    const char* names[]={"a_position","a_color0","a_texcoord0","a_texcoord1"};
    for(unsigned i=0;i<4;++i){c.attr[i]=glGetAttribLocation(p,names[i]);if(c.attr[i]<0)return false;}
    return true;
}
bool layout(const Contract& c){
    constexpr GLint sizes[]={3,4,2,2},types[]={GL_HALF_FLOAT,GL_UNSIGNED_BYTE,GL_UNSIGNED_SHORT,GL_UNSIGNED_SHORT},norm[]={0,1,1,1};
    GLint vao=0,ebo=0;glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&ebo);if(!vao||!ebo)return false;
    for(unsigned i=0;i<4;++i){
        GLuint k=GLuint(c.attr[i]);GLint x=0;glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&x);if(!x)return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&x);if(!x)return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_SIZE,&x);if(x!=sizes[i]&&!(i==0&&x==4))return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_TYPE,&x);if(x!=types[i])return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&x);if(x!=norm[i])return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_INTEGER,&x);if(x)return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_DIVISOR,&x);if(x)return false;
        glGetVertexAttribiv(k,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&x);if(x!=20)return false;
    }
    return true;
}
bool state_ok(){
    GLint fbo=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&fbo);if(fbo||glIsEnabled(GL_BLEND)||glIsEnabled(GL_STENCIL_TEST)||glIsEnabled(GL_RASTERIZER_DISCARD)||!glIsEnabled(GL_DEPTH_TEST))return false;
    GLboolean depth=GL_FALSE,rgba[4]{};glGetBooleanv(GL_DEPTH_WRITEMASK,&depth);glGetBooleanv(GL_COLOR_WRITEMASK,rgba);
    GLboolean tf=GL_FALSE;glGetBooleanv(GL_TRANSFORM_FEEDBACK_ACTIVE,&tf);return !tf&&depth&&rgba[0]&&rgba[1]&&rgba[2]&&rgba[3];
}
}
void set_enabled(bool v){requested=v;}
bool enabled(){return requested.load();}
void set_budget(unsigned v){maxDraws=std::clamp(v,1u,256u);}
unsigned budget(){return maxDraws.load();}
void boundary(EGLContext ctx,bool eligible){
    if(ctx!=owner){owner=ctx;program={};failed=false;} // old context resources belong to it
    if(!requested&&program.id&&ctx!=EGL_NO_CONTEXT){glDeleteProgram(program.id);program={};}
    active=requested&&eligible&&ctx!=EGL_NO_CONTEXT;
    used=checks=entryCount=0;if(active)++eligibleFrames;
}
bool replace(Draw draw,GLenum mode,GLsizei n,GLenum type,const void* ptr){
    if(!active||!requested||inside||!draw||mode!=GL_TRIANGLES||n<3||n%3||type!=GL_UNSIGNED_SHORT||reinterpret_cast<uintptr_t>(ptr)%2||used>=maxDraws||checks>=maxDraws*4)return false;
    ++checks;++scanned;
    if(eglGetCurrentContext()!=owner)return false;
    GLint original=0;glGetIntegerv(GL_CURRENT_PROGRAM,&original);if(original<=0||GLuint(original)==program.id)return false;
    Entry* e=nullptr;for(unsigned i=0;i<entryCount;++i)if(entries[i].native==GLuint(original)){e=&entries[i];break;}
    if(!e){if(entryCount==entries.size())return false;e=&entries[entryCount++];*e={};e->native=GLuint(original);e->valid=inspect(e->native,e->c);if(e->valid)++contracts;}
    if(!e->valid)return false;
    ++attempts;
    auto& c=e->c;
    if(!state_ok()||!layout(c)){++rejected;return false;}
    float model[16],vp[16],eye[4],fog[4],alpha[4],color[4],sub[4]{},mesh[4]{};
    auto uniform=[&](GLint loc,float* a,unsigned count){glGetUniformfv(GLuint(original),loc,a);return finite(a,count);};
    if(!uniform(c.model,model,16)||!uniform(c.eye,eye,4)||!uniform(c.fog,fog,4)||!uniform(c.fogAlpha,alpha,4)||!uniform(c.fogColor,color,4)||
       (c.sub>=0&&!uniform(c.sub,sub,4))||(c.mesh>=0&&!uniform(c.mesh,mesh,4))){++rejected;return false;}
    if(c.view>=0&&c.proj>=0){float v[16],p[16];if(!uniform(c.view,v,16)||!uniform(c.proj,p,16)){++rejected;return false;}
        p[8]+=sub[0];p[9]-=sub[1];multiply(p,v,vp);
    }else{if(!uniform(c.vp,vp,16)||std::abs(sub[0])+std::abs(sub[1])>1e-6f){++rejected;return false;}}
    if(!perspective(vp)){++rejected;return false;}
    if(mesh[0]>.5f){fog[0]=.99f;fog[1]=1;fog[2]=100000;}
    if(fog[2]<=0||fog[1]-fog[0]<1e-5f){++rejected;return false;}
    GLint atlas=0,light=0,units=0;glGetUniformiv(GLuint(original),c.atlas,&atlas);glGetUniformiv(GLuint(original),c.light,&light);
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&units);if(atlas<0||atlas>=units||light<0||light>=units||atlas==light){++rejected;return false;}
    if(!make_program(c.attr)){++rejected;return false;}
    // The only state changed is current program and uniforms of our own
    // program. Original VAO, indices, texture units, samplers, depth and
    // framebuffer remain unchanged. Exactly one draw is issued.
    inside=true;
    glUseProgram(program.id);GLint bound=0;glGetIntegerv(GL_CURRENT_PROGRAM,&bound);
    if(GLuint(bound)!=program.id){glUseProgram(GLuint(original));inside=false;++rejected;return false;}
    glUniformMatrix4fv(program.model,1,GL_FALSE,model);glUniformMatrix4fv(program.vp,1,GL_FALSE,vp);
    glUniform3fv(program.eye,1,eye);glUniform3fv(program.range,1,fog);glUniform1f(program.alpha,alpha[0]);glUniform3fv(program.color,1,color);
    glUniform1i(program.atlas,atlas);glUniform1i(program.light,light);
    draw(mode,n,type,ptr);
    glUseProgram(GLuint(original));inside=false;++used;++replaced;indices.fetch_add(uint64_t(n),std::memory_order_relaxed);return true;
}
std::string report(){
    std::ostringstream s;s<<" renderer_live_requested="<<requested.load()<<" renderer_live_budget="<<maxDraws.load()<<" renderer_live_frames="<<eligibleFrames.load()<<" renderer_live_scanned="<<scanned.load()<<" renderer_live_contracts="<<contracts.load()<<" renderer_live_candidates="<<attempts.load()<<" renderer_live_rejected="<<rejected.load()<<" renderer_live_compile_failed="<<compileFailed.load()<<" renderer_live_replaced="<<replaced.load()<<" renderer_live_indices="<<indices.load();return s.str();
}
}
