#include "hud_batch_policy.hpp"
#include "policy.hpp"
#include "hud_state_policy.hpp"
#include "diagnostic_fields.hpp"
#include "live_policy.hpp"
#include "vector_state_policy.hpp"
#include "particle_policy.hpp"
#include "particle_distance.hpp"
#include "client_render_policy.hpp"
#include "texture_policy.hpp"
#include "rgba_half.hpp"
#include "occlusion_policy.hpp"
#include "mesh_policy.hpp"
#include "chunk_visibility.hpp"
#include "hud_probe.hpp"
#include "buffer_policy.hpp"
#include "native_options.hpp"
#include <cassert>
#include <sstream>
int main(){using namespace osmium;
 {
  const HudIconGroup a{2,0,0,4}, b{2,0,4,3}, c{3,0,4,3}, gap{2,0,5,3}, empty{2,0,4,0}, rest{2,0,4,hud_icon_rest};
  uint64_t count=0;
  assert(hud_group_count(a,count)&&count==4);
  assert(hud_merge_pair(a,b)==7);
  assert(hud_merge_pair(a,c)==0&&hud_merge_pair(a,gap)==0&&hud_merge_pair(a,empty)==0);
  assert(hud_merge_pair(a,rest)==0&&!hud_group_count(rest,count));
  assert(hud_merge_pair(a,HudIconGroup{2,0,127,2})==0);
  assert(hud_merge_pair(a,HudIconGroup{-1,0,4,3})==0);
  uintptr_t vertex=0;
  assert(hud_vertex_address(0x1000,0,vertex)&&vertex==0x1000);
  assert(hud_vertex_address(0x1000,4,vertex)&&vertex==0x1030);
  assert(!hud_vertex_address(std::numeric_limits<uintptr_t>::max()-4,1,vertex));
  uint64_t ns=0;assert(hud_gpu_duration(100,120,100,99,ns)&&ns==20);
  assert(!hud_gpu_duration(100,120,100,100,ns)&&!hud_gpu_duration(100,90,100,99,ns)&&!hud_gpu_duration(100,120,99,98,ns));
 }

 {
  HudStatePolicy h; using A=HudStatePolicy::Action;
  assert(hud_cap_slot(0x0be2)==-1&&hud_cap_slot(0x0c11)==-1);
  assert(h.action(0,true)==A::Forward&&h.action(0,true)==A::Forward&&h.action(0,true)==A::Confirm);
  h.confirm(0,true); assert(h.action(0,true)==A::Skip);
  assert(h.action(0,false)==A::Forward);
  h.invalidate(0);assert(h.action(0,false)==A::Forward);
  h.clear();assert(h.action(0,false)==A::Forward);
  h.action(0,false);assert(h.action(0,false)==A::Confirm);h.confirm(0,false);assert(h.action(0,false)==A::Forward);
  using R=HudRepeatedValue<std::array<int,4>>;
  R rect; const std::array<int,4> one{2,3,100,200},two{2,3,100,201};
  assert(rect.action(one)==R::Action::Forward);
  assert(rect.action(one)==R::Action::Forward);
  assert(rect.action(one)==R::Action::Confirm);
  rect.confirm(true);
  for(int i=0;i<5;++i)assert(rect.action(one)==R::Action::Skip);
  assert(rect.action(one)==R::Action::Audit);rect.confirm(true);
  assert(rect.action(two)==R::Action::Forward);
  rect.clear();assert(rect.action(two)==R::Action::Forward);
  assert(rect.action(two)==R::Action::Forward&&rect.action(two)==R::Action::Confirm);
  rect.confirm(false);assert(rect.action(two)==R::Action::Forward);
  assert(diagnostic_field("hud_scissor_skips")&&diagnostic_field("hud_backend_frames"));
  assert(diagnostic_field("hud_state_skips")&&diagnostic_field("hud_icon_calls"));
  std::istringstream cfg("hud_performance=1\n");assert(read_config(cfg).hud_performance);
  occlusion::NegativeCellCache n;assert(!n.contains(1,2,3));n.remember(1,2,3,occlusion::Cell::OpaqueFull);assert(!n.contains(1,2,3));n.remember(1,2,3,occlusion::Cell::Open);assert(n.contains(1,2,3));assert(!n.contains(1,2,4));
 }

 for(auto key:{"cave_render_hooks","cave_frames","cave_submit_calls","cave_scope_miss","cave_mode_keep","cave_source_miss","cave_bounds_miss","cave_checks","cave_queries","cave_render_skips","cave_render_native","cave_prepare_calls","cave_scope_budget","cave_scope_pc","cave_mode_camera","cave_source_actor","chunk_cave_enabled","native_hook_successes"})
  assert(diagnostic_field(key));
 assert(!diagnostic_field("unrelated"));
 assert(chunk::section_clip_candidate({0,0,0},{0,32,0}));
 assert(!chunk::section_clip_candidate({0,0,0},{0,31,0}));
 assert(chunk::section_clip_candidate({-1,-4,-1},{-8,-32,-8}));
 assert(!chunk::section_clip_candidate({0,0,0},{0,-1,0}));
 assert(!chunk::section_clip_candidate({INT32_MAX,0,0},{0,100,0}));
 assert(!chunk::section_clip_candidate({0,0,0},{0,NAN,0}));

 {
 using namespace osmium::chunk;
 PocketPos center{8,8,8},section{};
 auto closed=[&](PocketPos p){return p==center?Cell::Open:Cell::OpaqueFull;};
 assert(sealed_pocket(center,section,closed));
 assert(!sealed_pocket({0,8,8},section,[](PocketPos){return Cell::Open;}));
 assert(!sealed_pocket(center,section,[](PocketPos){return Cell::Open;}));
 assert(!sealed_pocket(center,section,[&](PocketPos p){return p==center?Cell::Open:Cell::Unknown;}));
 for(int axis=0;axis<3;++axis)for(int d:{-1,1}){
  auto hole=center;hole[axis]+=d;
  assert(!sealed_pocket(center,section,[&](PocketPos p){return p==hole?Cell::Unknown:closed(p);}));
  assert(sealed_pocket(center,section,[&](PocketPos p){return p==hole?Cell::Open:closed(p);}));
 }
 assert(sealed_pocket({-9,-35,4},{-16,-48,0},[](PocketPos p){return p==PocketPos{-9,-35,4}?Cell::Open:Cell::OpaqueFull;}));
 }
 std::istringstream in("vsync=0\nanisotropy=2\nlighter_min_filter=1\ndiagnostics=0\nanisotropy=99\nvsync=1x\n"); auto c=read_config(in);
 assert(c.vsync==0&&c.anisotropy==2&&c.lighter_min_filter&&!c.diagnostics);
 assert(swap_interval(1,0,1,2)==1);assert(swap_interval(1,0,0,2)==0);assert(swap_interval(2,-1,0,1)==2);
 assert(texture_value(0x84FE,8.f,c)==2.f);assert(texture_value(0x84FE,1,c)==1);assert(texture_value(0x84FE,0,c)==0);
 assert(texture_value(0x2801,0x2703,c)==0x2701);assert(texture_value(0x2801,0x2601,c)==0x2601);assert(texture_value(0x2800,0x2703,c)==0x2703);
 std::istringstream hud("fps=1\ncorner=3\npt=1\ncorner=8\n"); auto h=read_config(hud);assert(h.fps&&h.corner==3&&h.pt);
 std::istringstream dual("fps_cap=45\ndetailed_hud=1\nfps_cap=999\n");auto d=read_config(dual);assert(d.fps_cap==45&&d.detailed_hud);
 assert(cap_delay_ns(30,10000000)==23333333);assert(cap_delay_ns(60,20000000)==0);assert(cap_delay_ns(0,0)==0);assert(cap_delay_ns(45,-1)==0);
 std::istringstream more("pause_cap=15\nframe_stats=1\nui_scale=115\npause_cap=120\n");auto m=read_config(more);assert(m.pause_cap==15&&m.frame_stats&&m.ui_scale==115);
 assert(effective_cap(60,30,true)==30);assert(effective_cap(30,45,true)==30);assert(effective_cap(0,15,true)==15);assert(effective_cap(60,15,false)==60);assert(effective_cap(0,0,true)==0);
 for(int version:{0,267101,267102,267103}){
  std::istringstream cfg("render_profile="+std::to_string(version)+"\nrender_scale_percent=75\nbeacon_culling=1\nchunk_culler=1\nentity_radius=24\npause_cap=15\n");
  auto v=read_config(cfg);guard_experimental_config(v);
  assert(v.pause_cap==15&&v.beacon_culling==(version>=267102)&&v.chunk_culler==v.beacon_culling);
  assert(v.upscale_percent==(version>=267102?75:0));assert(v.entity_radius==0);
 }
 assert(!beacon_outside({-16,0,0},{0.5f,0,0.5f}));
 assert(beacon_outside({-17,0,0},{0.5f,0,0.5f}));
 assert(!beacon_outside({17,0,0},{INFINITY,0,0}));
 FramePacer pacer;
 assert(pacer.delay(0,60,false)==0);pacer.commit(0);
 assert(pacer.delay(10000000,60,false)==6666666);pacer.commit(17000000);
 assert(pacer.delay(18000000,60,false)==15333332);
 assert(pacer.delay(20000000,15,true)==0);pacer.commit(20000000);
 assert(pacer.delay(30000000,15,true)==56666666);
 pacer.commit(120000000);
 assert(pacer.delay(130000000,15,true)==56666666);
 assert(pacer.delay(140000000,15,false)==0);
 assert(pacer.delay(150000000,0,false)==0);
 std::istringstream migration("terrain_texture_downscale=1\npause_cap=30\nbeacon_culling=1\n");
 auto migrated=read_config(migration);assert(migrated.pause_cap==30&&migrated.beacon_culling);
 FrameWindow window;for(int i=1;i<=100;++i)window.add(i);assert(window.percentile(50)==50&&window.percentile(95)==95&&window.percentile(99)==99);window.clear();assert(window.percentile(95)==0);for(int i=0;i<300;++i)window.add(20);assert(window.count==240&&window.percentile(99)==20);
 std::string opt="gfx_viewdistance:128\r\ngfx_msaa:4\ngfx_transparentleaves:1\nother:abc";
 unsigned changed=0;assert(native_option_mask(opt)==7);auto patched=patch_native(opt,5,1,0,changed);assert(changed==7);assert(patched=="gfx_viewdistance:80\r\ngfx_msaa:1\ngfx_transparentleaves:0\nother:abc");assert(patch_native(opt,0,0,-1,changed)==opt&&changed==0);
 auto dup=opt+"\ngfx_msaa:2\n";assert(native_option_mask(dup)==5);patch_native(dup,0,1,-1,changed);assert(changed==0);
 assert(pacing_delay_ns(10,20,30)==10);assert(pacing_delay_ns(21,20,30)==0);assert(next_pacing_deadline_ns(100,103,20)==120);assert(next_pacing_deadline_ns(100,110,20)==130);assert(next_pacing_deadline_ns(0,110,20)==130);
 std::string part="gfx_particleviewdistance:0.5\r\nother:abc";bool pc=false;assert(native_option_mask(part)==8);assert(patch_particle(part,25,pc)=="gfx_particleviewdistance:0.25\r\nother:abc"&&pc);assert(patch_particle(part,50,pc)==part&&!pc);assert(patch_particle(part+"\ngfx_particleviewdistance:1",25,pc)==part+"\ngfx_particleviewdistance:1"&&!pc);
 std::istringstream newcfg("chunk_culler=1\nparticle_distance_blocks=25\n");auto nc=read_config(newcfg);assert(nc.chunk_culler&&nc.particle_percent==25);
 assert(reuse_candidate(0x8892,4096,true,0x88e8));assert(!reuse_candidate(0x8893,4096,true,0x88e8));assert(!reuse_candidate(0x8892,4096,false,0x88e8));assert(!reuse_candidate(0x8892,70000,true,0x88e8));assert(reuse_store(4096,0x88e8,4096,0x88e8,true,false,false,false,true));assert(!reuse_store(4096,0x88e8,8192,0x88e8,true,false,false,false,true));assert(!reuse_store(4096,0x88e8,4096,0x88e8,true,true,false,false,true));assert(!reuse_store(4096,0x88e8,4096,0x88e8,true,false,true,false,true));assert(!reuse_store(4096,0x88e8,4096,0x88e8,true,false,false,true,true));
 std::istringstream buf("buffer_reuse=1\n");assert(read_config(buf).buffer_reuse);
 assert(!particle_reduce(123,0));assert(!particle_reduce(0,50));assert(particle_sequence(0,0)==1&&particle_sequence(1,1)==2&&particle_sequence(2,2)==3&&particle_sequence(3,3)==4&&particle_sequence(1,3)==0);
 unsigned q25=0,q50=0;for(uintptr_t i=1;i<=4096;++i){q25+=particle_reduce(i,25);q50+=particle_reduce(i,50);}assert(q25>850&&q25<1200&&q50>1800&&q50<2300);
 assert(live8::group(0)==1&&live8::group(2)==2&&live8::group(8)==4);assert(live8::valid(0,1)&&!live8::valid(0,2));assert(live8::valid(1,0x0201)&&!live8::valid(1,0x0208));assert(live8::valid(2,0x0405)&&!live8::valid(2,0));assert(live8::valid(3,0x0901));assert(live8::audit(1)&&!live8::audit(2)&&live8::audit(16));assert(live8::singleton(4,6,0x1403,1)&&!live8::singleton(4,6,0x1403,2));std::istringstream live("live_mask=15\n");assert(read_config(live).live_mask==15);
 assert(live8::rectangle_valid({0,0,100,200}));assert(!live8::rectangle_valid({0,0,-1,200}));assert(live8::boolean4_valid({1,0,1,0}));assert(!live8::boolean4_valid({1,2,1,0}));assert(live8::vector_duplicate(true,{1,2,3,4},{1,2,3,4},{1,2,3,4}));assert(!live8::vector_duplicate(true,{1,2,3,4},{1,2,3,4},{1,2,3,5}));std::istringstream live9("live_mask=255\n");assert(read_config(live9).live_mask==255);
 assert(distant_particle({30,0,0},{30,0,0},{0,0,0},0.5f,0,25));assert(!distant_particle({30,0,0},{30,0,0},{0,0,0},0.5f,0,50));assert(!distant_particle({30,0,0},{30,0,0},{0,0,0},0.5f,1000,25));assert(!distant_particle({50,0,0},{0,0,0},{0,0,0},0.5f,0,25));assert(!distant_particle({30,0,0},{30,0,0},{0,0,0},2,0,25));assert(!distant_particle({30,0,0},{30,0,0},{0,0,0},0.5f,0,0));
 assert(modern_distant({35,0,0},{0,0,0},25));assert(!modern_distant({35,0,0},{0,0,0},50));assert(!modern_distant({35,0,0},{0,0,0},0));assert(client_scale(100,75,true)==75);assert(client_scale(50,75,true)==50);assert(client_scale(0,50,true)==50);assert(client_scale(0,50,false)==0);assert(client_scale(100,75,false)==100);assert(client_scale(100,0,true)==100);assert(array_singleton(4,0,6,1)&&!array_singleton(4,-1,6,1)&&!array_singleton(4,0,6,2));std::istringstream up("surface_scale_corrected_percent=75\n");assert(read_config(up).upscale_percent==75);
 assert(batch_distance_type(4877,false,false));
 assert(batch_distance_type(199456,false,false));
 assert(batch_distance_type(64,false,false));
 assert(!batch_distance_type(319,false,true));
 assert(!batch_distance_type(4877,true,true));
 assert(!batch_distance_type(0,false,false));
 assert(dispatch_passive_fallback(4877,false,false));
 assert(!dispatch_passive_fallback(4877,true,false));
 assert(!dispatch_passive_fallback(4877,false,true));
 assert(!dispatch_passive_fallback(64,false,false));
 assert(!dispatch_passive_fallback(-1,false,false));
 assert(small_passive_actor(4874)&&small_passive_actor(4877)&&!small_passive_actor(4878));
 assert(actor_distance({40,0,0},{0,0,0},{40,0,0},24));assert(!actor_distance({40,0,0},{0,0,0},{0,0,0},24));assert(!actor_distance({25,0,0},{0,0,0},{25,0,0},24));assert(!actor_distance({40,0,0},{0,0,0},{40,0,0},48));
 assert(quad_omit_eligible(4,1,1,0)&&!quad_omit_eligible(0,1,1,0)&&!quad_omit_eligible(5,1,1,0)&&!quad_omit_eligible(4,1,1,1));
 std::istringstream ct12("entity_radius=24\nnative_hook_backend=2\n");auto ct=read_config(ct12);assert(ct.entity_radius==24&&ct.native_hook_backend==2);
 assert(actor_packet_basis({40,0,0},{0,0,0},{10,0,0},{30,0,0},24)==2);
 assert(actor_packet_basis({40,0,0},{5,0,0},{10,0,0},{40,0,0},24)==4);
 assert(actor_packet_basis({40,0,0},{5,0,0},{10,0,0},{35,0,0},24)==1);
 assert(actor_packet_basis({40,0,0},{5,0,0},{10,0,0},{12,0,0},24)==0);
 assert(actor_packet_basis({20,0,0},{5,0,0},{10,0,0},{10,0,0},24)==0);
 assert(native_actor_squared({40,0,0},{0,0,0})==1600);assert(native_actor_far(1600,24));assert(!native_actor_far(1600,48));assert(!native_actor_far(784,24));assert(!native_actor_far(-1,24));assert(!native_actor_far(1600,25));
 assert(native_particle_radius(16)&&native_particle_radius(25)&&!native_particle_radius(8));
 assert(modern_distant({20,0,0},{0,0,0},16));assert(!modern_distant({15,0,0},{0,0,0},16));
 assert(distant_particle({20,0,0},{20,0,0},{0,0,0},0.5f,0,16));
 assert(presentation_transfer(1,0,825,360,1650,720));assert(!presentation_transfer(1,2,825,360,1650,720));assert(!presentation_transfer(1,0,512,512,1650,720));
 std::istringstream small("particle_distance_blocks=16\n");assert(read_config(small).particle_percent==16);
 auto s50=scaled_surface(1650,720,50);assert(s50.width==824&&s50.height==360);
 for(int percent:{75,66,55,50,45}){auto sz=scaled_surface(1650,720,percent);assert(sz.width==((1650*percent/100)&~1)&&sz.height==((720*percent/100)&~1));std::istringstream cfg("render_scale_percent="+std::to_string(percent)+"\n");assert(read_config(cfg).upscale_percent==percent);}
 assert(!scaled_surface(1650,720,44).width&&!scaled_surface(1650,480,45).width);assert(render_scale_setting(100)==0&&render_scale_setting(45)==45&&!Config{}.diagnostics);
 auto s75=scaled_surface(1650,720,75);assert(s75.width==1236&&s75.height==540);assert(scaled_surface(0,0,50).width==0);assert(scaled_surface(1650,720,0).width==0);assert(scaled_surface(320,240,50).width==0);
 std::istringstream obsolete("upscale_percent=50\n");assert(read_config(obsolete).upscale_percent==0);
 using namespace osmium::occlusion;
 Bounds box{{5.0,0.2,0.2},{5.8,0.8,0.8}};Point eye{0.5,0.5,0.5};
 assert(hidden(eye,box,[](int x,int,int){return x==2?Cell::OpaqueFull:Cell::Open;}));
 assert(!hidden(eye,box,[](int,int,int){return Cell::Unknown;}));
 assert(!hidden(eye,box,[](int,int,int){return Cell::Open;}));
 assert(!hidden(eye,box,[](int x,int y,int z){return x==2&&(y!=0||z!=0)?Cell::OpaqueFull:Cell::Open;}));
 assert(!hidden(eye,box,[](int,int,int){return Cell::OpaqueFull;},0));
 unsigned hits=0,exhausted=0,queries=0;
 CellCache cache(2);
 auto query=[&]{++queries;return Cell::OpaqueFull;};
 assert(cache.lookup(1,2,3,4,query,hits,exhausted)==Cell::OpaqueFull);
 assert(cache.lookup(1,2,3,4,query,hits,exhausted)==Cell::OpaqueFull&&hits==1&&queries==1);
 assert(cache.lookup(2,2,3,4,query,hits,exhausted)==Cell::OpaqueFull&&queries==2);
 assert(cache.lookup(1,9,9,9,query,hits,exhausted)==Cell::Unknown&&exhausted==1);
 cache.reset();assert(cache.lookup(1,2,3,4,[&]{return Cell::Open;},hits,exhausted)==Cell::Open);
 OpenCache open;
 open.begin(1,0);
 assert(!open.contains(1,2,3,4));
 open.remember(1,2,3,4,Cell::OpaqueFull);
 assert(!open.contains(1,2,3,4));
 open.remember(1,2,3,4,Cell::Unknown);
 assert(!open.contains(1,2,3,4));
 open.remember(1,2,3,4,Cell::Open);
 assert(open.contains(1,2,3,4)&&!open.contains(2,2,3,4));
 open.begin(1,31999999);assert(open.contains(1,2,3,4));
 open.begin(1,32000000);assert(!open.contains(1,2,3,4));
 open.remember(1,2,3,4,Cell::Open);
 open.begin(2,32000000);assert(!open.contains(1,2,3,4));
 // A wall built over a stale open entry can only result in a conservative
 // visible result; once expired the wall is queried again.
 open.begin(3,64000000);open.remember(3,2,0,0,Cell::Open);
 auto blocked=[&](int x,int y,int z){return open.contains(3,x,y,z)?Cell::Open:(x==2?Cell::OpaqueFull:Cell::Open);};
 assert(!hidden(eye,box,blocked));
 open.begin(3,96000000);assert(hidden(eye,box,blocked));
 // Repeated open-space views should reuse misses without claiming visibility
 // rejection. Do not cache positive wall cells across invocations.
 unsigned cold=0,warm=0;
 open.begin(4,128000000);
 auto first=[&](int x,int y,int z){if(open.contains(4,x,y,z))return Cell::Open;++cold;open.remember(4,x,y,z,Cell::Open);return Cell::Open;};
 assert(!hidden(eye,box,first)&&cold>0);
 auto next=[&](int x,int y,int z){if(open.contains(4,x,y,z))return Cell::Open;++warm;return Cell::Open;};
 assert(!hidden(eye,box,next)&&warm==0);
 Bounds padded{{6,-0.5,-0.5},{7,1.5,1.5}};
 assert(hidden(eye,padded,[](int x,int,int){return x==3?Cell::OpaqueFull:Cell::Open;},48));
 assert(!hidden(eye,padded,[](int x,int y,int z){return x==3&&(y!=0||z!=0)?Cell::OpaqueFull:Cell::Open;},48));
 assert(!hidden(eye,padded,[](int,int,int){return Cell::Unknown;},48));
 std::istringstream occcfg("render_profile=267103\nentity_occlusion=1\n");assert(read_config(occcfg).entity_occlusion&&Config{}.entity_occlusion);
 std::istringstream migrated14("render_profile=267103\nentity_radius=24\nblock_radius=48\nbeacon_culling=1\nentity_occlusion=0\n");
 auto old=read_config(migrated14);guard_experimental_config(old);assert(old.entity_radius==0&&old.block_radius==0&&old.beacon_radius==16&&!old.entity_occlusion);
 std::istringstream newcfg14("render_profile=267104\nentity_view_distance=48\nblock_radius=24\nbeacon_radius=32\nfast_leaves=1\nchunk_mesh=1\n");
 auto unified=read_config(newcfg14);guard_experimental_config(unified);assert(unified.entity_radius==48&&unified.block_radius==48&&unified.beacon_radius==32&&unified.fast_leaves&&!unified.chunk_mesh&&unified.entity_occlusion);
 assert(!beacon_outside({30,64,0},{0.5f,64,0.5f},32)&&beacon_outside({40,64,0},{0.5f,64,0.5f},32));
 std::istringstream oldCave("render_profile=267105\ncave_section_clip=1\ncave_diagnostics=1\nchunk_mesh=1\n");auto recovered=read_config(oldCave);guard_experimental_config(recovered);assert(!recovered.cave_render_occlusion&&!recovered.chunk_mesh);
 std::istringstream newCave("render_profile=267105\ncave_render_occlusion=1\n");assert(read_config(newCave).cave_render_occlusion);
 std::istringstream cfg26("render_profile=267105\nchunk_mesh=1\nhud_performance=1\nfast_leaves=1\n");auto current26=read_config(cfg26);guard_experimental_config(current26);assert(!current26.chunk_mesh&&!current26.hud_performance&&current26.fast_leaves);
 std::array<int,3> adj{};
 unsigned cache_index=0;
 assert(mesh::cache_index({-17,-64,31},{-17,-64,31},cache_index)&&cache_index==0);
 assert(mesh::cache_index({2,-45,50},{-17,-64,31},cache_index)&&cache_index==7999);
 assert(!mesh::cache_index({3,-45,50},{-17,-64,31},cache_index));
 assert(!mesh::cache_index({-18,-64,31},{-17,-64,31},cache_index));
 assert(!mesh::cache_index({2147483647,0,0},{-2147483647,0,0},cache_index));
 assert(mesh::cache_hit(1,2,3,4,5)&&!mesh::cache_hit(1,2,3,5,5));
 assert(!mesh::cache_hit(0,2,3,4,5)&&!mesh::cache_hit(1,0,3,4,5)&&!mesh::cache_hit(1,2,0,4,5));
 assert(mesh::native_adjacent({-17,-64,31},0,1,adj)&&(adj==std::array<int,3>{-17,-65,31}));
 assert(!mesh::native_adjacent({0,0,0},6,1,adj)&&!mesh::native_adjacent({0,0,0},0,2,adj)&&!mesh::native_adjacent({2147483647,0,0},5,1,adj));
 uint64_t bytes=0,records=0;assert(mesh::payload_span(1000,1600,12,bytes,records)&&bytes==600&&records==50);
 assert(!mesh::payload_span(1000,1601,12,bytes,records)&&!mesh::payload_span(1000,900,12,bytes,records)&&!mesh::payload_span(1000,1600,0,bytes,records));
 assert(mesh::valid_index_range({0,6},6)&&mesh::valid_index_range({4,2},6)&&!mesh::valid_index_range({4,3},6)&&!mesh::valid_index_range({-1,1},6));
 assert(mesh::quad_index_pattern({0,1,2,0,2,3})&&mesh::quad_index_pattern({8,9,11,9,10,11}));
 assert(!mesh::quad_index_pattern({0,0,2,0,2,3})&&!mesh::quad_index_pattern({0,1,2,0,2,4})&&!mesh::quad_index_pattern({0,1,2,0,1,2}));
 for(unsigned face=0;face<6;++face){auto a=mesh::directions[face],b=mesh::directions[mesh::tangent_face(face)];assert(a[0]*b[0]+a[1]*b[1]+a[2]*b[2]==0);}
 {
 using namespace osmium::mesh;
 std::array<Corner,4> first={{{0,0,0,0,0},{1,0,0,.25f,0},{1,1,0,.25f,.25f},{0,1,0,0,.25f}}};
 auto second=first;
 for(auto& v:second)v.x+=1;
 Tile t1{},t2{};Rectangle rect{};
 assert(tile_from_quad(first,t1)&&tile_from_quad(second,t2));
 assert(preview_join(t1,t2,rect)==Join::Repeat);
 for(auto& v:second)v.u+=.25f;
 assert(tile_from_quad(second,t2)&&preview_join(t1,t2,rect)==Join::Continuous);
 assert(rect.hi[0]==2&&rect.hi[1]==1&&rect.hi[2]==0);
 assert(preview_join(t2,t1,rect)==Join::Continuous);
 second[0].u=.1f;assert(tile_from_quad(second,t2)&&preview_join(t1,t2,rect)==Join::Seam);
 std::swap(second[1],second[3]);assert(tile_from_quad(second,t2)&&preview_join(t1,t2,rect)==Join::Separate);
 second[0].x=0.5f;assert(!tile_from_quad(second,t2));
 first[1].u=std::numeric_limits<float>::quiet_NaN();assert(!tile_from_quad(first,t1));
 }
 using mesh::Kind;
 for (int x=-20;x<=20;++x)for(int y=-64;y<=64;++y)for(int z=-20;z<=20;++z)
  for(unsigned face=0;face<6;++face){
   auto q=mesh::adjacent({x,y,z},face);
   auto back=mesh::adjacent(q,face^1);
   assert((back==std::array<int,3>{x,y,z}));
   assert(std::abs(q[0]-x)+std::abs(q[1]-y)+std::abs(q[2]-z)==1);
  }
 std::array<uintptr_t,35> slots{};for(unsigned i=0;i<35;++i)slots[i]=16+i*8;
 assert((mesh::source_slots(slots)==std::array<uintptr_t,3>{16,280,288}));
 assert(mesh::face_candidate(63,1,1)&&!mesh::face_candidate(63,1,0)&&!mesh::face_candidate(0,0,1));
 assert(mesh::internal_face(Kind::Leaves,Kind::Leaves,true,true,false));
 using mesh::Support;
 // 3x3x3 test: center's six faces are all adjacent to a leaf;
 // lower shell's upward face is retained if air, terrain, or an unknown block lies underneath.
 for(unsigned face=0;face<6;++face){
  assert(mesh::leaf_face(face,true,Support::Leaf));
  assert(!mesh::leaf_face(face,false,Support::Leaf));
  assert(mesh::leaf_face(face,true,Support::ExteriorOrUnknown)==(face!=1));
  assert(mesh::leaf_face(face,true,Support::VerifiedExterior));
 }
 assert(!mesh::leaf_face(6,true,Support::Leaf));
 assert(mesh::restore_leaf_bottom(63,1,true));
 assert(!mesh::restore_leaf_bottom(62,1,true));
 assert(!mesh::restore_leaf_bottom(63,0,true));
 assert(!mesh::restore_leaf_bottom(63,1,false));
 // A ground top or trunk face against a leaf must remain visible even
 // when the native exclusion mask suppressed it. No forced include bits.
 assert(mesh::restore_solid_face(63,2,Kind::SupportGround,Kind::Leaves,1));
 assert(!mesh::restore_solid_face(61,2,Kind::SupportGround,Kind::Leaves,1));
 assert(!mesh::restore_solid_face(63,0,Kind::SupportGround,Kind::Leaves,1));
 assert(!mesh::restore_solid_face(63,2,Kind::SupportGround,Kind::Other,1));
 assert(!mesh::restore_solid_face(63,1,Kind::SupportGround,Kind::Leaves,0));
 for(unsigned face=0;face<6;++face){
  assert(mesh::restore_solid_face(63,63,Kind::SupportLog,Kind::Leaves,face));
  assert(mesh::restore_solid_face(63,63,Kind::FullOpaque,Kind::Leaves,face)==(face==1));
  assert(!mesh::restore_solid_face(63,63,Kind::Other,Kind::Leaves,face));
 }
 assert(!mesh::restore_solid_face(63,63,Kind::SupportLog,Kind::Leaves,6));
 assert(!mesh::internal_face(Kind::SupportLog,Kind::FullOpaque,false,true,true));
 // 3x3x3 simulation: 54 exterior faces; 108 shared directional faces,
 // all 108 shared directional faces can be removed over known support.
 unsigned discarded=0,outer=0,base=0;
 auto in_cube=[](int x,int y,int z){return x>=0&&x<3&&y>=0&&y<3&&z>=0&&z<3;};
 for(int x=0;x<3;++x)for(int y=0;y<3;++y)for(int z=0;z<3;++z)for(unsigned f=0;f<6;++f){
  const auto& d=mesh::directions[f];
  const bool shared=in_cube(x+d[0],y+d[1],z+d[2]);
  const bool drop=mesh::leaf_face(f,shared,y>0?Support::Leaf:Support::VerifiedExterior);
  if(!shared){assert(!drop);++outer;}
  else if(drop)++discarded;
  else ++base;
  if(x==1&&y==1&&z==1)assert(drop);
 }
 assert(outer==54&&discarded==108&&base==0);
 // Verify the native neighbour mapping explicitly.
 assert((mesh::directions[0]==std::array<int,3>{0,-1,0}));
 assert((mesh::directions[1]==std::array<int,3>{0,1,0}));
 assert((mesh::directions[2]==std::array<int,3>{0,0,-1}));
 assert((mesh::directions[3]==std::array<int,3>{0,0,1}));
 assert((mesh::directions[4]==std::array<int,3>{-1,0,0}));
 assert((mesh::directions[5]==std::array<int,3>{1,0,0}));
 assert(!mesh::internal_face(Kind::Leaves,Kind::Leaves,false,true,true));
 assert(!mesh::internal_face(Kind::Leaves,Kind::Other,false,true,true));
 assert(mesh::internal_face(Kind::FullOpaque,Kind::FullOpaque,false,false,true));
 assert(!mesh::internal_face(Kind::FullOpaque,Kind::Leaves,false,true,true));
 assert(!mesh::internal_face(Kind::FullOpaque,Kind::FullOpaque,true,false,false));
 assert(mesh::proper_cell({19,-45,0},{0,-64,0})&&!mesh::proper_cell({20,-45,0},{0,-64,0}));
 // Host cave connectivity: sealed section vs an open vertical shaft.
 std::array<chunk::Cell,chunk::cells> voxels;voxels.fill(chunk::Cell::OpaqueFull);
 auto portals=chunk::build_portals(voxels);assert(portals.complete&&portals.exits[0]==0);
 for(int y=0;y<16;++y)voxels[(y*16+8)*16+8]=chunk::Cell::Open;
 portals=chunk::build_portals(voxels);assert(portals.complete&&(portals.exits[0]&2)&&(portals.exits[1]&1));
 voxels[0]=chunk::Cell::Unknown;assert(!chunk::build_portals(voxels).complete);
 assert(chunk::section_origin({-32,-64,128})&&!chunk::section_origin({-31,-64,128}));
 assert(chunk::camera_matches_reference({1,80,2},{2,80,2}));
 assert(!chunk::camera_matches_reference({1,80,2},{4,80,2}));
 assert(!chunk::camera_matches_reference({1,9000,2},{1,9000,2}));
 assert(!chunk::camera_matches_reference({1,80,INFINITY},{1,80,2}));
 assert(chunk::fresh_section_camera(9,9,250)&&!chunk::fresh_section_camera(9,9,251));
 assert(!chunk::fresh_section_camera(9,8,0)&&!chunk::fresh_section_camera(9,9,-1));
 assert(chunk::section_below_eye({0,48,0},{0,64,0}));
 assert(!chunk::section_below_eye({0,48,0},{0,63,0}));
 using NC=chunk::NativeConnectivity;
 assert(chunk::native_connectivity(0xffffffffffffULL)==NC::Fallback);
 assert(chunk::native_connectivity(0)==NC::NoCrossings);
 assert(chunk::native_connectivity(0x0102)==NC::Partial);
 assert(chunk::native_connectivity(0x02)==NC::Invalid);
 assert(chunk::native_connectivity(0x1f2f373b3d3eULL)==NC::AllCrossings);
 assert(chunk::native_connectivity(1ULL<<48)==NC::Invalid);
 assert(chunk::native_connectivity(0x80)==NC::Invalid);
 std::array<int,3> native_origin{};
 assert(chunk::section_coordinate_origin({-2,-4,8},native_origin));
 assert((native_origin==std::array<int,3>{-32,-64,128}));
 assert(!chunk::section_coordinate_origin({2147483647,0,0},native_origin));
 std::array<uint8_t,4096> enclosed{};enclosed.fill(1);
 assert(chunk::closed_native_boundary(0,enclosed));
 enclosed[(8<<8)|(8<<4)|8]=0;assert(chunk::closed_native_boundary(1,enclosed));
 enclosed[(8<<8)|(8<<4)]=0;assert(!chunk::closed_native_boundary(2,enclosed));
 enclosed.fill(1);assert(!chunk::closed_native_boundary(4096,enclosed));
 assert(!chunk::closed_shortcut_profitable(64,31,1,100));
 assert(chunk::closed_shortcut_profitable(64,32,40,100));
 assert(!chunk::closed_shortcut_profitable(64,32,90,100));
 assert(chunk::opaque_trial_allowed(32767,0)&&!chunk::opaque_trial_allowed(32768,0)&&chunk::opaque_trial_allowed(32768,1));
 chunk::CaveProof proof{true,true,false,true,false,80,48,true,true};
 assert(chunk::hidden_cave(proof));proof.reachable=true;assert(!chunk::hidden_cave(proof));
 proof.reachable=false;proof.complete_graph=false;assert(!chunk::hidden_cave(proof));
 proof.complete_graph=true;proof.section_max_y=70;assert(!chunk::hidden_cave(proof));
 proof.section_max_y=48;proof.current_epoch=false;assert(!chunk::hidden_cave(proof));
 proof.current_epoch=true;proof.cave_geometry_verified=false;assert(!chunk::hidden_cave(proof));
 proof.cave_geometry_verified=true;proof.normal_camera_verified=false;assert(!chunk::hidden_cave(proof));
 std::array<chunk::Cell,chunk::cells> shaft,solid,cavity;
 shaft.fill(chunk::Cell::OpaqueFull);solid=shaft;cavity=shaft;
 for(int y=0;y<16;++y)shaft[(y*16+8)*16+8]=chunk::Cell::Open;
 cavity[(8*16+8)*16+8]=chunk::Cell::Open;
 auto shaft_portal=chunk::build_portals(shaft),sealed=chunk::build_portals(solid),cave_portal=chunk::build_portals(cavity);
 assert(cave_portal.has_open&&cave_portal.has_opaque&&cave_portal.complete);
 std::vector<chunk::Portals> vertical{cave_portal,sealed,shaft_portal};
 auto reachable=chunk::trace_sections(vertical,1,3,1,2,true);
 assert(reachable.complete&&reachable.visible[2]&&reachable.visible[1]&&!reachable.visible[0]);
 vertical[1]=shaft_portal;reachable=chunk::trace_sections(vertical,1,3,1,2,true);
 assert(reachable.complete&&reachable.visible[0]);
 assert(!chunk::trace_sections(vertical,1,3,1,2,false).complete);
 vertical[1].complete=false;assert(!chunk::trace_sections(vertical,1,3,1,2,true).complete);

 // F1 marker does not claim true HUD state, transitions and menus excluded.
 HudProbe hud_test;hud_test.observe(1000000000,0,1,true,false,50);
 hud_test.observe(1600000000,0,1,true,false,50);assert(hud_test.frames==0);
 hud_test.observe(1620000000,0,1,true,false,50);assert(hud_test.frames==1&&hud_test.ns==20000000&&hud_test.overlay_ns==50);
 hud_test.observe(1700000000,1,1,true,false,50);assert(hud_test.frames==0);
 hud_test.observe(1800000000,1,1,false,false,50);assert(hud_test.frames==0);
 hud_test.observe(2400000000,1,1,true,false,50);assert(hud_test.frames==0);
 hud_test.observe(2420000000,1,1,true,false,50);assert(hud_test.frames==1);
 hud_test.observe(2500000000,1,2,true,false,50);assert(hud_test.frames==0);
 std::array<mesh::Plane,6> planes{{{1,0,0,2},{-1,0,0,2},{0,1,0,2},{0,-1,0,2},{0,0,1,2},{0,0,-1,2}}};
 assert(mesh::outside_frustum({3,0,0},{4,1,1},planes));
 assert(!mesh::outside_frustum({1,0,0},{3,1,1},planes));
 planes[0]={0,0,0,0};assert(!mesh::outside_frustum({3,0,0},{4,1,1},planes));
 auto packed=pack_surface({1650,720},{824,360});
 assert(native_size(packed).width==1650&&physical_size(packed).height==360);
 assert(pack_surface({1650,720},{1650,720})==0);
 auto full=scale_rect({0,0,1650,720},{1650,720},{824,360});
 assert(full.w==824&&full.h==360);
 auto right=scale_rect({825,360,825,360},{1650,720},{824,360});
 assert(right.x==412&&right.y==180&&right.w==412&&right.h==180);
 assert(!rect_inside({0,0,1651,720},{1650,720}));
 assert(!rect_inside({-1,0,1,1},{1650,720}));
 std::istringstream old_surface("surface_scale_percent=50\n");assert(read_config(old_surface).upscale_percent==0);
 assert(beacon_outside({17,64,0},{0.5f,64,0.5f}));assert(!beacon_outside({16,64,0},{0.5f,64,0.5f}));assert(!beacon_outside({0,255,0},{0.5f,0,0.5f}));assert(!beacon_outside({17,64,0},{NAN,0,0}));
 std::istringstream bcfg("beacon_culling=1\n");assert(read_config(bcfg).beacon_culling);
 assert(distance_test_actor(64)&&distance_test_actor(199456)&&!distance_test_actor(319));
 std::array<uint32_t,32> dh{};dh[0]=0x20534444;dh[1]=124;dh[2]=0xa1007;dh[3]=dh[4]=32;dh[5]=512;dh[7]=6;dh[19]=32;dh[20]=4;dh[21]=0x31545844;dh[27]=0x401008;
 assert(dds_mip_plan(dh,824).top_bytes==512);assert(!dds_mip_plan(dh,823).top_bytes);dh[28]=512;assert(!dds_mip_plan(dh,824).top_bytes);
 assert(world_packet_basis({30,64,0},{0,64,0},{0,60,0},{30,4,0})==2);
 assert(world_packet_basis({30,64,0},{0,64,0},{0,60,0},{99,99,99})==0);
 assert(exact_distance_limit(30*30,24));assert(!exact_distance_limit(24*24,24));assert(exact_distance_limit(25*25,24));assert(!exact_distance_limit(30*30,48));assert(!exact_distance_limit(NAN,24));
 std::array<uint8_t,28> tex{};tex[0]='T';tex[1]='E';tex[2]='X';tex[4]=67;tex[8]=tex[10]=32;tex[12]=tex[14]=1;tex[16]=6;tex[20]=1;
 assert(native_tex_plan(tex,28,5460).top_bytes==4096);assert(!native_tex_plan(tex,28,5459).top_bytes);tex[17]=1;assert(!native_tex_plan(tex,28,5460).top_bytes);tex[17]=0;tex[16]=1;assert(!native_tex_plan(tex,28,5460).top_bytes);
 std::array<uint8_t,28> partial{};partial[0]='T';partial[1]='E';partial[2]='X';partial[4]=67;partial[8]=64;partial[10]=32;partial[12]=partial[14]=1;partial[16]=2;partial[20]=1;
 TexReject why=TexReject::Header;auto mp=native_tex_plan(partial,28,10240,&why);
 assert(mp.dimension==64&&mp.height==32&&mp.top_bytes==8192&&mp.levels==2&&why==TexReject::None);
 assert(!native_tex_plan(partial,28,10239,&why).top_bytes&&why==TexReject::Payload);
 partial[16]=1;assert(!native_tex_plan(partial,28,8192,&why).top_bytes&&why==TexReject::SingleMip);
 partial[16]=9;assert(!native_tex_plan(partial,28,10240,&why).top_bytes&&why==TexReject::Levels);
 partial[16]=2;partial[12]=0;assert(native_tex_plan(partial,28,10240).top_bytes==8192);partial[12]=2;assert(!native_tex_plan(partial,28,10240).top_bytes);
 assert(distance_mob_category(2)&&distance_mob_category(6)&&!distance_mob_category(0)&&!distance_mob_category(1));
 std::array<uint8_t,32*32*4> pixels{};std::array<uint8_t,16*16*4> half{};
 pixels[0]=12;pixels[3]=255;pixels[8]=34;pixels[11]=128;
 assert(rgba_half(pixels,32,32,half)&&half[0]==12&&half[3]==255&&half[4]==34&&half[7]==128);
 assert(!rgba_half(pixels,31,32,half));assert(!rgba_half(pixels,32,32,std::span<uint8_t>(pixels.data(),half.size())));
 assert(bounded_actor_squared({29,63,-1,31,65,1},{30,64,0},{0,64,0})==28.5*28.5);
 assert(bounded_actor_squared({23,63,-1,25,65,1},{24,64,0},{0,64,0})==22.5*22.5);
 assert(bounded_actor_squared({30,0,0,29,1,1},{30,0,0},{0,0,0})<0);
 assert(bounded_actor_squared({NAN,0,0,31,1,1},{30,0,0},{0,0,0})<0);
 assert(same_rect({1,2,3,4},{1,2,3,4})&&!same_rect({1,2,3,4},{1,2,3,5}));
 assert(owned_inline(0x1000,0x1010)&&!owned_inline(0x1000,0x1020)&&!owned_inline(0,16));
 std::array<uint8_t,28> owned{};owned[0]='T';owned[1]='E';owned[2]='X';owned[4]=67;owned[8]=owned[10]=32;owned[14]=1;owned[16]=1;owned[20]=1;
 assert(owned_half_plan(owned,4096).half_bytes==1024);assert(!owned_half_plan(owned,4095).half_bytes);
 owned[16]=2;assert(!owned_half_plan(owned,4096).half_bytes);owned[16]=1;
 put_le16(owned,8,16);put_le16(owned,10,16);assert(le16(owned,8)==16&&le16(owned,10)==16);
 pixels.fill(10);assert(rgba_half_replicated(pixels,32,32,half)&&half[0]==10);pixels[4]=11;assert(!rgba_half_replicated(pixels,32,32,half));
 // Reference camera must agree with the native render packet when its
 // context identity is unavailable. Preserve inconsistent coordinates.
 assert(world_packet_basis({30,64,0},{0,64,0},{0,60,0},{30,0,0})==1);
 assert(world_packet_basis({30,64,0},{0,64,0},{0,60,0},{0,0,0})==0);
 assert(bounded_actor_squared({29,63,-1,31,65,1},{30,64,0},{0,64,0})>24*24);
 assert(!exact_distance_limit(bounded_actor_squared({23,63,-1,25,65,1},{24,64,0},{0,64,0}),24));
 // A render worker can use a distinct camera object; corroborate the
 // world snapshot by actor-relative packet, never by target-only or zero basis.
 assert(actor_camera_evidence({35,64,0},{35,0,0},{0,0,0},{0,64,0},{0,60,0})==2);
 assert(actor_camera_evidence({35,64,0},{35,64,0},{0,64,0},{0,64,0},{0,60,0})==1);
 assert(actor_camera_evidence({35,64,0},{35,64,0},{0,0,0},{0,64,0},{0,60,0})==0);
 assert(actor_camera_evidence({35,64,0},{35,4,0},{0,0,0},{0,64,0},{0,60,0})==0);
 assert(actor_camera_evidence({35,64,0},{35,0,0},{NAN,0,0},{0,64,0},{0,60,0})==0);
 // Replay actual Alpha 4 diagnostic eyes from the device: identical
 // world and live camera must remain valid with zero packet translation.
 assert(direct_world_eye_matches({315.316f,2.56109f,501.594f},{315.316f,2.56109f,501.594f}));
 assert(direct_world_eye_matches({364.942f,13.1606f,465.407f},{364.942f,13.1606f,465.407f}));
 assert(direct_world_eye_matches({316.75f,16.4931f,482.753f},{316.75f,16.4931f,482.753f}));
 assert(!direct_world_eye_matches({0,0,0},{315.316f,2.56109f,501.594f}));
 assert(!direct_world_eye_matches({NAN,0,0},{0,0,0}));
 assert(!direct_world_eye_matches({1,0,0},{0,0,0}));
 assert(camera_sample_fresh(7,7,0)&&camera_sample_fresh(7,7,200));
 assert(!camera_sample_fresh(7,7,201)&&!camera_sample_fresh(8,7,0)&&!camera_sample_fresh(7,7,-1));
 assert(independent_camera_basis(1)&&independent_camera_basis(4)&&independent_camera_basis(5)&&!independent_camera_basis(2)&&!independent_camera_basis(0));
 assert(selector_view_pair({1,2,3},{1.1f,2,3},2,2,2,0,98));
 assert(!selector_view_pair({1,2,3},{1,2,3},2,2,1,0,1));
 assert(!selector_view_pair({1,2,3},{1,2,3},2,2,2,0,101));
 assert(!selector_view_pair({1,2,3},{3,2,3},2,2,2,0,1));
 assert(!selector_view_pair({NAN,2,3},{1,2,3},2,2,2,0,1));
 Config defaults;assert(texture_value(0x84FE,8,defaults)==8);assert(texture_value(0x2801,0x2703,defaults)==0x2703);
}
