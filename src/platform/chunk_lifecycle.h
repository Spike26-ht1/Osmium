#pragma once
#include "visibility_graph.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <limits>
namespace osmium::visibility {
// Mod-owned lifecycle of copied snapshots, not native geometry publication.
// World generation includes dimension transitions from the camera provider.
using Ticket=uint64_t;
struct BuildKey {Pos section{};uint64_t world=0;Ticket ticket=0;};
struct LifecycleStats {uint64_t starts=0,cancelled=0,queued=0,coalesced=0,completed=0,rejected=0,overflow=0,reused=0,expired=0;};
template<size_t Capacity>class Lifecycle {
public:
    enum class State:uint8_t{Free,Building,Queued,Processing,Ready};
    struct Slot {
        BuildKey key{};State state=State::Free;uint64_t at=0;
        CaveSection snapshot{};Section section{};
    };
    struct Work{BuildKey key;CaveSection snapshot;};
    std::array<Slot,Capacity> slots{};
    LifecycleStats stats{};
    uint64_t world=0,sequence=0,revision=0;
    void clear(uint64_t next=0){
        for(auto& x:slots){if(x.state==State::Queued||x.state==State::Processing||x.state==State::Building)++stats.cancelled;x.state=State::Free;}
        world=next;++revision;
    }
    bool sync(uint64_t g){
        if(!g||g<world)return false;
        if(g!=world)clear(g);
        return true;
    }
    void expire(uint64_t now,uint64_t ttl){
        for(auto& x:slots)if(x.state!=State::Free&&now>=x.at&&now-x.at>ttl){
            x.state=State::Free;++stats.expired;++revision;
        }
    }
    Ticket begin(Pos key,uint64_t g,bool sample,uint64_t now){
        if(!sync(g))return 0;
        Slot* free=nullptr;
        for(auto& x:slots){
            if(x.state!=State::Free&&x.key.section==key){
                if(x.state==State::Queued)++stats.coalesced;
                if(x.state!=State::Ready)++stats.cancelled;
                x.state=State::Free;++revision;
                if(!sample)return 0;
                free=&x;break;
            }
            if(!free&&x.state==State::Free)free=&x;
        }
        if(!sample)return 0;
        if(!free){++stats.overflow;return 0;}
        if(free->key.ticket)++stats.reused;
        if(sequence==std::numeric_limits<Ticket>::max()){++stats.overflow;return 0;}
        free->key={key,g,++sequence};free->state=State::Building;free->at=now;
        ++stats.starts;++revision;return sequence;
    }
    Slot* find(Ticket ticket,uint64_t g){
        if(!ticket||g!=world)return nullptr;
        for(auto& x:slots)if(x.state!=State::Free&&x.key.ticket==ticket&&x.key.world==g)return &x;
        return nullptr;
    }
    bool enqueue(Ticket ticket,const CaveSection& s,uint64_t g,uint64_t now){
        auto* x=find(ticket,g);
        if(!x||x->state!=State::Building||!s.started||x->key.section!=s.anchor){++stats.rejected;return false;}
        for(auto c:s.cells)if(c!=Occupancy::Open&&c!=Occupancy::Solid){x->state=State::Free;++stats.rejected;++revision;return false;}
        x->snapshot=s;x->state=State::Queued;x->at=now;++stats.queued;++revision;return true;
    }
    void abandon(Ticket ticket,uint64_t g){
        auto* x=find(ticket,g);if(x&&x->state==State::Building){x->state=State::Free;++stats.cancelled;++revision;}
    }
    std::optional<Work> take(Pos near,uint64_t now){
        Slot* best=nullptr;int64_t distance=std::numeric_limits<int64_t>::max();
        for(auto& x:slots)if(x.state==State::Queued){
            auto p=x.key.section;auto d=[](int32_t a,int32_t b){int64_t x=int64_t(a)-b;return x<0?-x:x;};
            int64_t n=d(p.x,near.x)+d(p.y,near.y)+d(p.z,near.z);
            if(!best||n<distance||(n==distance&&x.key.ticket<best->key.ticket)){best=&x;distance=n;}
        }
        if(!best)return {};
        best->state=State::Processing;best->at=now;++revision;return Work{best->key,best->snapshot};
    }
    bool complete(const BuildKey& k,Section&& s,uint64_t now){
        auto* x=find(k.ticket,k.world);
        if(!x||x->state!=State::Processing||x->key.section!=k.section||s.key!=k.section||!s.complete){++stats.rejected;return false;}
        x->section=std::move(s);x->state=State::Ready;x->at=now;++stats.completed;++revision;return true;
    }
    size_t count(State state)const{size_t n=0;for(auto& x:slots)n+=x.state==state;return n;}
};
}
