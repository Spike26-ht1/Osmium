#pragma once
#include <cstdint>
namespace osmium::live {
struct AuditCadence {
    uint32_t sinceChange=0,sinceFrame=0;
    void changed() noexcept { sinceChange=0; }
    bool duplicate(bool balanced) noexcept {
        const auto strict=sinceChange++;
        const auto frame=sinceFrame++;
        return ((balanced?frame:strict)&63u)==0;
    }
};
}
