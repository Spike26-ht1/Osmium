#include "platform/client26_safety.hpp"
#include <cassert>
#include <thread>
#include <atomic>
using namespace osmium::client26;
int main(){
 DiagnosticEpoch epoch; assert(epoch.token()==0);
 epoch.set(true);assert(epoch.token()==1);epoch.set(true);assert(epoch.token()==1);
 epoch.set(false);assert(epoch.token()==2);epoch.set(true);assert(epoch.token()==3);
 assert(requested_area(1024,512)==524288);
 assert(requested_area(-1,100)==0&&requested_area(0,100)==0);
 assert(requested_area(2147483647,2147483647)==4611686014132420609ULL);
 assert(valid_upload_rect(0,16,16)&&!valid_upload_rect(-1,16,16));
 VerifiedFbo verified;std::uint32_t fbo=99;
 assert(!verified.take(fbo)&&fbo==99);
 verified.confirm(17);
 for(unsigned i=0;i<VerifiedFbo::max_hits;++i)assert(verified.take(fbo)&&fbo==17);
 assert(!verified.take(fbo));
 verified.confirm(0);assert(verified.take(fbo)&&fbo==0);
 verified.invalidate();assert(!verified.take(fbo));
 HookRegistry<2> r;
 assert(r.reserve(0)==Reservation::invalid);
 assert(r.reserve(1)==Reservation::accepted);
 assert(r.reserve(1)==Reservation::duplicate);
 assert(r.finish(1,false)); assert(r.state(1)==HookState::failed);
 assert(r.reserve(1)==Reservation::duplicate);
 assert(r.reserve(2)==Reservation::accepted);
 assert(r.finish(2,true)); assert(!r.finish(2,false));
 assert(r.state(2)==HookState::installed);
 assert(r.reserve(3)==Reservation::full);
 HookRegistry<> concurrent; std::atomic<int> winners{0};
 auto worker=[&]{if(concurrent.reserve(42)==Reservation::accepted) ++winners;};
 std::thread a(worker),b(worker);a.join();b.join();assert(winners==1);
 FramebufferShadow f; using T=FramebufferShadow::Target;using C=FramebufferShadow::Comparison;
 assert(f.compare_draw(0)==C::unknown);
 f.bind(T::both,7);assert(f.draw_known()&&f.read_known());assert(f.compare_draw(7)==C::match);
 f.bind(T::read,9);assert(f.compare_draw(7)==C::match);
 f.bind(T::draw,0);assert(f.compare_draw(0)==C::match);
 f.bind(T::invalid,3);assert(f.compare_draw(0)==C::match);
 assert(f.compare_draw(5)==C::mismatch);assert(!f.draw_known()&&!f.read_known());
 f.bind(T::both,8);f.deletion(0);assert(f.compare_draw(8)==C::match);
 f.deletion(1);assert(f.compare_draw(0)==C::unknown);
 f.bind(T::draw,9);f.invalidate();assert(f.compare_draw(9)==C::unknown);
}
