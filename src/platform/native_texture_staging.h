#pragma once
#include "../renderer/native_mesh_decode.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
namespace osmium::rendercapture {
// Level zero only; no guesses for compressed, integer, sRGB, HDR, array
// or non-renderable textures. Use temporary read FBOs and owned pack buffers.
class TextureStaging {
    using Image=osmium::renderer::native::TextureImage;
    struct Part {GLuint pack=0;Image image;size_t bytes=0;};
    std::array<Part,2> parts{};
    struct Restore {
        GLint active=0,texture=0,read=0,pack=0,alignment=0,row=0,skipRows=0,skipPixels=0;
        Restore(){
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glGetIntegerv(GL_TEXTURE_BINDING_2D,&texture);
            glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack);
            glGetIntegerv(GL_PACK_ALIGNMENT,&alignment);glGetIntegerv(GL_PACK_ROW_LENGTH,&row);
            glGetIntegerv(GL_PACK_SKIP_ROWS,&skipRows);glGetIntegerv(GL_PACK_SKIP_PIXELS,&skipPixels);
        }
        ~Restore(){
            glActiveTexture(GLenum(active));
            glBindFramebuffer(GL_READ_FRAMEBUFFER,GLuint(read));glBindBuffer(GL_PIXEL_PACK_BUFFER,GLuint(pack));
            glPixelStorei(GL_PACK_ALIGNMENT,alignment);glPixelStorei(GL_PACK_ROW_LENGTH,row);
            glPixelStorei(GL_PACK_SKIP_ROWS,skipRows);glPixelStorei(GL_PACK_SKIP_PIXELS,skipPixels);
        }
    };
public:
    void clear(bool owned){for(auto& p:parts){if(owned&&p.pack)glDeleteBuffers(1,&p.pack);p={};}}
    bool schedule(const OsmiumNativeDrawV1& d){
        if(!d.atlas||!d.lightmap||parts[0].pack||parts[1].pack)return false;
        GLint major=0,minor=0;glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);
        if(major<3||(major==3&&minor<1))return false;
        using Query=void(*)(GLenum,GLint,GLenum,GLint*);
        auto query=reinterpret_cast<Query>(eglGetProcAddress("glGetTexLevelParameteriv"));if(!query)return false;
        // Standard GLES3.1 query enums, not native game addresses.
        constexpr GLenum width=0x1000,height=0x1001,format=0x1003;
        Restore restore;
        glPixelStorei(GL_PACK_ALIGNMENT,1);glPixelStorei(GL_PACK_ROW_LENGTH,0);
        glPixelStorei(GL_PACK_SKIP_ROWS,0);glPixelStorei(GL_PACK_SKIP_PIXELS,0);
        constexpr size_t limit=32u*1024*1024;size_t used=0;
        GLuint ids[]={d.atlas,d.lightmap};GLint units[]={d.atlas_unit,d.lightmap_unit},maxUnits=0;
        glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&maxUnits);bool ok=true;
        for(unsigned i=0;i<2&&ok;++i){
            auto id=ids[i];auto& p=parts[i];
            if(!glIsTexture(id)||units[i]<0||units[i]>=maxUnits){ok=false;break;}
            glActiveTexture(GL_TEXTURE0+units[i]);GLint bound=0,sampler=0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
            if(GLuint(bound)!=id){ok=false;break;}
            GLint w=0,h=0,f=0,base=0;
            query(GL_TEXTURE_2D,0,width,&w);query(GL_TEXTURE_2D,0,height,&h);query(GL_TEXTURE_2D,0,format,&f);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_BASE_LEVEL,&base);
            if(base!=0||f!=GL_RGBA8||w<=0||h<=0||w>4096||h>4096||uint64_t(w)*h*4>limit-used){ok=false;break;}
            p.bytes=size_t(w)*h*4;used+=p.bytes;
            p.image.source=id;p.image.width=uint32_t(w);p.image.height=uint32_t(h);p.image.format=uint32_t(f);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,&p.image.minFilter);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,&p.image.magFilter);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,&p.image.wrapS);
            glGetTexParameteriv(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,&p.image.wrapT);
            if(sampler){glGetSamplerParameteriv(GLuint(sampler),GL_TEXTURE_MIN_FILTER,&p.image.minFilter);glGetSamplerParameteriv(GLuint(sampler),GL_TEXTURE_MAG_FILTER,&p.image.magFilter);glGetSamplerParameteriv(GLuint(sampler),GL_TEXTURE_WRAP_S,&p.image.wrapS);glGetSamplerParameteriv(GLuint(sampler),GL_TEXTURE_WRAP_T,&p.image.wrapT);}
            GLuint fb=0;glGenFramebuffers(1,&fb);if(!fb){ok=false;break;}
            glBindFramebuffer(GL_READ_FRAMEBUFFER,fb);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,id,0);
            if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){glDeleteFramebuffers(1,&fb);ok=false;break;}
            glReadBuffer(GL_COLOR_ATTACHMENT0);
            glGenBuffers(1,&p.pack);if(!p.pack){glDeleteFramebuffers(1,&fb);ok=false;break;}
            glBindBuffer(GL_PIXEL_PACK_BUFFER,p.pack);
            glBufferData(GL_PIXEL_PACK_BUFFER,GLsizeiptr(p.bytes),nullptr,GL_STREAM_READ);
            GLint64 actual=0;glGetBufferParameteri64v(GL_PIXEL_PACK_BUFFER,GL_BUFFER_SIZE,&actual);
            if(actual!=GLint64(p.bytes)){glDeleteFramebuffers(1,&fb);ok=false;break;}
            // No native writes or readback into CPU here; a later fence
            // covers both the buffer copies and these pack-buffer reads.
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glDeleteFramebuffers(1,&fb);
        }
        if(!ok)clear(true);return ok;
    }
    bool collect(std::array<Image,2>& out){
        if(!parts[0].pack||!parts[1].pack)return false;
        GLint old=0;glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&old);
        struct RestorePack{GLint old;~RestorePack(){glBindBuffer(GL_PIXEL_PACK_BUFFER,GLuint(old));}} restore{old};
        bool ok=true;
        for(auto& p:parts){
            try{p.image.rgba.resize(p.bytes);}catch(...){ok=false;break;}
            glBindBuffer(GL_PIXEL_PACK_BUFFER,p.pack);
            const void* data=glMapBufferRange(GL_PIXEL_PACK_BUFFER,0,GLsizeiptr(p.bytes),GL_MAP_READ_BIT);
            if(!data){ok=false;break;}
            std::memcpy(p.image.rgba.data(),data,p.bytes);
            if(glUnmapBuffer(GL_PIXEL_PACK_BUFFER)!=GL_TRUE){ok=false;break;}
        }
        if(ok)for(unsigned i=0;i<2;++i)out[i]=std::move(parts[i].image);
        return ok;
    }
};
}
