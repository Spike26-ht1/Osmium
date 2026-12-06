#include "renderer_lab.h"
#include "../renderer/gles_backend.h"
#include <atomic>
#include <mutex>
#include <sstream>
namespace osmium::renderer {
namespace{std::atomic<bool> requested{false},running{false};std::mutex mu;LabReport last{};unsigned runs=0;}
void request_lab(){if(!running)requested=true;}
void tick_lab(){if(!requested.exchange(false))return;running=true;LabReport r;try{r=run_lab(true);}catch(...){r.result=-8;}{std::lock_guard l(mu);last=r;++runs;}running=false;}
std::string lab_summary(){std::lock_guard l(mu);std::ostringstream o;o<<"Osmium Renderer 1.0 | isolated lab\n"<<(running?"Running":requested?"Requested":last.result==1?"Rendered and verified":last.result?"Failed":"Not run")<<" | result "<<last.result<<"\nVertices: "<<last.vertices<<" | indices: "<<last.indices<<" | pixels: "<<last.pixels<<"\nGameplay: RenderDragon fallback (no replacement)";return o.str();}
std::string lab_diagnostics(){std::lock_guard l(mu);std::ostringstream o;o<<" renderer_abi=1 renderer_replacement_ready=0 renderer_native_provider=0 renderer_lab_runs="<<runs<<" renderer_lab_result="<<last.result<<" renderer_lab_faces="<<last.faces<<" renderer_lab_vertices="<<last.vertices<<" renderer_lab_indices="<<last.indices<<" renderer_lab_draws="<<last.draws<<" renderer_lab_pixels="<<last.pixels<<" renderer_lab_buffer_bytes="<<last.gpu_bytes<<" renderer_lab_cpu_wall_us="<<last.cpu_us;return o.str();}
}
