#include "render_capture.h"
#include "native_phase.h"
#include "../renderer/native_render_policy.h"
#include "native_staging.h"
#include "../renderer/native_replay.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <sstream>
#include <algorithm>
#include <memory>
struct OsmiumNativeDrawMeshV1 { std::shared_ptr<const osmium::renderer::native::FullDraw> data; };
namespace osmium::rendercapture {
namespace {
using Clock=std::chrono::steady_clock;
using namespace osmium::renderer::native;
std::atomic<bool> wanted{false};
std::atomic<uint64_t> requestEpoch{0},frames{0},samples{0},materials{0},matrices{0},pairs{0},rejected{0},bindings{0};
std::mutex mu;
OsmiumNativeRenderFrameV1 last{},lastMatched{};
OsmiumNativeMeshSampleV1 meshSample{};std::shared_ptr<const FullDraw> fullMesh;std::shared_ptr<const Preview> previewImage;
int replayResult=0;uint32_t replayPixels=0,replayVertices=0,replayIndices=0;uint64_t replaySerial=0,replayUpload=0,replayRepeat=0;
std::mutex decodeMu;std::unique_ptr<StagedDraw> decodeQueue;std::atomic<bool> decodeBusy{false};std::atomic<uint64_t> staged{0},stageRejected{0},meshDecoded{0};
thread_local Staging staging;thread_local unsigned stageAttempts=0;thread_local bool stageComplete=false;
uint64_t serial=0;
thread_local uint64_t epoch=0;
thread_local unsigned remaining=0,drawOrdinal=0,sampled=0,routeMask=0;
thread_local EGLContext context=EGL_NO_CONTEXT;
thread_local bool armed=false,inside=false;
thread_local Clock::time_point started{};
thread_local OsmiumNativeRenderFrameV1 frame{};
thread_local osmium::phase::Camera eye{};
bool uniform(GLuint p,const char* name,GLenum type,GLint& loc){
    loc=glGetUniformLocation(p,name);if(loc<0)return false;
    GLuint index=GL_INVALID_INDEX;glGetUniformIndices(p,1,&name,&index);if(index==GL_INVALID_INDEX)return false;
    GLint actual=0,block=0;glGetActiveUniformsiv(p,1,&index,GL_UNIFORM_TYPE,&actual);glGetActiveUniformsiv(p,1,&index,GL_UNIFORM_BLOCK_INDEX,&block);
    return actual==GLint(type)&&block==-1;
}
bool matrix(GLuint p,const char* name,float* out){
    GLint l=-1;if(!uniform(p,name,GL_FLOAT_MAT4,l))return false;
    glGetUniformfv(p,l,out);return finite(out,16);
}
bool attribute(GLuint p,const char* name,OsmiumNativeAttributeV1& a){
    a.location=glGetAttribLocation(p,name);if(a.location<0)return false;
    GLuint l=GLuint(a.location);GLint enabled=0,buffer=0;
    glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_ENABLED,&enabled);if(!enabled)return false;
    glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING,&buffer);if(buffer<=0)return false;
    a.buffer=uint32_t(buffer);glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_SIZE,&a.components);glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_TYPE,&a.type);
    glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_NORMALIZED,&a.normalized);glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_STRIDE,&a.stride);
    glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_INTEGER,&a.integer);glGetVertexAttribiv(l,GL_VERTEX_ATTRIB_ARRAY_DIVISOR,&a.divisor);
    void* off=nullptr;glGetVertexAttribPointerv(l,GL_VERTEX_ATTRIB_ARRAY_POINTER,&off);a.offset=reinterpret_cast<uintptr_t>(off);
    return a.components>=1&&a.components<=4&&a.stride>=0&&a.divisor==0;
}
void capture(unsigned route,GLsizei n,GLenum type,const void* offset,GLsizei instances){
    GLint p=0;glGetIntegerv(GL_CURRENT_PROGRAM,&p);if(p<=0)return;
    // Positive RenderChunk reflection markers from the supplied OptLevi
    // material contract; not inferred from opaque block names.
    GLint atlasLoc=-1,lightLoc=-1;
    if(!uniform(GLuint(p),"s_MatTexture",GL_SAMPLER_2D,atlasLoc)||!uniform(GLuint(p),"s_LightMapTexture",GL_SAMPLER_2D,lightLoc))return;
    OsmiumNativeDrawV1 d{};d.program=uint32_t(p);d.route=route;d.index_count=uint32_t(n);d.index_type=type;d.instances=uint32_t(instances);
    constexpr const char* attrs[]={"a_position","a_color0","a_texcoord0","a_texcoord1"};
    for(unsigned i=0;i<4;++i)if(!attribute(GLuint(p),attrs[i],d.attributes[i]))return;
    bool split=matrix(GLuint(p),"u_view",d.view)&&matrix(GLuint(p),"u_proj",d.projection);
    bool combined=matrix(GLuint(p),"u_viewProj",d.view_projection);
    bool signature=(split&&glGetUniformLocation(GLuint(p),"MeshContext")>=0)||(combined&&glGetUniformLocation(GLuint(p),"ViewPositionAndTime")>=0);
    if(!signature)return;
    d.flags=OSMIUM_DRAW_MATERIAL;++materials;
    if(!combined&&split){multiply(d.projection,d.view,d.view_projection);combined=true;}
    if(combined&&perspective(d.view_projection)){d.flags|=OSMIUM_DRAW_VP;++matrices;}
    // For split matrices, reject absolute-eye or translated view basis for
    // the camera-relative grid proof. Keep actual values for inspection.
    bool relative=true;if(split)for(unsigned i=12;i<15;++i)relative&=std::abs(d.view[i])<0.001f;
    if(matrix(GLuint(p),"u_model[0]",d.model)||matrix(GLuint(p),"u_model",d.model))d.flags|=OSMIUM_DRAW_MODEL;
    std::copy_n(eye.eye.data(),3,d.eye);
    if(relative&&eye.valid&&instances==1&&(d.flags&OSMIUM_DRAW_MODEL)&&grid(d.eye,d.model,d.section_origin))d.flags|=OSMIUM_DRAW_GRID;
    GLint x=0;glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&x);d.framebuffer=uint32_t(x);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&x);d.vao=uint32_t(x);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&x);if(x<=0)return;d.index_buffer=uint32_t(x);d.index_offset=reinterpret_cast<uintptr_t>(offset);
    glGetIntegerv(GL_VIEWPORT,d.viewport);d.blend=glIsEnabled(GL_BLEND);d.depth_test=glIsEnabled(GL_DEPTH_TEST);d.cull=glIsEnabled(GL_CULL_FACE);
    GLboolean depth=GL_FALSE;glGetBooleanv(GL_DEPTH_WRITEMASK,&depth);d.depth_write=depth;
    glGetUniformiv(GLuint(p),atlasLoc,&d.atlas_unit);glGetUniformiv(GLuint(p),lightLoc,&d.lightmap_unit);
    GLint maxUnits=0,old=0;glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS,&maxUnits);glGetIntegerv(GL_ACTIVE_TEXTURE,&old);
    if(d.atlas_unit>=0&&d.atlas_unit<maxUnits&&d.lightmap_unit>=0&&d.lightmap_unit<maxUnits&&old>=GL_TEXTURE0&&old<GL_TEXTURE0+maxUnits){
        // Only selector changes, immediately restore; no texture content read,
        // upload, bind, draw or error-state clearing.
        glActiveTexture(GL_TEXTURE0+d.atlas_unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&x);d.atlas=uint32_t(x);
        glActiveTexture(GL_TEXTURE0+d.lightmap_unit);glGetIntegerv(GL_TEXTURE_BINDING_2D,&x);d.lightmap=uint32_t(x);
        glActiveTexture(GLenum(old));
        if(d.atlas&&d.lightmap){d.flags|=OSMIUM_DRAW_TEXTURE_BINDINGS;++bindings;}
    }
    if(frame.count>=OSMIUM_NATIVE_RENDER_MAX_DRAWS)return;
    for(unsigned i=0;i<frame.count;++i)if(pair(frame.draws[i],d)){
        if(!frame.camera_confirmed){
            frame.camera_confirmed=1;std::copy_n(d.eye,3,frame.eye);std::copy_n(d.view_projection,16,frame.view_projection);
            frame.draws[i].flags|=OSMIUM_DRAW_CAMERA_MATCH;d.flags|=OSMIUM_DRAW_CAMERA_MATCH;
        }
    }
    frame.draws[frame.count++]=d;
    if(!stageComplete&&!staging.pending()&&!decodeBusy.load(std::memory_order_relaxed)&&stageAttempts<4&&(d.flags&(OSMIUM_DRAW_TEXTURE_BINDINGS|OSMIUM_DRAW_GRID|OSMIUM_DRAW_VP))==(OSMIUM_DRAW_TEXTURE_BINDINGS|OSMIUM_DRAW_GRID|OSMIUM_DRAW_VP)&&d.instances==1&&d.depth_test){
        ++stageAttempts;if(staging.schedule(context,frame.world_generation,epoch,d))++staged;else ++stageRejected;
    }
}
}
void request(){requestEpoch.fetch_add(1,std::memory_order_relaxed);{std::lock_guard l(mu);previewImage.reset();fullMesh.reset();meshSample={};replayResult=0;replaySerial=replayUpload=replayRepeat=0;replayPixels=replayVertices=replayIndices=0;}wanted=true;}
void cancel(){wanted=false;requestEpoch.fetch_add(1,std::memory_order_relaxed);}
bool queue_decode(StagedDraw&& input){
    bool expected=false;if(!decodeBusy.compare_exchange_strong(expected,true))return false;
    try{auto work=std::make_unique<StagedDraw>(std::move(input));std::unique_lock l(decodeMu,std::try_to_lock);
        if(l.owns_lock()&&!decodeQueue){decodeQueue=std::move(work);return true;}}
    catch(...){}
    decodeBusy=false;return false;
}
void tick(){
    std::unique_ptr<StagedDraw> input;
    {std::lock_guard l(decodeMu);input=std::move(decodeQueue);}
    if(!input)return;
    struct Done{~Done(){decodeBusy=false;}} done;
    auto current=[&]{auto c=osmium::phase::camera();return c.valid&&c.generation==input->world&&requestEpoch.load()==input->epoch;};
    if(!current()){++stageRejected;return;}
    try{
        std::array<Bytes,5> views{};
        for(unsigned i=0;i<input->count;++i){auto& p=input->parts[i];views[i]={p.source,p.start,p.bytes};}
        auto full=std::make_shared<FullDraw>();OsmiumNativeMeshSampleV1 copy{};
        if(!decode_full(input->draw,{views.data(),input->count},*full)||!decode_prefix(input->draw,{views.data(),input->count},copy)||!current()){++stageRejected;return;}
        full->world=copy.world_generation=input->world;full->textures=std::move(input->textures);
        {std::lock_guard l(mu);if(requestEpoch.load()!=input->epoch){++stageRejected;return;}
            copy.serial=++serial;full->serial=copy.serial;fullMesh=full;meshSample=copy;++meshDecoded;}
        auto replay=osmium::renderer::replay_native_draw(*full,true);
        std::shared_ptr<Preview> image;
        if(replay.result>0&&!replay.rgba.empty()){image=std::make_shared<Preview>();image->serial=replay.serial;image->world=replay.world;image->width=replay.width;image->height=replay.height;image->rgba=std::move(replay.rgba);}
        if(!current())return;
        std::lock_guard l(mu);if(requestEpoch.load()!=input->epoch)return;
        replayResult=replay.result;replayPixels=replay.pixels;replayVertices=replay.vertices;replayIndices=replay.indices;replaySerial=replay.serial;replayUpload=replay.upload;replayRepeat=replay.repeatUpload;previewImage=std::move(image);
    }catch(...){++stageRejected;}
}
void boundary(EGLContext ctx,bool world,unsigned mask){
    auto now=Clock::now();auto current=requestEpoch.load(std::memory_order_relaxed);
    if(staging.pending()){StagedDraw payload;int status=staging.collect(ctx,current,payload);
        auto cam=osmium::phase::camera();
        if(status==1&&world&&cam.valid&&cam.generation==payload.world&&queue_decode(std::move(payload)))stageComplete=true;
        else if(status!=0)++stageRejected;}
    if(armed&&epoch==current&&ctx==context&&world&&frame.count){
        auto after=osmium::phase::camera();
        if(after.valid&&after.generation==frame.world_generation&&equal(after.eye.data(),eye.eye.data(),3,0.125f)){
            std::lock_guard l(mu);frame.serial=++serial;last=frame;if(frame.camera_confirmed){lastMatched=frame;++pairs;}++frames;
        }else ++rejected;
    }
    armed=false;frame={};sampled=drawOrdinal=0;
    if(current!=epoch){epoch=current;remaining=96;started=now;stageAttempts=0;stageComplete=false;}
    if(!wanted||!remaining||now-started>std::chrono::seconds(45)){if(wanted&&current==epoch)wanted=false;return;}
    if(!world||ctx==EGL_NO_CONTEXT)return;
    eye=osmium::phase::camera();if(!eye.valid)return;
    --remaining;context=ctx;routeMask=mask;frame.struct_size=sizeof(frame);frame.abi=OSMIUM_NATIVE_RENDER_ABI;frame.world_generation=eye.generation;armed=true;
}
void draw(unsigned route,GLenum mode,GLsizei count,GLenum type,const void* offset,GLsizei instances){
    if(!armed||inside||!wanted||osmium::phase::scene()!=osmium::phase::Scene::None||epoch!=requestEpoch.load(std::memory_order_relaxed)||frame.count>=OSMIUM_NATIVE_RENDER_MAX_DRAWS||sampled>=32||
       !(routeMask&(1u<<route))||mode!=GL_TRIANGLES||count<=0||instances<=0||
       (type!=GL_UNSIGNED_BYTE&&type!=GL_UNSIGNED_SHORT&&type!=GL_UNSIGNED_INT))return;
    // Vary sampling offset each frame to cover the workload, not just
    // its first calls. No reflection on the normal OFF path.
    if((((drawOrdinal++)+remaining)&7u)!=0)return;
    if(eglGetCurrentContext()!=context)return;
    ++sampled;++samples;inside=true;capture(route,count,type,offset,instances);inside=false;
}
int copy(OsmiumNativeRenderFrameV1* out){
    if(!out||out->struct_size!=sizeof(*out))return 0;
    auto c=osmium::phase::camera();std::lock_guard l(mu);
    if(!c.valid)return 0;
    const auto& f=lastMatched.world_generation==c.generation&&lastMatched.serial?lastMatched:last;
    if(!f.serial||f.world_generation!=c.generation)return 0;
    *out=f;return 1;
}
OsmiumNativeDrawMeshV1* take_full(){
    auto c=osmium::phase::camera();std::lock_guard l(mu);
    if(!c.valid||!fullMesh||fullMesh->world!=c.generation)return nullptr;
    try{return new OsmiumNativeDrawMeshV1{fullMesh};}catch(...){return nullptr;}
}
int copy_mesh(OsmiumNativeMeshSampleV1* out){
    if(!out||out->struct_size!=sizeof(*out))return 0;
    auto c=osmium::phase::camera();std::lock_guard l(mu);
    if(!c.valid||!meshSample.serial||meshSample.world_generation!=c.generation)return 0;
    *out=meshSample;return 1;
}
std::shared_ptr<const Preview> preview(){auto c=osmium::phase::camera();std::lock_guard l(mu);return previewImage&&previewImage->world==c.generation?previewImage:nullptr;}
std::string summary(){std::lock_guard l(mu);std::ostringstream o;o<<"Native render capture: "<<(wanted?"requested/active":"idle")<<" | material draws "<<materials.load()<<" | matched frames "<<pairs.load()<<" | last draw records "<<last.count<<" | full draw indices "<<(fullMesh?fullMesh->indices.size():0)<<" | independent replay "<<replayResult<<" | pixels "<<replayPixels;return o.str();}
std::string diagnostics(){
    std::lock_guard l(mu);std::ostringstream o;
    o<<" renderer_native_draw_samples="<<samples.load()<<" renderer_native_material_matches="<<materials.load()<<" renderer_native_matrix_matches="<<matrices.load()<<" renderer_native_texture_bindings="<<bindings.load()<<" renderer_native_draw_frames="<<frames.load()<<" renderer_native_camera_pairs="<<pairs.load()<<" renderer_native_frame_rejected="<<rejected.load()<<" renderer_native_frame_serial="<<last.serial<<" renderer_native_frame_draws="<<last.count<<" renderer_native_matched_serial="<<lastMatched.serial;
    if(last.count){auto& d=last.draws[0];o<<" renderer_native_program="<<d.program<<" renderer_native_fbo="<<d.framebuffer<<" renderer_native_atlas="<<d.atlas<<" renderer_native_lightmap="<<d.lightmap<<" renderer_native_vbo="<<d.attributes[0].buffer<<" renderer_native_ebo="<<d.index_buffer<<" renderer_native_position_type="<<d.attributes[0].type<<" renderer_native_position_stride="<<d.attributes[0].stride<<" renderer_native_uv_type="<<d.attributes[2].type<<" renderer_native_uv_normalized="<<d.attributes[2].normalized;}
    if(lastMatched.camera_confirmed){o<<" renderer_native_eye="<<lastMatched.eye[0]<<','<<lastMatched.eye[1]<<','<<lastMatched.eye[2]<<" renderer_native_vp=";for(unsigned i=0;i<16;++i)o<<(i?",":"")<<lastMatched.view_projection[i];}
    o<<" renderer_native_staged="<<staged.load()<<" renderer_native_stage_rejected="<<stageRejected.load()<<" renderer_native_mesh_decoded="<<meshDecoded.load()<<" renderer_native_mesh_vertices="<<meshSample.count<<" renderer_native_mesh_serial="<<meshSample.serial;
    if(meshSample.count){auto& v=meshSample.vertices[0];o<<" renderer_native_mesh_position="<<v.position[0]<<','<<v.position[1]<<','<<v.position[2]<<" renderer_native_mesh_uv="<<v.atlas_uv[0]<<','<<v.atlas_uv[1]<<" renderer_native_mesh_light="<<v.light_uv[0]<<','<<v.light_uv[1];}
    o<<" renderer_native_full_vertices="<<(fullMesh?fullMesh->vertices.size():0)<<" renderer_native_full_indices="<<(fullMesh?fullMesh->indices.size():0)<<" renderer_native_atlas_copy_bytes="<<(fullMesh?fullMesh->textures[0].rgba.size():0)<<" renderer_native_lightmap_copy_bytes="<<(fullMesh?fullMesh->textures[1].rgba.size():0)<<" renderer_real_replay_result="<<replayResult<<" renderer_real_replay_serial="<<replaySerial<<" renderer_real_replay_vertices="<<replayVertices<<" renderer_real_replay_indices="<<replayIndices<<" renderer_real_replay_pixels="<<replayPixels<<" renderer_real_replay_upload="<<replayUpload<<" renderer_real_replay_repeat_upload="<<replayRepeat<<" renderer_native_draw_suppressed=0";
    return o.str();
}
}
extern "C" OSMIUM_API int osmium_renderer_native_frame(OsmiumNativeRenderFrameV1* out){return osmium::rendercapture::copy(out);}

extern "C" OSMIUM_API int osmium_renderer_native_mesh_sample(OsmiumNativeMeshSampleV1* out){return osmium::rendercapture::copy_mesh(out);}

extern "C" OSMIUM_API OsmiumNativeDrawMeshV1* osmium_renderer_native_draw_mesh(){return osmium::rendercapture::take_full();}
extern "C" OSMIUM_API int osmium_renderer_native_draw_mesh_view(const OsmiumNativeDrawMeshV1* h,OsmiumNativeDrawMeshViewV1* out){
    if(!h||!h->data||!out||out->struct_size!=sizeof(*out))return 0;auto& v=*h->data;
    *out={sizeof(*out),uint32_t(v.vertices.size()),uint32_t(v.indices.size()),v.serial,v.world,v.draw,v.vertices.data(),v.indices.data()};return 1;
}
extern "C" OSMIUM_API void osmium_renderer_native_draw_mesh_release(OsmiumNativeDrawMeshV1* h){delete h;}

extern "C" OSMIUM_API int osmium_renderer_native_draw_texture(const OsmiumNativeDrawMeshV1* h,uint32_t role,OsmiumNativeTextureViewV1* out){
    if(!h||!h->data||role>1||!out||out->struct_size!=sizeof(*out))return 0;
    auto& f=*h->data;auto& t=f.textures[role];if(t.rgba.empty())return 0;
    *out={sizeof(*out),t.source,t.width,t.height,t.format,t.minFilter,t.magFilter,t.wrapS,t.wrapT,f.serial,f.world,t.rgba.data(),t.rgba.size()};return 1;
}
