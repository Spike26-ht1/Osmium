#include "renderer_lab.h"
#include "../renderer/gles_backend.h"
#include "native_phase.h"
#include <chrono>
#include <atomic>
#include <mutex>
#include <sstream>
namespace osmium::renderer {
namespace{std::atomic<bool> requested{false},running{false};std::mutex mu;LabReport last{};unsigned runs=0;
using Clock=std::chrono::steady_clock;
std::atomic<bool> captureWanted{false};uint64_t serial=0,activeTicket=0;unsigned attempts=0,accepted=0,failed=0;Clock::time_point deadline{};OsmiumNativeSectionV1 native{};CaptureReport preview{};uint64_t previewAttempt=0;
}
void request_native_capture(){
    std::lock_guard l(mu);if(activeTicket||captureWanted)return;
    native={};preview={};attempts=0;deadline=Clock::now()+std::chrono::seconds(45);captureWanted=true;
}
bool native_capture_requested(){return captureWanted.load(std::memory_order_relaxed);}
uint64_t claim_native_capture(){
    if(!captureWanted)return 0;std::lock_guard l(mu);
    if(!captureWanted||activeTicket||Clock::now()>deadline||attempts>=8)return 0;
    captureWanted=false;++attempts;return activeTicket=++serial;
}
void finish_native_capture(uint64_t ticket,const OsmiumNativeSectionV1* value){
    if(!ticket)return;std::lock_guard l(mu);if(ticket!=activeTicket)return;activeTicket=0;
    if(value&&value->capture_ticket==ticket&&value->world_generation&&value->struct_size==sizeof(*value)){
        native=*value;++accepted;
    }else{++failed;if(attempts<8&&Clock::now()<deadline)captureWanted=true;}
}
void request_lab(){if(!running)requested=true;}
void tick_lab(){
    OsmiumNativeSectionV1 input{};auto cam=osmium::phase::camera();
    {std::lock_guard l(mu);if(captureWanted&&Clock::now()>deadline){captureWanted=false;++failed;}
        if(cam.valid&&native.world_generation==cam.generation&&native.capture_ticket&&previewAttempt!=native.capture_ticket){input=native;previewAttempt=input.capture_ticket;}}
    if(input.capture_ticket){CaptureReport report{};try{report=render_capture_model(input,true);}catch(...){report.result=-9;report.ticket=input.capture_ticket;}
        auto after=osmium::phase::camera();std::lock_guard l(mu);if(native.capture_ticket==report.ticket&&after.valid&&after.generation==input.world_generation)preview=report;}
    if(!requested.exchange(false))return;running=true;LabReport r;try{r=run_lab(true);}catch(...){r.result=-8;}{std::lock_guard l(mu);last=r;++runs;}running=false;}
std::string lab_summary(){std::lock_guard l(mu);std::ostringstream o;o<<"Osmium Renderer 1.0 | isolated lab\n"<<(running?"Running":requested?"Requested":last.result==1?"Rendered and verified":last.result?"Failed":"Not run")<<" | result "<<last.result<<"\nVertices: "<<last.vertices<<" | indices: "<<last.indices<<" | pixels: "<<last.pixels<<"\nNative block snapshot: "<<(activeTicket?"Capturing":captureWanted?"Awaiting nearby chunk rebuild":native.world_generation?"Captured":"Not captured")<<" | attempts "<<attempts<<"\nNamed cells: "<<native.named_cells<<" / 4096 | palette: "<<native.palette_count<<" | solid query cells: "<<native.solid_cells<<"\nCaptured ID model (diagnostic): "<<preview.result<<" | vertices "<<preview.vertices<<" | pixels "<<preview.pixels<<"\nGameplay: RenderDragon fallback (no replacement)";return o.str();}
std::string lab_diagnostics(){std::lock_guard l(mu);std::ostringstream o;o<<" renderer_abi=1 renderer_replacement_ready=0 renderer_native_provider=0 renderer_lab_runs="<<runs<<" renderer_lab_result="<<last.result<<" renderer_lab_faces="<<last.faces<<" renderer_lab_vertices="<<last.vertices<<" renderer_lab_indices="<<last.indices<<" renderer_lab_draws="<<last.draws<<" renderer_lab_pixels="<<last.pixels<<" renderer_lab_buffer_bytes="<<last.gpu_bytes<<" renderer_lab_cpu_wall_us="<<last.cpu_us<<" renderer_native_snapshot_attempts="<<serial<<" renderer_native_snapshot_accepted="<<accepted<<" renderer_native_snapshot_failed="<<failed<<" renderer_native_snapshot_waiting="<<captureWanted.load()<<" renderer_native_snapshot_named="<<native.named_cells<<" renderer_native_snapshot_palette="<<native.palette_count<<" renderer_native_snapshot_solid="<<native.solid_cells<<" renderer_native_snapshot_world="<<native.world_generation<<" renderer_capture_model_result="<<preview.result<<" renderer_capture_model_ticket="<<preview.ticket<<" renderer_capture_model_occupied="<<preview.occupied<<" renderer_capture_model_vertices="<<preview.vertices<<" renderer_capture_model_indices="<<preview.indices<<" renderer_capture_model_pixels="<<preview.pixels<<" renderer_capture_model_draws="<<preview.draws<<" renderer_capture_model_upload="<<preview.upload<<" renderer_capture_model_second_upload="<<preview.secondUpload;return o.str();}
int copy_native_snapshot(OsmiumNativeSectionV1* out){
    if(!out||out->struct_size!=sizeof(*out))return 0;
    auto cam=osmium::phase::camera();std::lock_guard l(mu);
    if(!cam.valid||!native.world_generation||cam.generation!=native.world_generation)return 0;
    *out=native;return 1;
}
}
extern "C" OSMIUM_API int osmium_renderer_native_snapshot(OsmiumNativeSectionV1* out){return osmium::renderer::copy_native_snapshot(out);}
