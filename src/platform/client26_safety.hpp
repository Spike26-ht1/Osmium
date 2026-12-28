#pragma once
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace osmium::client26 {
// Bounded, process-lifetime registry. Failed attempts are quarantined: a
// backend may have modified the target even when reporting failure.
enum class HookState : unsigned { empty, pending, installed, failed };
enum class Reservation : unsigned { accepted, invalid, duplicate, full };
template<std::size_t Capacity=128> class HookRegistry {
 struct Entry { std::uintptr_t target=0; HookState state=HookState::empty; };
 std::array<Entry,Capacity> entries_{};
 mutable std::mutex mutex_;
public:
 Reservation reserve(std::uintptr_t target) {
  if(!target) return Reservation::invalid;
  std::lock_guard<std::mutex> lock(mutex_);
  for(const auto& e: entries_) if(e.target==target) return Reservation::duplicate;
  for(auto& e: entries_) if(e.state==HookState::empty) {
   e={target,HookState::pending}; return Reservation::accepted;
  }
  return Reservation::full;
 }
 bool finish(std::uintptr_t target,bool installed) {
  if(!target) return false;
  std::lock_guard<std::mutex> lock(mutex_);
  for(auto& e:entries_) if(e.target==target&&e.state==HookState::pending) {
   e.state=installed?HookState::installed:HookState::failed; return true;
  }
  return false;
 }
 HookState state(std::uintptr_t target) const {
  if(!target) return HookState::empty;
  std::lock_guard<std::mutex> lock(mutex_);
  for(const auto& e:entries_) if(e.target==target) return e.state;
  return HookState::empty;
 }
};
// This is a shadow of requested GL state, NOT authoritative driver state.
// No glGetError calls (would consume the application's errors). Context
// changes and deletions invalidate the prediction instead of assuming 0.
class FramebufferShadow {
 std::uint32_t draw_=0,read_=0;
 bool draw_known_=false,read_known_=false;
public:
 enum class Target { both, draw, read, invalid };
 enum class Comparison { unknown, match, mismatch };
 void invalidate() noexcept { draw_known_=read_known_=false; }
 void bind(Target target,std::uint32_t id) noexcept {
  if(target==Target::both||target==Target::draw){draw_=id;draw_known_=true;}
  if(target==Target::both||target==Target::read){read_=id;read_known_=true;}
 }
 // Deliberately do not dereference an application-owned array of IDs.
 void deletion(int count) noexcept { if(count>0) invalidate(); }
 Comparison compare_draw(std::uint32_t observed) noexcept {
  if(!draw_known_) return Comparison::unknown;
  if(draw_==observed) return Comparison::match;
  invalidate(); return Comparison::mismatch;
 }
 bool draw_known() const noexcept {return draw_known_;}
 bool read_known() const noexcept {return read_known_;}
};
// Toggle generations prevent stale TLS predictions after diagnostics are
// disabled/re-enabled between calls on different rendering threads.
class DiagnosticEpoch {
 std::atomic<std::uint64_t> value_{0};
public:
 void set(bool enabled) noexcept {
  auto old=value_.load(std::memory_order_relaxed);
  while(bool(old&1u)!=enabled &&
        !value_.compare_exchange_weak(old,old+1,std::memory_order_release,std::memory_order_relaxed)){}
 }
 std::uint64_t token() const noexcept {return value_.load(std::memory_order_acquire);}
};
constexpr std::uint64_t requested_area(int width,int height) noexcept {
 return width>0&&height>0?std::uint64_t(width)*std::uint64_t(height):0;
}
constexpr bool valid_upload_rect(int level,int width,int height) noexcept {
 return level>=0&&width>0&&height>0;
}
// Driver-confirmed state, valid only between observed mutations. The caller
// must additionally enforce context identity, opt-in, and quarantine.
class VerifiedFbo {
 std::uint32_t id_=0;
 unsigned budget_=0;
public:
 static constexpr unsigned max_hits=15;
 void invalidate() noexcept { budget_=0; }
 void confirm(std::uint32_t id) noexcept {id_=id;budget_=max_hits;}
 bool take(std::uint32_t& id) noexcept {
  if(!budget_)return false;
  --budget_;id=id_;return true;
 }
};
} // namespace osmium::client26
