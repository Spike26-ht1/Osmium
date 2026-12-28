#pragma once
#include <cstdint>
namespace osmium {
// An F1 release marks a comparison interval; this is not proof of HUD
// visibility. Exclude menu/unknown-route and transition frames.
struct HudProbe {
 uint64_t frames=0,ns=0,overlay_ns=0,phase=0,config=0;
 int64_t previous=0,ready=0;
 void observe(int64_t now,uint64_t f1,uint64_t settings,bool world,bool pause,uint64_t own_ns){
  if(f1!=phase||settings!=config||!previous||now<=previous||now-previous>1000000000LL){
   frames=ns=overlay_ns=0;phase=f1;config=settings;previous=now;ready=now+500000000LL;return;
  }
  const auto prior=previous;const auto dt=now-prior;previous=now;
  if(!world||pause){ready=now+500000000LL;return;}
  if(prior<ready)return;
  ++frames;ns+=static_cast<uint64_t>(dt);overlay_ns+=own_ns;
 }
};
}
