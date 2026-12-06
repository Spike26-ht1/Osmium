#pragma once
#include "../renderer/native_mesh_decode.h"
#include "native_texture_staging.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <array>
#include <vector>
namespace osmium::rendercapture {
// Owns CPU copies only. Safe to transfer to the existing diagnostic worker.
struct StagedDraw {
    struct Part{uint32_t source=0;uint64_t start=0;std::vector<uint8_t> bytes;};
    OsmiumNativeDrawV1 draw{};
    uint64_t world=0,epoch=0;
    unsigned count=0;
    std::array<Part,5> parts{};
    std::array<osmium::renderer::native::TextureImage,2> textures{};
};
class Staging {
    using Bytes=osmium::renderer::native::Bytes;
    struct Part{GLuint source=0,staging=0;uint64_t start=0;size_t size=0;};
    std::array<Part,5> parts{};unsigned count=0,age=0;
    EGLContext ctx=EGL_NO_CONTEXT;GLsync fence=nullptr;
    OsmiumNativeDrawV1 draw{};uint64_t world=0,epoch=0;
    TextureStaging textureStage;
    struct Restore {
        GLint read=0,write=0;
        Restore(){glGetIntegerv(GL_COPY_READ_BUFFER_BINDING,&read);glGetIntegerv(GL_COPY_WRITE_BUFFER_BINDING,&write);}
        ~Restore(){glBindBuffer(GL_COPY_READ_BUFFER,GLuint(read));glBindBuffer(GL_COPY_WRITE_BUFFER,GLuint(write));}
    };
    void clear(bool owned){
        if(owned){if(fence)glDeleteSync(fence);for(unsigned i=0;i<count;++i)if(parts[i].staging)glDeleteBuffers(1,&parts[i].staging);}
        textureStage.clear(owned);count=age=0;fence=nullptr;parts={};ctx=EGL_NO_CONTEXT;
    }
public:
    bool pending()const{return fence!=nullptr;}
    bool schedule(EGLContext current,uint64_t generation,uint64_t request,const OsmiumNativeDrawV1& d){
        if(pending()||current==EGL_NO_CONTEXT||d.instances!=1||d.index_count<3||d.index_count%3||d.index_count>98304)return false;
        if(d.attributes[2].type!=GL_UNSIGNED_SHORT||d.attributes[3].type!=GL_UNSIGNED_SHORT||
           !d.attributes[2].normalized||!d.attributes[3].normalized)return false;
        unsigned iw=d.index_type==GL_UNSIGNED_BYTE?1:d.index_type==GL_UNSIGNED_SHORT?2:d.index_type==GL_UNSIGNED_INT?4:0;
        if(!iw||d.index_offset%iw||d.index_offset>INT64_MAX)return false;
        Restore restore;ctx=current;world=generation;epoch=request;draw=d;
        // One staging object per distinct input. If an EBO shares an
        // attribute buffer, reject rather than mixing partial ranges.
        size_t total=0;constexpr size_t budget=4*1024*1024,prefix=2*1024*1024;
        auto add=[&](GLuint source,uint64_t start,size_t limit,bool exact){
            if(!source||!glIsBuffer(source)||count>=parts.size())return false;
            glBindBuffer(GL_COPY_READ_BUFFER,source);GLint64 size=0;GLint mapped=0;
            glGetBufferParameteri64v(GL_COPY_READ_BUFFER,GL_BUFFER_SIZE,&size);glGetBufferParameteriv(GL_COPY_READ_BUFFER,GL_BUFFER_MAPPED,&mapped);
            if(mapped||size<=0||start>=uint64_t(size))return false;
            uint64_t available=uint64_t(size)-start;if(exact&&available<limit)return false;
            size_t n=size_t(std::min<uint64_t>(available,limit));if(!n||n>budget-total)return false;
            auto& p=parts[count++];p.source=source;p.start=start;p.size=n;total+=n;
            glGenBuffers(1,&p.staging);if(!p.staging)return false;
            glBindBuffer(GL_COPY_WRITE_BUFFER,p.staging);glBufferData(GL_COPY_WRITE_BUFFER,GLsizeiptr(n),nullptr,GL_STREAM_READ);
            GLint64 allocated=0;glGetBufferParameteri64v(GL_COPY_WRITE_BUFFER,GL_BUFFER_SIZE,&allocated);if(allocated!=GLint64(n))return false;
            glCopyBufferSubData(GL_COPY_READ_BUFFER,GL_COPY_WRITE_BUFFER,GLintptr(start),0,GLsizeiptr(n));return true;
        };
        bool ok=add(d.index_buffer,d.index_offset,size_t(d.index_count)*iw,true);
        for(auto& a:d.attributes)if(ok){
            if(a.buffer==d.index_buffer){ok=false;break;}
            bool present=false;for(unsigned i=1;i<count;++i)present|=parts[i].source==a.buffer;
            if(!present)ok=add(a.buffer,0,prefix,false);
        }
        if(ok){textureStage.schedule(d);fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);}
        if(!fence){clear(true);return false;}
        return true;
    }
    // 1 copied, 0 pending/idle, -1 rejected. Never wait with a positive timeout.
    int collect(EGLContext current,uint64_t request,StagedDraw& out){
        if(!fence)return 0;
        if(current!=ctx){clear(false);return -1;}
        if(request!=epoch||++age>120){clear(true);return -1;}
        auto status=glClientWaitSync(fence,0,0);if(status==GL_TIMEOUT_EXPIRED)return 0;
        if(status!=GL_ALREADY_SIGNALED&&status!=GL_CONDITION_SATISFIED){clear(true);return -1;}
        Restore restore;StagedDraw result;result.draw=draw;result.world=world;result.epoch=epoch;result.count=count;bool ok=true;
        for(unsigned i=0;i<count&&ok;++i){
            auto& p=parts[i];auto& dst=result.parts[i];dst.source=p.source;dst.start=p.start;try{dst.bytes.resize(p.size);}catch(...){ok=false;break;}
            glBindBuffer(GL_COPY_WRITE_BUFFER,p.staging);
            auto* mapped=glMapBufferRange(GL_COPY_WRITE_BUFFER,0,GLsizeiptr(p.size),GL_MAP_READ_BIT);
            if(!mapped){ok=false;break;}
            std::memcpy(dst.bytes.data(),mapped,p.size);if(glUnmapBuffer(GL_COPY_WRITE_BUFFER)!=GL_TRUE){ok=false;break;}
        }
        if(ok){textureStage.collect(result.textures);out=std::move(result);}
        clear(true);return ok?1:-1;
    }
};
}
