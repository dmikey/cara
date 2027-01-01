// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <unordered_map>
#include <algorithm>
namespace Cara::Motion {
// Diagnostic only. A matching draw is a hypothesis, never a motion vector.
// Keep local fingerprints in memory. Emit aggregate counts, no guest payload.
inline bool measureDraws() {
    static const bool active=[] {
        const char* s=std::getenv("CARA_MOTION_AUDIT");
        return s && s[0]=='1' && s[1]==0;
    }();
    return active;
}
inline uint64_t fingerprint(const void* bytes,size_t size,uint64_t h=14695981039346656037ULL) {
    h=(h^size)*1099511628211ULL;
    if (!size || !bytes) return h;
    const auto* p=static_cast<const unsigned char*>(bytes);
    const size_t span=std::min<size_t>(32,size);
    for(size_t offset:{size_t(0),(size-span)/2,size-span})
        for(size_t i=0;i<span;i++) h=(h^p[offset+i])*1099511628211ULL;
    return h;
}
struct Audit {
    struct Sample { uint64_t uniforms; bool valid; bool duplicate; };
    std::unordered_map<uint64_t,Sample> previous, current;
    struct Counts {
        unsigned draws=0,withDepth=0,overlayLike=0,ambiguous=0,matches=0,
                 uniformsChanged=0,uniformsKnown=0,directLCD=0,overflow=0;
    } counts;
    uint32_t targets[4096]{};
    unsigned used=0, frames=0;
    void record(uint32_t target,bool depth,bool blend,uint64_t key,bool valid,uint64_t uniforms) {
        ++counts.draws;
        counts.withDepth+=depth;
        counts.overlayLike+=!depth && blend;
        if (used==4096) {++counts.overflow;return;}
        targets[used++]=target;
        auto [it,added]=current.emplace(key,Sample{uniforms,valid,false});
        if(!added)it->second.duplicate=true;
    }
    void finish(uint32_t upper,uint32_t lower) {
        for(unsigned i=0;i<used;i++)
            counts.directLCD+=targets[i] && (targets[i]==upper || targets[i]==lower);
        used=0;
        for(const auto& [k,v]:current) {
            const auto it=previous.find(k);
            if(v.duplicate || (it!=previous.end() && it->second.duplicate)) {
                ++counts.ambiguous;
                continue;
            }
            if(it==previous.end())continue;
            ++counts.matches;
            if(v.valid && it->second.valid) {
                ++counts.uniformsKnown;
                counts.uniformsChanged+=v.uniforms!=it->second.uniforms;
            }
        }
        previous.swap(current);current.clear();
        if(++frames==120) {
            fprintf(stderr,"CaraMotion audit draws=%u depth=%u overlayLike=%u directLCD=%u "
                "ambiguities=%u uniquePairs=%u knownVS=%u changedVS=%u overflow=%u\n",
                counts.draws,counts.withDepth,counts.overlayLike,counts.directLCD,counts.ambiguous,
                counts.matches,counts.uniformsKnown,counts.uniformsChanged,counts.overflow);
            frames=0;counts={};
        }
    }
};
inline Audit& audit() { static thread_local Audit instance; return instance; }
}
