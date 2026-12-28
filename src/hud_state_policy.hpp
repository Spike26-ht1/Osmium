#pragma once
#include <array>
#include <cstdint>
namespace osmium {
// Only skip repeated identical state writes after real driver confirmation.
// Audit after at most seven cached writes; state invalidation discards proof.
template<class T> struct HudRepeatedValue {
 enum class Action{Forward,Confirm,Skip,Audit};
 T value{};bool known=false,confirmed=false;unsigned repeats=0;
 void clear() noexcept {known=confirmed=false;repeats=0;}
 Action action(const T& v) noexcept {
  if(!known||v!=value){value=v;known=true;confirmed=false;repeats=0;return Action::Forward;}
  if(!confirmed){if(++repeats<2)return Action::Forward;return Action::Confirm;}
  return (++repeats%8==0)?Action::Audit:Action::Skip;
 }
 void confirm(bool match) noexcept {confirmed=match;if(!match)clear();}
};
// Core, non-indexed GLES states only. Blend/scissor can also be changed
// through indexed extensions; deliberately not cached.
constexpr int hud_cap_slot(uint32_t cap) noexcept {
 switch(cap){
 case 0x0b44:return 0; // CULL_FACE
 case 0x0b71:return 1; // DEPTH_TEST
 case 0x0b90:return 2; // STENCIL_TEST
 case 0x0bd0:return 3; // DITHER
 case 0x8037:return 4; // POLYGON_OFFSET_FILL
 case 0x809e:return 5; // SAMPLE_ALPHA_TO_COVERAGE
 case 0x80a0:return 6; // SAMPLE_COVERAGE
 default:return -1;
 }
}
struct HudStatePolicy {
 enum class Action{Forward,Confirm,Skip,Audit};
 struct Entry{bool known=false,on=false,confirmed=false;unsigned repeats=0;};
 std::array<Entry,7> states{};
 void clear() noexcept {states={};}
 void invalidate(unsigned slot) noexcept {states[slot]={};}
 Action action(unsigned slot,bool on) noexcept {
  auto& e=states[slot];
  if(!e.known||e.on!=on){e={true,on,false,0};return Action::Forward;}
  if(!e.confirmed){if(++e.repeats<2)return Action::Forward;return Action::Confirm;}
  return (++e.repeats%8==0)?Action::Audit:Action::Skip;
 }
 void confirm(unsigned slot,bool match) noexcept {states[slot].confirmed=match;if(!match)states[slot]={};}
};
}
