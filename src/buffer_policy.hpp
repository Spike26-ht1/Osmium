#pragma once
#include <cstdint>
namespace osmium {
// Only full CPU uploads to existing, mutable, unmapped dynamic vertex stores.
// Null-data orphaning and all other targets are forwarded unchanged.
constexpr bool reuse_candidate(unsigned target,long long size,bool data,unsigned usage){
 return target==0x8892u&&data&&size>=4096&&size<=65536&&(usage==0x88e0u||usage==0x88e8u);
}
constexpr bool reuse_store(long long requested,unsigned usage,long long actual,unsigned current,bool bound,bool mapped,bool immutable,bool feedback,bool access_clean){
 return bound&&requested==actual&&usage==current&&!mapped&&!immutable&&!feedback&&access_clean;
}
}
