#include "terrain.h"
#include "terrain_policy.h"
#include "cave_policy.h"
#include "feature_evidence.h"
#include "mesh_survey.h"
#include "native_face_policy.h"
#include "native_phase.h"
#include "visibility_runtime.h"
#include "renderer_lab.h"
#include <dlfcn.h>
#include <sys/uio.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <string_view>
#include <limits>
#include <cerrno>
#include <cmath>
#include <link.h>
#include <android/log.h>
#include <atomic>
#include <array>
#include <chrono>
#include <cstring>
#include <cstdint>
#include <span>
#include <sstream>
#include <mutex>
#include <algorithm>

namespace pl::memory {
__attribute__((weak,visibility("default"))) uintptr_t resolveVtableFunction(std::string_view,size_t,std::string_view);
}
namespace osmium::terrain {
namespace {
// ABI and three candidate signatures from BedrockTools 1.5.14,
// b1cc163d2dca781bb2044183d2c7a20e38d70cdf, MIT.
// See third_party/BedrockTools-LICENSE.txt and docs/TERRAIN-ENGINE.md.
// Signature agreement is a candidate check, NOT proof of object layout.
using BuilderFn=void(*)(void*,const void*,bool,int,bool,const void*);
BuilderFn original=nullptr;
constexpr int builderPattern[]={-1,-1,-1,252,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,-1,-1,-1,209,-1,-1,-1,185,72,208,59,213,243,3,5,170};
constexpr int tessellationPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,83,208,59,213,249,3,5,170};
constexpr int dirtyPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,72,208,59,213,244,3,2,42,243,3,0,170};
constexpr int solidPattern[]={-1,-1,-1,249,-1,-1,-1,185,-1,-1,-1,41,-1,-1,-1,249,225,3,8,42,128,0,31,214,-1,-1,-1,209,-1,-1,-1,169};
constexpr int textPattern[]={-1,-1,-1,209,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,84,208,59,213,243,3,0,170,-1,-1,-1,249,-1,-1,-1,248,-1,-1,-1,169,-1,-1,-1,188};
constexpr int getBlockPattern[]={-1,-1,-1,113,-1,-1,-1,84,-1,-1,-1,53,-1,-1,-1,249,-1,-1,-1,249,64,0,31,214,-1,-1,-1,249,-1,-1,-1,249};
constexpr int facePattern0[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,225,3,31,42};
constexpr int facePattern1[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,-1,-1,-1,82};
constexpr int facePattern2[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,249,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,-1,-1,-1,82,-1,-1,-1,-1,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,189,4,56,34,30,97,56,33,30,-1,-1,-1,189,165,8,36,30,4,8,36,30,198,8,33,30,231,8,33,30,-1,-1,-1,189,40,32,32,30,75,40,36,30,73,40,37,30,104,56,38,30,106,56,39,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,145,224,3,19,170,-1,-1,-1,-1,-1,-1,-1,189,-1,-1,-1,189,-1,-1,-1,189,-1,-1,-1,82,-1,-1,-1,189,43,64,32,30,-1,-1,-1,57,-1,-1,-1,57,-1,-1,-1,145,225,3,22,170,-1,-1,-1,113,8,21,159,26,31,1,0,113,108,29,41,30};
constexpr int facePattern3[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,249,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,-1,-1,-1,82,-1,-1,-1,-1,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,189,4,56,34,30,97,56,33,30,-1,-1,-1,189,165,8,36,30,4,8,36,30,198,8,33,30,231,8,33,30,-1,-1,-1,189,40,32,32,30,74,40,36,30,73,40,37,30};
constexpr int facePattern4[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,249,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,-1,-1,-1,82,-1,-1,-1,-1,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,189,4,56,34,30,97,56,33,30,-1,-1,-1,189,165,8,36,30,4,8,36,30,198,8,33,30,231,8,33,30,-1,-1,-1,189,40,32,32,30,75,40,36,30,73,40,37,30,104,56,38,30,106,56,39,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,189,72,32,32,30,-1,-1,-1,84,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,145,224,3,19,170,-1,-1,-1,-1,-1,-1,-1,189,-1,-1,-1,189,-1,-1,-1,189,-1,-1,-1,82,-1,-1,-1,189,43,64,32,30,-1,-1,-1,57,-1,-1,-1,57,-1,-1,-1,145,225,3,22,170,-1,-1,-1,113,8,21,159,26,31,1,0,113,109,29,41,30};
constexpr int facePattern5[]={-1,-1,-1,209,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,109,-1,-1,-1,169,-1,-1,-1,249,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,169,-1,-1,-1,145,87,208,59,213,-1,-1,-1,145,246,3,3,170,-1,-1,-1,249,245,3,2,170,244,3,0,170,243,3,1,170,-1,-1,-1,248,-1,-1,-1,57,-1,-1,-1,57,31,1,0,113,152,0,138,154,-1,-1,-1,55,-1,-1,-1,57,-1,-1,-1,52,-1,-1,-1,249,-1,-1,-1,180,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,145,-1,-1,-1,-1,-1,-1,-1,249,-1,-1,-1,61,-1,-1,-1,249,-1,-1,-1,82,-1,-1,-1,61,-1,-1,-1,57,224,3,19,170,-1,-1,-1,82,-1,-1,-1,-1,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,45,-1,-1,-1,189,-1,-1,-1,189,4,56,34,30,97,56,33,30,-1,-1,-1,189,165,8,36,30,4,8,36,30,198,8,33,30,231,8,33,30,-1,-1,-1,189,40,32,32,30,74,40,36,30,72,40,37,30};
constexpr char targetId[]="e96ddd68541814923c35460f8b99f27a66c51232";
std::atomic<int> status{0}; // 0 not tried, 1 ID mismatch, 2 signatures not unique, 3 hooked, 4 hook failed
std::atomic<unsigned> builderMatches{0},tessellationMatches{0},dirtyMatches{0};
std::atomic<bool> profileFaces{false};
std::atomic<uint64_t> fullSectionAttempts{0},fullSectionReads{0},fullSectionComplete{0},fullSectionTimeouts{0},fullSectionInvalid{0},cameraLinkedSections{0};
std::atomic<int64_t> nextFullSectionNs{0};
std::atomic<bool> active{false},requested{false},cacheRequested{false},caveRequested{false},debugRequested{false},hudRequested{false},hudScreen{false},cacheQuarantine{false};
std::atomic<unsigned> solidMatches{0},textMatches{0};
std::atomic<bool> solidInstalled{false},textInstalled{false},getBlockInstalled{false};
std::atomic<unsigned> getBlockMatches{0};
std::atomic<uint64_t> solidRaw{0},solidInside{0},solidOutside{0},solidScopeOff{0},solidInvalid{0},textRaw{0},textHud{0},textOther{0},textEmpty{0},textZeroAlpha{0},textEligible{0},getBlockRaw{0},getBlockInside{0},getBlockOutside{0},getBlockNull{0},queryBuildsWithHits{0},previewNoData{0},fastRequestedBuilds{0},fastEligibleBuilds{0};
thread_local unsigned depth=0,faceDepth=0;
std::atomic<unsigned> faceInstalled{0};
std::array<std::atomic<unsigned>,6> faceMatches{};
std::array<std::atomic<uint64_t>,6> faceRaw{},faceInBuilder{},faceOutsideBuilder{};
std::atomic<uint64_t> solidInFace{0},getBlockInFace{0},surveyBuilds{0},surveyOriginOK{0},surveyHeaderOK{0},surveyNonempty{0},surveyReadFailure{0},surveyLayoutRejected{0},surveyVertices{0},surveyColors{0},surveyUvs{0},surveyCapacity{0};
std::atomic<int> surveyErrno{0};
std::atomic<int> textRoute{0}; // 1 signature, 2 SDK vtable, 3 same address
std::atomic<bool> textVtableResolved{false};
using FaceFn=void(*)(void*,void*,const void*,const void*,const void*);
std::array<FaceFn,6> originalFaces{};
std::atomic<uint64_t> faceBuildPublishes{0},faceSamples{0},faceVertexDeltas{0},faceQuadSamples{0},faceMeshMismatch{0},faceInvalidDelta{0},faceMeshOwnerOK{0},leafCandidates{0},leafSourceMatch{0},leafNeighborSame{0},leafCulled{0},leafBudgetExhausted{0},leafShapeRejected{0},leafNameReadOK{0},caveExplicitQueries{0};
thread_local std::array<uint64_t,6> faceLocal{};
thread_local bool faceSurvey=false,leafScope=false,faceScopeValid=false,countFaces=false,fullSnapshotRead=false,nearCameraSection=false;
thread_local void* currentBuilderTess=nullptr;
thread_local Pos currentOrigin{};
thread_local unsigned faceSampleBudget=0,leafLookupBudget=0;
struct NameEntry{const void* block=nullptr;bool leaf=false;};
thread_local std::array<NameEntry,128> nameCache{};
void publish_faces(){
    bool any=false;for(unsigned i=0;i<6;++i)if(faceLocal[i]){auto n=faceLocal[i];faceRaw[i].fetch_add(n,std::memory_order_relaxed);faceInBuilder[i].fetch_add(n,std::memory_order_relaxed);faceLocal[i]=0;any=true;}
    if(any)faceBuildPublishes.fetch_add(1,std::memory_order_relaxed);
}
bool before_face(unsigned,void*,void*,const void*,const void*,const void*);
bool sample_mesh_count(void*,size_t&);
void after_face(void*,size_t);

template<unsigned I>void face(void* tess,void* mesh,const void* block,const void* pos,const void* texture){
    auto f=originalFaces[I];if(!f)return;
    if(!countFaces||!active.load(std::memory_order_relaxed)){f(tess,mesh,block,pos,texture);return;}
    if(depth)++faceLocal[I];else{faceRaw[I].fetch_add(1,std::memory_order_relaxed);faceOutsideBuilder[I].fetch_add(1,std::memory_order_relaxed);}
    struct Scope{Scope(){++faceDepth;}~Scope(){--faceDepth;}} scope;
    if(faceScopeValid&&depth==1&&faceDepth==1)before_face(I,tess,mesh,block,pos,texture);
    size_t count=0;
    bool sample=faceSurvey&&faceDepth==1&&depth==1&&faceSampleBudget&&((faceLocal[I]&31u)==1);
    if(sample){--faceSampleBudget;sample=sample_mesh_count(mesh,count);}
    f(tess,mesh,block,pos,texture);
    if(sample)after_face(mesh,count);
}
std::array<FaceFn,6> faceDetours={&face<0>,&face<1>,&face<2>,&face<3>,&face<4>,&face<5>};
// Read-only candidate fields from BedrockTools Render.hpp / ChunkMesh.hpp.
// process_vm_readv on self fails cleanly for unreadable ranges. No native
// calls through guessed objects, no cached pointers or game-owned vectors.
template<class T>bool read_candidate(const void* base,size_t off,T& out){
    auto p=reinterpret_cast<uintptr_t>(base);
    if(!p||p>std::numeric_limits<uintptr_t>::max()-off||p+off>std::numeric_limits<uintptr_t>::max()-sizeof(T))return false;
#if defined(SYS_process_vm_readv)
    iovec local{&out,sizeof(T)},remote{reinterpret_cast<void*>(p+off),sizeof(T)};
    auto n=syscall(SYS_process_vm_readv,getpid(),&local,1,&remote,1,0);
    if(n==static_cast<long>(sizeof(T)))return true;
    surveyErrno.store(n<0?errno:0,std::memory_order_relaxed);
#endif
    return false;
}
void survey_mesh(void* builder,const void* geometry){
    surveyBuilds.fetch_add(1,std::memory_order_relaxed);
    Pos p{};void* tess=nullptr;
    if(!read_candidate(geometry,0x38,p)||!read_candidate(builder,0x2B0,tess)||!tess){surveyReadFailure.fetch_add(1,std::memory_order_relaxed);return;}
    if(!plausible_chunk_origin(p.x,p.y,p.z)){surveyLayoutRejected.fetch_add(1,std::memory_order_relaxed);return;}
    surveyOriginOK.fetch_add(1,std::memory_order_relaxed);
    VectorHeader positions{},colors{},uvs{};
    if(!read_candidate(tess,0x8+0x8,positions)||!read_candidate(tess,0x8+0x68,colors)||!read_candidate(tess,0x8+0x98,uvs)){surveyReadFailure.fetch_add(1,std::memory_order_relaxed);return;}
    auto v=validate_vector(positions,12,1u<<22),c=validate_vector(colors,4,1u<<22),u=validate_vector(uvs,8,1u<<22);
    if(!v.valid||!c.valid||!u.valid||(c.size&&c.size!=v.size)||(u.size&&u.size!=v.size)){surveyLayoutRejected.fetch_add(1,std::memory_order_relaxed);return;}
    surveyHeaderOK.fetch_add(1,std::memory_order_relaxed);
    if(v.size){surveyNonempty.fetch_add(1,std::memory_order_relaxed);surveyVertices.fetch_add(v.size,std::memory_order_relaxed);surveyColors.fetch_add(c.size,std::memory_order_relaxed);surveyUvs.fetch_add(u.size,std::memory_order_relaxed);surveyCapacity.fetch_add(v.capacity,std::memory_order_relaxed);}
}
using GetBlockFn=const void*(*)(void*,const Pos*,int32_t);
GetBlockFn originalGetBlock=nullptr;
const void* get_block(void* region,const Pos* pos,int32_t layer){
    if(!originalGetBlock)return nullptr;
    auto result=originalGetBlock(region,pos,layer);
    if(active.load(std::memory_order_relaxed)){
        getBlockRaw.fetch_add(1,std::memory_order_relaxed);if(faceDepth)getBlockInFace.fetch_add(1,std::memory_order_relaxed);
        (depth?getBlockInside:getBlockOutside).fetch_add(1,std::memory_order_relaxed);
        if(!result)getBlockNull.fetch_add(1,std::memory_order_relaxed);
    }
    return result;
}
using SolidFn=bool(*)(void*,const Pos*);
using TextFn=void(*)(void*,void*,const void*,const std::string&,const void*,uint8_t,float,const void*,const void*);
SolidFn originalSolid=nullptr;TextFn originalText=nullptr;
std::atomic<uint64_t> queryCalls{0},querySaved{0},queryAudits{0},queryMismatch{0},caveSections{0},caveKnown{0},caveSolid{0},caveSealed{0},caveConflicts{0},hudTextCalls{0},hudTextCulled{0},cacheBuilds{0},cacheBuildNs{0};
std::atomic<uint64_t> cavePortalSamples{0},cavePortalOpenPairs{0},cavePortalBlockedPairs{0},caveCompleteSections{0};
std::atomic<uint64_t> sampleSequence{0},plainBuilds{0},plainBuildNs{0},previewBuilds{0},previewBuildNs{0},previewAnalyzeNs{0};
thread_local QueryMemo memo;
thread_local CaveSection cave;
thread_local const void* caveRegion=nullptr;
thread_local bool queryScope=false,cacheScope=false,caveScope=false;
thread_local uint64_t nativeCaptureTicket=0;
thread_local OsmiumNativeSectionV1 nativeCapture{};
thread_local std::array<const void*,OSMIUM_CAPTURE_PALETTE> nativeBlockKeys{};
thread_local bool nativeCaptureComplete=false;
thread_local uint64_t qCalls=0,qSaved=0,qAudits=0,qMismatch=0;
bool solid(void* region,const Pos* pos){
    if(!originalSolid)return false;
    if(!active.load(std::memory_order_relaxed))return originalSolid(region,pos);
    solidRaw.fetch_add(1,std::memory_order_relaxed);if(faceDepth)solidInFace.fetch_add(1,std::memory_order_relaxed);
    (depth?solidInside:solidOutside).fetch_add(1,std::memory_order_relaxed);
    if(!region||!pos){solidInvalid.fetch_add(1,std::memory_order_relaxed);return originalSolid(region,pos);}
    if(!queryScope){solidScopeOff.fetch_add(1,std::memory_order_relaxed);return originalSolid(region,pos);}
    ++qCalls;bool v;
    if(cacheScope&&!cacheQuarantine.load(std::memory_order_relaxed)){
        auto& e=memo.slot(region,*pos);
        if(e.region==region&&e.p==*pos){
            if((e.hits++&15u)==0){
                ++qAudits;v=originalSolid(region,pos);
                if(v!=e.value){++qMismatch;cacheQuarantine=true;e.region=nullptr;}
            }else{v=e.value;++qSaved;}
        }else{v=originalSolid(region,pos);e={region,*pos,v,0};}
    }else v=originalSolid(region,pos);
    if(caveScope){if(!caveRegion)caveRegion=region;if(caveRegion==region)cave.observe(*pos,v);}
    return v;
}
bool sample_mesh_count(void* mesh,size_t& count){
    VectorHeader h{};if(!read_candidate(mesh,0x10,h))return false;
    auto c=validate_vector(h,12,1u<<22);if(!c.valid){faceMeshMismatch++;return false;}count=c.size;return true;
}
void after_face(void* mesh,size_t before){
    size_t after=0;if(!sample_mesh_count(mesh,after))return;
    faceSamples++;
    if(after<before||after-before>64){faceInvalidDelta++;return;}
    faceVertexDeltas+=after-before;if(after-before==4)faceQuadSamples++;
}
// Read the known local libc++ string representation only after confirming it
// with two strings in this process. Never call a method on a foreign string.
bool supported_string_layout(){
    static const bool ok=[](){
        if(sizeof(std::string)!=24)return false;
        std::string a="minecraft:oak_leaves",b(48,'x');std::array<unsigned char,24> x{},y{};
        std::memcpy(x.data(),&a,24);std::memcpy(y.data(),&b,24);
        uint64_t n=0;uintptr_t p=0;std::memcpy(&n,y.data()+8,8);std::memcpy(&p,y.data()+16,8);
        return x[0]==a.size()*2&&!std::memcmp(x.data()+1,a.data(),a.size())&&(y[0]&1)&&n==b.size()&&p==reinterpret_cast<uintptr_t>(b.data());
    }();return ok;
}
// Existing candidate type-name layout. No shape/material claim.
bool capture_block_name(const void* block,std::array<char,65>& name){
    void* type=nullptr;std::array<unsigned char,24> bytes{};
    if(!block||!supported_string_layout()||!read_candidate(block,0x68,type)||!type||!read_candidate(type,0x88+0x40+0x8,bytes))return false;
    size_t n=0;
    if(!(bytes[0]&1)){n=bytes[0]>>1;if(!n||n>22||bytes[n+1])return false;std::memcpy(name.data(),bytes.data()+1,n);}
    else{uint64_t len=0;uintptr_t p=0;std::memcpy(&len,bytes.data()+8,8);std::memcpy(&p,bytes.data()+16,8);if(len<=22||len>64||!read_candidate(reinterpret_cast<const void*>(p),0,name)||name[len])return false;n=size_t(len);}
    bool colon=false;for(size_t i=0;i<n;++i){char c=name[i];if(c==':')colon=true;else if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='.'||c=='-'||c=='/'))return false;}
    return colon;
}
void capture_cell(unsigned i,const void* block,bool isSolid){
    nativeCapture.solid[i]=isSolid;nativeCapture.solid_cells+=isSolid;
    for(unsigned k=0;k<nativeCapture.palette_count;++k)if(nativeBlockKeys[k]==block){
        nativeCapture.names[i]=uint16_t(k+1);++nativeCapture.named_cells;return;
    }
    if(nativeCapture.palette_count>=OSMIUM_CAPTURE_PALETTE)return;
    std::array<char,65> name{};if(!capture_block_name(block,name))return;
    unsigned k=nativeCapture.palette_count++;nativeBlockKeys[k]=block;
    std::memcpy(nativeCapture.palette[k],name.data(),name.size());nativeCapture.names[i]=uint16_t(k+1);++nativeCapture.named_cells;
}
bool block_is_leaf(const void* block){
    auto& e=nameCache[(reinterpret_cast<uintptr_t>(block)>>4)&127u];
    if(e.block==block)return e.leaf;
    bool isLeaf=false;void* type=nullptr;std::array<unsigned char,24> bytes{};
    if(block&&supported_string_layout()&&read_candidate(block,0x68,type)&&type&&read_candidate(type,0x88+0x40+0x8,bytes)){
        std::array<char,65> name{};size_t n=0;bool ok=false;
        if(!(bytes[0]&1)){n=bytes[0]>>1;if(n<=22){std::memcpy(name.data(),bytes.data()+1,n);ok=bytes[n+1]==0;}}
        else{uint64_t len=0;uintptr_t p=0;std::memcpy(&len,bytes.data()+8,8);std::memcpy(&p,bytes.data()+16,8);if(len>22&&len<=64){n=size_t(len);ok=read_candidate(reinterpret_cast<const void*>(p),0,name)&&name[n]==0;}}
        if(ok){leafNameReadOK++;isLeaf=leaf_name(std::string_view(name.data(),n));}
    }
    e={block,isLeaf};return isLeaf;
}
bool before_face(unsigned dir,void* tess,void* mesh,const void* block,const void* pos,const void* texture){
    // Read-only cave survey. Never suppress a face: alpha-tested leaf
    // materials can expose the face of a neighboring block.
    if(!caveScope||!faceSampleBudget||((faceLocal[dir]&127u)!=1)||
       !tess||!mesh||!block||!pos||!texture||tess!=currentBuilderTess||
       !originalGetBlock||!originalSolid||!leafLookupBudget)return false;
    std::array<float,3> xyz{};Pos p{};void* region=nullptr;
    if(!read_candidate(pos,0,xyz)||!integer_position(xyz,p)||!in_section(p,currentOrigin)||
       !read_candidate(tess,0x8,region)||!region)return false;
    auto other=neighbor(p,dir);if(!in_section(other,currentOrigin))return false;
    --leafLookupBudget;
    if(originalGetBlock(region,&p,0)!=block)return false;
    if(!caveRegion)caveRegion=region;
    if(caveRegion==region){
        cave.observe(p,originalSolid(region,&p));cave.observe(other,originalSolid(region,&other));caveExplicitQueries+=2;
        // Complete section snapshot: one globally budgeted build every 2s.
        // Native tessellation source must return the exact observed block.
        // Unknown/unloaded cells never become opaque. No cross-thread pointer.
        if(!nativeCaptureTicket&&(caveRequested.load(std::memory_order_relaxed)||osmium::renderer::native_capture_requested())&&nearCameraSection&&currentOrigin.y%16==0){
            auto now=std::chrono::steady_clock::now();auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
            auto next=nextFullSectionNs.load(std::memory_order_relaxed);
            if(ns>=next&&nextFullSectionNs.compare_exchange_strong(next,ns+750000000LL,std::memory_order_relaxed)){
                ++fullSectionAttempts;
                int16_t minY=0,maxY=0;
                if(!read_candidate(region,0x42,minY)||!read_candidate(region,0x40,maxY)||minY>=maxY||currentOrigin.y<minY||currentOrigin.y+15>=maxY){++fullSectionInvalid;return false;}
                nativeCaptureTicket=osmium::renderer::claim_native_capture();
                if(nativeCaptureTicket){nativeCapture={};nativeBlockKeys={};nativeCapture.struct_size=sizeof(nativeCapture);nativeCapture.capture_ticket=nativeCaptureTicket;nativeCapture.origin[0]=currentOrigin.x;nativeCapture.origin[1]=currentOrigin.y;nativeCapture.origin[2]=currentOrigin.z;}
                bool complete=true;unsigned n=0;
                for(unsigned i=0;i<4096;++i){
                    if((i&63u)==0&&std::chrono::steady_clock::now()-now>std::chrono::milliseconds(4)){++fullSectionTimeouts;complete=false;break;}
                    Pos cell{currentOrigin.x+int(i&15u),currentOrigin.y+int((i>>4)&15u),currentOrigin.z+int(i>>8)};
                    auto* observed=originalGetBlock(region,&cell,0);if(!observed){complete=false;continue;}
                    bool solidity=originalSolid(region,&cell);cave.observe(cell,solidity);++n;
                    if(nativeCaptureTicket)capture_cell(i,observed,solidity);
                }
                fullSectionReads.fetch_add(n,std::memory_order_relaxed);
                if(complete&&n==4096){fullSnapshotRead=true;if(nativeCaptureTicket)nativeCaptureComplete=true;}
            }
        }
    }
    return false;
}
void draw_text(void* context,void* font,const void* rect,const std::string& text,const void* color,uint8_t alignment,float alpha,const void* measure,const void* caret){
    if(!originalText)return;
    if(active.load(std::memory_order_relaxed)){
        textRaw.fetch_add(1,std::memory_order_relaxed);
        if(hudScreen.load(std::memory_order_relaxed)){
            textHud.fetch_add(1,std::memory_order_relaxed);
            if(text.empty())textEmpty.fetch_add(1,std::memory_order_relaxed);
            if(alpha==0.0f)textZeroAlpha.fetch_add(1,std::memory_order_relaxed);
            bool eligible=context&&font&&alpha==0.0f&&!measure&&!caret&&text.empty();
            if(eligible)textEligible.fetch_add(1,std::memory_order_relaxed);
            if(hudRequested.load(std::memory_order_relaxed)){
                hudTextCalls.fetch_add(1,std::memory_order_relaxed);
                if(eligible){hudTextCulled.fetch_add(1,std::memory_order_relaxed);return;}
            }
        }else textOther.fetch_add(1,std::memory_order_relaxed);
    }
    originalText(context,font,rect,text,color,alignment,alpha,measure,caret);
}
std::mutex installLock;
std::atomic<uint64_t> exports{0},invalid{0},nested{0},inflight{0},peakInflight{0};
struct Stats {
    std::atomic<uint64_t> count{0},totalNs{0},maximumNs{0},slow5{0},slow20{0};
};
std::array<Stats,3> stats;
using Clock=std::chrono::steady_clock;
void update_max(std::atomic<uint64_t>& dst,uint64_t v){
    auto old=dst.load(std::memory_order_relaxed);
    while(old<v&&!dst.compare_exchange_weak(old,v,std::memory_order_relaxed)){}
}
struct Scan {
    std::array<unsigned,12> matches{};
    std::array<uintptr_t,12> addresses{};
};
int scan_game(dl_phdr_info* info,size_t,void* data){
    if(!info->dlpi_name)return 0;
    const char* slash=std::strrchr(info->dlpi_name,'/');
    const char* basename=slash?slash+1:info->dlpi_name;
    if(std::strcmp(basename,"libminecraftpe.so"))return 0;
    auto& s=*static_cast<Scan*>(data);
    std::array<std::span<const int>,12> patterns={std::span<const int>(builderPattern),std::span<const int>(tessellationPattern),std::span<const int>(dirtyPattern),std::span<const int>(solidPattern),std::span<const int>(textPattern),std::span<const int>(getBlockPattern),std::span<const int>(facePattern0),std::span<const int>(facePattern1),std::span<const int>(facePattern2),std::span<const int>(facePattern3),std::span<const int>(facePattern4),std::span<const int>(facePattern5)};
    for(unsigned i=0;i<info->dlpi_phnum;++i){
        const auto& p=info->dlpi_phdr[i];
        if(p.p_type!=PT_LOAD||(p.p_flags&(PF_R|PF_X))!=(PF_R|PF_X)||p.p_memsz==0)continue;
        uintptr_t start=info->dlpi_addr+p.p_vaddr;
        if(start%4||p.p_memsz>512ull*1024*1024)continue;
        auto bytes=std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(start),static_cast<size_t>(p.p_memsz));
        for(unsigned j=0;j<patterns.size();++j){
            if(s.matches[j]>1)continue;
            auto hit=find_matches(bytes,patterns[j]);
            if(hit.count){if(!s.matches[j])s.addresses[j]=start+hit.offset;s.matches[j]=std::min(2u,s.matches[j]+static_cast<unsigned>(hit.count));}
        }
    }
    return 1;
}
void build(void* builder,const void* geometry,bool transparentLeaves,int lighting,bool forExport,const void* capabilities){
    if(!original)return;
    if(!active.load(std::memory_order_relaxed)){
        original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;
    }
    if(depth){nested.fetch_add(1,std::memory_order_relaxed);struct Guard{bool prev=queryScope,prevFace=faceScopeValid;Guard(){queryScope=false;faceScopeValid=false;++depth;}~Guard(){--depth;queryScope=prev;faceScopeValid=prevFace;}} guard;original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;}
    if(forExport||!builder||!geometry){
        (forExport?exports:invalid).fetch_add(1,std::memory_order_relaxed);
        original(builder,geometry,transparentLeaves,lighting,forExport,capabilities);return;
    }
    bool fast=requested.load(std::memory_order_relaxed);
    if(fast){fastRequestedBuilds.fetch_add(1,std::memory_order_relaxed);if(transparentLeaves)fastEligibleBuilds.fetch_add(1,std::memory_order_relaxed);}
    bool effective=transparentLeaves; // Preserve native material/geometry contract.
    unsigned cohort=transparentLeaves?(effective?0u:2u):1u;
    // No access to native object fields, no reads of block memory, and no
    // change to lighting, capabilities, chunk identity, order or export work.
    struct Scope{
        Scope(){++depth;auto n=inflight.fetch_add(1,std::memory_order_relaxed)+1;update_max(peakInflight,n);}
        ~Scope(){inflight.fetch_sub(1,std::memory_order_relaxed);--depth;}
    } scope;
    nativeCaptureTicket=0;nativeCaptureComplete=false;
    faceLocal={};fullSnapshotRead=false;faceSurvey=false;leafScope=false;faceScopeValid=false;currentBuilderTess=nullptr;faceSampleBudget=16;leafLookupBudget=32;
    cacheScope=false;
    osmium::phase::Camera camBefore{};Pos buildOrigin{};bool originOK=false;nearCameraSection=false;
    bool captureWanted=osmium::renderer::native_capture_requested();
    if(caveRequested.load(std::memory_order_relaxed)||captureWanted){
        camBefore=osmium::phase::camera();
        if(camBefore.valid){originOK=read_candidate(geometry,0x38,buildOrigin)&&plausible_chunk_origin(buildOrigin.x,buildOrigin.y,buildOrigin.z)&&buildOrigin.y%16==0;
            if(originOK){auto cx=section(int32_t(std::floor(camBefore.eye[0]))),cy=section(int32_t(std::floor(camBefore.eye[1]))),cz=section(int32_t(std::floor(camBefore.eye[2])));
                nearCameraSection=std::abs(section(buildOrigin.x)-cx)<=2&&std::abs(section(buildOrigin.y)-cy)<=2&&std::abs(section(buildOrigin.z)-cz)<=2;}}
    }
    caveScope=solidInstalled&&(caveRequested||debugRequested||(captureWanted&&nearCameraSection))&&(nearCameraSection||sampleSequence.fetch_add(1,std::memory_order_relaxed)%8==0);
    queryScope=cacheScope||caveScope;
    faceSurvey=caveScope;countFaces=faceSurvey||profileFaces.load(std::memory_order_relaxed);
    leafScope=false;
    if(leafScope||faceSurvey){faceScopeValid=read_candidate(geometry,0x38,currentOrigin)&&plausible_chunk_origin(currentOrigin.x,currentOrigin.y,currentOrigin.z)&&read_candidate(builder,0x10,currentBuilderTess)&&currentBuilderTess; if(faceScopeValid)faceMeshOwnerOK++;}
    if(cacheScope)memo={};if(caveScope){cave={};caveRegion=nullptr;}
    osmium::visibility::Ticket graphTicket=0;
    if(originOK&&camBefore.valid)graphTicket=osmium::visibility::begin_build(buildOrigin,camBefore.generation,caveScope&&nearCameraSection);
    qCalls=qSaved=qAudits=qMismatch=0;
    const auto start=Clock::now();
    original(builder,geometry,effective,lighting,forExport,capabilities);
    queryScope=false;faceScopeValid=false;leafScope=false;faceSurvey=false;countFaces=false;currentBuilderTess=nullptr;publish_faces();
    auto ns=static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count());
    if(cacheScope){cacheBuilds.fetch_add(1,std::memory_order_relaxed);cacheBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    else if(!caveScope){plainBuilds.fetch_add(1,std::memory_order_relaxed);plainBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    if(caveScope){previewBuilds.fetch_add(1,std::memory_order_relaxed);previewBuildNs.fetch_add(ns,std::memory_order_relaxed);}
    if(qCalls)queryBuildsWithHits.fetch_add(1,std::memory_order_relaxed);
    if(caveScope&&!cave.started)previewNoData.fetch_add(1,std::memory_order_relaxed);
    queryCalls.fetch_add(qCalls,std::memory_order_relaxed);querySaved.fetch_add(qSaved,std::memory_order_relaxed);queryAudits.fetch_add(qAudits,std::memory_order_relaxed);queryMismatch.fetch_add(qMismatch,std::memory_order_relaxed);
    if(caveScope&&cave.started){auto t=Clock::now();auto summary=cave.summarize();auto r=summary.cells;auto portals=summary.portals;cavePortalSamples++;cavePortalOpenPairs+=portals.connected;cavePortalBlockedPairs+=15-portals.connected;if(portals.complete){caveCompleteSections++;if(fullSnapshotRead){++fullSectionComplete;auto camAfter=osmium::phase::camera();if(camAfter.valid&&camBefore.valid&&camAfter.generation==camBefore.generation){++cameraLinkedSections;osmium::visibility::publish(graphTicket,cave,camAfter.generation);}}}previewAnalyzeNs.fetch_add(static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-t).count()),std::memory_order_relaxed);caveSections.fetch_add(1,std::memory_order_relaxed);caveKnown.fetch_add(r.known,std::memory_order_relaxed);caveSolid.fetch_add(r.solid,std::memory_order_relaxed);caveSealed.fetch_add(r.sealedOpen,std::memory_order_relaxed);caveConflicts.fetch_add(r.conflicts,std::memory_order_relaxed);}
    // Only a sampled read, after original returns; the builder may already
    // have consumed/reset its mesh. Empty is not proof of empty terrain.
    // Post-build buffers are consumed. Only live face samples are used.
    if(nativeCaptureTicket){auto after=osmium::phase::camera();
        bool valid=nativeCaptureComplete&&camBefore.valid&&after.valid&&after.generation==camBefore.generation&&cave.portals().complete;
        nativeCapture.world_generation=camBefore.generation;
        osmium::renderer::finish_native_capture(nativeCaptureTicket,valid?&nativeCapture:nullptr);nativeCaptureTicket=0;nativeBlockKeys={};}
    osmium::visibility::abandon(graphTicket,camBefore.generation);
    cacheScope=caveScope=false;
    auto& x=stats[cohort];
    x.totalNs.fetch_add(ns,std::memory_order_relaxed);x.count.fetch_add(1,std::memory_order_relaxed);
    update_max(x.maximumNs,ns);
    if(ns>5000000)x.slow5.fetch_add(1,std::memory_order_relaxed);
    if(ns>20000000)x.slow20.fetch_add(1,std::memory_order_relaxed);
}
}
namespace {
struct ExecCheck{uintptr_t target;bool found=false;};
std::atomic<unsigned> rttiNameMatches{0},rttiTypeMatches{0},rttiTableMatches{0};
struct RttiScan{uintptr_t target=0;unsigned names=0,types=0,tables=0;};
int resolve_text_rtti(dl_phdr_info* i,size_t,void* opaque){
    auto& result=*static_cast<RttiScan*>(opaque);
    if(!i->dlpi_name)return 0;const char* slash=std::strrchr(i->dlpi_name,'/');
    if(std::strcmp(slash?slash+1:i->dlpi_name,"libminecraftpe.so"))return 0;
    constexpr char name[]="24MinecraftUIRenderContext";
    uintptr_t nameAt=0,relro=0;size_t relroSize=0;
    for(unsigned j=0;j<i->dlpi_phnum;++j){
        const auto& p=i->dlpi_phdr[j];auto start=i->dlpi_addr+p.p_vaddr;
        if(p.p_type==PT_GNU_RELRO){relro=start;relroSize=p.p_memsz;}
        if(p.p_type!=PT_LOAD||(p.p_flags&(PF_R|PF_W|PF_X))!=PF_R||p.p_memsz<sizeof(name)||p.p_memsz>512ull*1024*1024)continue;
        const auto* base=reinterpret_cast<const char*>(start);size_t remain=p.p_memsz;
        while(remain>=sizeof(name)){
            auto* q=static_cast<const char*>(std::memchr(base,name[0],remain-sizeof(name)+1));if(!q)break;
            if(!std::memcmp(q,name,sizeof(name))){nameAt=reinterpret_cast<uintptr_t>(q);if(++result.names>1)return 1;}
            auto delta=size_t(q-base)+1;base+=delta;remain-=delta;
        }
    }
    if(result.names!=1||!relro||relroSize<16||relroSize>128ull*1024*1024||relro%8)return 1;
    // Require RELRO to lie in a mapped readable load segment.
    bool readable=false;for(unsigned j=0;j<i->dlpi_phnum;++j){const auto& p=i->dlpi_phdr[j];auto start=i->dlpi_addr+p.p_vaddr;if(p.p_type==PT_LOAD&&(p.p_flags&PF_R)&&relro>=start&&relro-start<=p.p_memsz&&relroSize<=p.p_memsz-(relro-start))readable=true;}
    if(!readable)return 1;
    auto word=[&](size_t offset){uintptr_t v=0;std::memcpy(&v,reinterpret_cast<const void*>(relro+offset),8);return v;};
    uintptr_t type=0;
    for(size_t k=8;k+8<=relroSize;k+=8)if(word(k)==nameAt&&word(k-8)){type=relro+k-8;if(++result.types>1)return 1;}
    if(result.types!=1)return 1;
    for(size_t k=8;k+8*8<=relroSize;k+=8)if(word(k)==type&&word(k-8)==0){
        auto candidate=word(k+7*8);bool exec=false;
        for(unsigned j=0;j<i->dlpi_phnum;++j){const auto& p=i->dlpi_phdr[j];auto start=i->dlpi_addr+p.p_vaddr;if(p.p_type==PT_LOAD&&(p.p_flags&PF_X)&&candidate>=start&&candidate-start<p.p_memsz)exec=true;}
        if(exec&&candidate%4==0){result.target=candidate;if(++result.tables>1){result.target=0;return 1;}}
    }
    return 1;
}
int check_exec(dl_phdr_info* i,size_t,void* opaque){
    auto& c=*static_cast<ExecCheck*>(opaque);
    if(!i->dlpi_name)return 0;
    const char* slash=std::strrchr(i->dlpi_name,'/');
    if(std::strcmp(slash?slash+1:i->dlpi_name,"libminecraftpe.so"))return 0;
    for(unsigned j=0;j<i->dlpi_phnum;++j){const auto& p=i->dlpi_phdr[j];auto start=i->dlpi_addr+p.p_vaddr;
        if(p.p_type==PT_LOAD&&(p.p_flags&PF_X)&&c.target>=start&&c.target-start<p.p_memsz){c.found=true;return 1;}}
    return 1;
}
}
void install(Hook hook,const std::string& buildId){
    std::lock_guard lock(installLock);
    if(status.load()==3||status.load()==4)return;
    if(buildId!=targetId||!hook){status=1;return;}
    Scan scan;dl_iterate_phdr(scan_game,&scan);
    builderMatches=scan.matches[0];tessellationMatches=scan.matches[1];dirtyMatches=scan.matches[2];solidMatches=scan.matches[3];textMatches=scan.matches[4];getBlockMatches=scan.matches[5];
    if(scan.matches[0]!=1||scan.matches[1]!=1||scan.matches[2]!=1||
       scan.addresses[0]==scan.addresses[1]||scan.addresses[0]==scan.addresses[2]||scan.addresses[1]==scan.addresses[2]){
        status=2;return;
    }
    // The established execution adapter retains a process-lifetime self pin.
    // No guessed fixed addresses, and no forced rebuild / invalidation.
    auto rc=hook(reinterpret_cast<void*>(scan.addresses[0]),reinterpret_cast<void*>(&build),reinterpret_cast<void**>(&original),200);
    status=(rc==0&&original)?3:4;
    auto unique=[&](unsigned i){if(scan.matches[i]!=1)return false;for(unsigned j=0;j<scan.matches.size();++j)if(i!=j&&scan.matches[j]&&scan.addresses[j]==scan.addresses[i])return false;return true;};
    // Schema 11 proved there are no calls in the builder scope. Install
    // no redundant global solid/text detours. These verified addresses
    // are read-only providers invoked only by explicit bounded surveys.
    if(status==3&&unique(3)){originalSolid=reinterpret_cast<SolidFn>(scan.addresses[3]);solidInstalled=true;}
    unsigned fm=0;
    for(unsigned i=0;i<6;++i){faceMatches[i]=scan.matches[6+i];if(status==3&&unique(6+i)&&hook(reinterpret_cast<void*>(scan.addresses[6+i]),reinterpret_cast<void*>(faceDetours[i]),reinterpret_cast<void**>(&originalFaces[i]),200)==0&&originalFaces[i])fm|=1u<<i;}
    faceInstalled=fm;
    if(status==3&&unique(5)){originalGetBlock=reinterpret_cast<GetBlockFn>(scan.addresses[5]);getBlockInstalled=true;}
    __android_log_print(ANDROID_LOG_INFO,"Osmium","Terrain builder hook status=%d",status.load());
}
void enable(){osmium::visibility::reset();profileFaces=false;requested=false;cacheRequested=false;caveRequested=false;debugRequested=false;hudRequested=false;hudScreen=false;active=true;}
void disable(){active=false;osmium::visibility::reset();requested=false;cacheRequested=false;caveRequested=false;debugRequested=false;hudRequested=false;hudScreen=false;}
bool available(){return status.load()==3;}
void set_fast_leaves(bool){requested=false;}
bool fast_leaves(){return requested.load();}
bool query_available(){return solidInstalled.load()&&getBlockInstalled.load()&&faceInstalled.load()!=0;}
void set_profiling(bool v){profileFaces=v;}
bool hud_available(){return textInstalled.load();}
void set_options(bool cache,bool caveMode,bool debug,bool hud){cacheRequested=false;(void)cache;caveRequested=caveMode&&query_available();debugRequested=debug;hudRequested=false;(void)hud;osmium::visibility::set_enabled(caveRequested.load());}
void set_hud_screen(bool v){hudScreen=v;}
std::string debug_summary(){std::ostringstream o;o<<"Chunk builds: "<<(stats[0].count.load()+stats[1].count.load()+stats[2].count.load())<<" | workers: "<<peakInflight.load()<<"\nCave preview: "<<caveSections.load()<<" samples | known cells: "<<caveKnown.load()<<"\nSealed open candidates: "<<caveSealed.load()<<" | actual chunk skips: 0\nPortal samples: "<<cavePortalSamples.load()<<" | complete sections: "<<caveCompleteSections.load()<<"\nFull snapshots: "<<fullSectionComplete.load()<<" / "<<fullSectionAttempts.load()<<"\nQuery saved: "<<querySaved.load()<<" | mismatches: "<<queryMismatch.load()<<"\n"<<osmium::visibility::debug_line();return o.str();}
std::string diagnostics(){
    std::ostringstream o;o<<" terrain_hook_status="<<status.load()<<" terrain_builder_matches="<<builderMatches.load()
     <<" terrain_tessellation_matches="<<tessellationMatches.load()<<" terrain_dirty_matches="<<dirtyMatches.load()
     <<" terrain_fast_leaves="<<requested.load()<<" terrain_inflight="<<inflight.load()<<" terrain_peak_inflight="<<peakInflight.load()
     <<" terrain_export_passthrough="<<exports.load()<<" terrain_invalid_passthrough="<<invalid.load()<<" terrain_nested_passthrough="<<nested.load();
    o<<" terrain_solid_matches="<<solidMatches.load()<<" terrain_solid_hook=0 terrain_solid_provider="<<solidInstalled.load()<<" terrain_query_cache="<<cacheRequested.load()<<" terrain_query_quarantine="<<cacheQuarantine.load()<<" terrain_query_calls="<<queryCalls.load()<<" terrain_query_saved="<<querySaved.load()<<" terrain_query_audits="<<queryAudits.load()<<" terrain_query_mismatch="<<queryMismatch.load()<<" terrain_cache_builds="<<cacheBuilds.load()<<" terrain_cache_build_ms="<<cacheBuildNs.load()/1000000.0<<" cave_preview="<<caveRequested.load()<<" cave_samples="<<caveSections.load()<<" cave_known_cells="<<caveKnown.load()<<" cave_solid_cells="<<caveSolid.load()<<" cave_sealed_open_candidates="<<caveSealed.load()<<" cave_conflicts="<<caveConflicts.load()<<" cave_actual_chunk_skips=0 hud_text_matches="<<textMatches.load()<<" hud_text_hook="<<textInstalled.load()<<" hud_culling="<<hudRequested.load()<<" hud_text_calls="<<hudTextCalls.load()<<" hud_text_culled="<<hudTextCulled.load()<<" cave_portal_samples="<<cavePortalSamples.load()<<" cave_portal_connected_pairs="<<cavePortalOpenPairs.load()<<" cave_portal_blocked_pairs="<<cavePortalBlockedPairs.load()<<" cave_complete_sections="<<caveCompleteSections.load()<<" cave_debug="<<debugRequested.load()<<" terrain_plain_builds="<<plainBuilds.load()<<" terrain_plain_build_ms="<<plainBuildNs.load()/1000000.0<<" cave_preview_builds="<<previewBuilds.load()<<" cave_preview_build_ms="<<previewBuildNs.load()/1000000.0<<" cave_preview_analysis_ms="<<previewAnalyzeNs.load()/1000000.0;
    o<<" terrain_solid_raw="<<solidRaw.load()<<" terrain_solid_inside_builder="<<solidInside.load()<<" terrain_solid_outside_builder="<<solidOutside.load()<<" terrain_solid_scope_off="<<solidScopeOff.load()<<" terrain_solid_invalid="<<solidInvalid.load()<<" terrain_query_builds_with_hits="<<queryBuildsWithHits.load()<<" terrain_getblock_matches="<<getBlockMatches.load()<<" terrain_getblock_hook=0 terrain_getblock_provider="<<getBlockInstalled.load()<<" terrain_getblock_raw="<<getBlockRaw.load()<<" terrain_getblock_inside_builder="<<getBlockInside.load()<<" terrain_getblock_outside_builder="<<getBlockOutside.load()<<" terrain_getblock_null="<<getBlockNull.load()<<" cave_preview_no_data="<<previewNoData.load()<<" fast_leaves_requested_builds="<<fastRequestedBuilds.load()<<" fast_leaves_eligible_builds="<<fastEligibleBuilds.load()<<" hud_text_raw="<<textRaw.load()<<" hud_text_hud_framescope="<<textHud.load()<<" hud_text_other_framescope="<<textOther.load()<<" hud_text_empty="<<textEmpty.load()<<" hud_text_zero_alpha="<<textZeroAlpha.load()<<" hud_text_eligible="<<textEligible.load();
    o<<" terrain_face_hook_mask="<<faceInstalled.load()<<" terrain_solid_inside_face="<<solidInFace.load()<<" terrain_getblock_inside_face="<<getBlockInFace.load()<<" terrain_survey_builds="<<surveyBuilds.load()<<" terrain_survey_origin_ok="<<surveyOriginOK.load()<<" terrain_survey_headers_ok="<<surveyHeaderOK.load()<<" terrain_survey_nonempty="<<surveyNonempty.load()<<" terrain_survey_read_fail="<<surveyReadFailure.load()<<" terrain_survey_layout_rejected="<<surveyLayoutRejected.load()<<" terrain_survey_errno="<<surveyErrno.load()<<" terrain_survey_candidate_vertices="<<surveyVertices.load()<<" terrain_survey_candidate_colors="<<surveyColors.load()<<" terrain_survey_candidate_uvs="<<surveyUvs.load()<<" terrain_survey_candidate_capacity="<<surveyCapacity.load()<<" hud_text_route="<<textRoute.load()<<" hud_text_vtable_resolved="<<textVtableResolved.load();
    for(unsigned i=0;i<6;++i)o<<" terrain_face"<<i<<"_matches="<<faceMatches[i].load()<<" terrain_face"<<i<<"_raw="<<faceRaw[i].load()<<" terrain_face"<<i<<"_inside_builder="<<faceInBuilder[i].load()<<" terrain_face"<<i<<"_outside_builder="<<faceOutsideBuilder[i].load();
    o<<" terrain_face_build_publishes="<<faceBuildPublishes.load()<<" terrain_live_face_samples="<<faceSamples.load()<<" terrain_live_face_vertex_delta="<<faceVertexDeltas.load()<<" terrain_live_face_quads="<<faceQuadSamples.load()<<" terrain_live_face_invalid_delta="<<faceInvalidDelta.load()<<" terrain_live_face_mesh_mismatch="<<faceMeshMismatch.load()<<" terrain_face_scope_valid="<<faceMeshOwnerOK.load()<<" leaf_name_reads="<<leafNameReadOK.load()<<" leaf_candidates="<<leafCandidates.load()<<" leaf_source_match="<<leafSourceMatch.load()<<" leaf_neighbor_same="<<leafNeighborSame.load()<<" leaf_culled="<<leafCulled.load()<<" leaf_budget_exhausted="<<leafBudgetExhausted.load()<<" leaf_shape_rejected="<<leafShapeRejected.load()<<" cave_explicit_solid_queries="<<caveExplicitQueries.load()<<" hud_rtti_names="<<rttiNameMatches.load()<<" hud_rtti_types="<<rttiTypeMatches.load()<<" hud_rtti_tables="<<rttiTableMatches.load();
    using osmium::evidence::state;
    o<<" legacy_leaf_face_suppression=disabled_visual_regression"
     <<" feature_chunk_query_cache=disabled_no_native_hits"
     <<" feature_cave_preview="<<state(true,query_available(),caveRequested.load()||debugRequested.load(),previewBuilds.load(),caveExplicitQueries.load(),caveSections.load(),false,true)
     <<" feature_legacy_hud_text="<<state(true,textInstalled.load(),hudRequested.load(),textRaw.load(),hudTextCalls.load(),hudTextCulled.load())
     <<" leaf_visual_regression_guard=1 feature_custom_chunk_mesh=not_integrated feature_chunk_occlusion=not_integrated feature_native_buffer_pool=not_integrated";
    o<<osmium::visibility::diagnostics();
    o<<" terrain_face_profile_full="<<profileFaces.load()<<" cave_full_attempts="<<fullSectionAttempts.load()<<" cave_full_cell_reads="<<fullSectionReads.load()<<" cave_full_complete="<<fullSectionComplete.load()<<" cave_full_budget_timeouts="<<fullSectionTimeouts.load()<<" cave_full_invalid_range="<<fullSectionInvalid.load()<<" cave_full_camera_candidate="<<cameraLinkedSections.load();
    constexpr const char* labels[]={"terrain_transparent","terrain_native_opaque","terrain_forced_opaque"};
    for(unsigned i=0;i<3;++i){
        auto& x=stats[i];auto n=x.count.load();auto total=x.totalNs.load();
        o<<" "<<labels[i]<<"_builds="<<n<<" "<<labels[i]<<"_total_ms="<<total/1000000.0
         <<" "<<labels[i]<<"_mean_ms="<<(n?total/1000000.0/n:0)
         <<" "<<labels[i]<<"_max_ms="<<x.maximumNs.load()/1000000.0
         <<" "<<labels[i]<<"_slow5="<<x.slow5.load()<<" "<<labels[i]<<"_slow20="<<x.slow20.load();
    }
    return o.str();
}
}
