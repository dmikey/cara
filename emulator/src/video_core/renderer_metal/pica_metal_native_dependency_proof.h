// SPDX-License-Identifier: GPL-2.0-or-later
// Nonvirtual native Publish provenance, not GPU-read deferral.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <string_view>
namespace Cara {
inline bool NativePublishLedgerEnabled() {
    static const bool enabled=[] {const auto* v=std::getenv("CARA_METAL_NATIVE_PUBLISH_LEDGER");
        return v && std::string_view(v)=="1";}();
    return enabled;
}
struct NativeDependencySummary {
    std::shared_ptr<const std::uint8_t> queue;
    std::uint64_t last_serial=0;
    bool valid=false;
};
struct NativePublicationProof {
    std::shared_ptr<const std::uint8_t> queue;
    std::uint64_t serial=0;
    const void* command=nullptr;
    const void* self=nullptr;
    const void* receipt=nullptr; // Exact queue-slot validation identity.
    const void* predecessors=nullptr; // Actual immutable writer Status graph.
    const void* validation=nullptr;
};
inline bool NativeSummaryFits(const NativeDependencySummary& s,
    const std::shared_ptr<const std::uint8_t>& queue,std::uint64_t serial,bool strictly_earlier) {
    return s.valid && ((!s.queue && !s.last_serial) ||
        (s.queue==queue && (strictly_earlier?s.last_serial<serial:s.last_serial<=serial)));
}
// GetProof must be a nonvirtual base operation; it must never call unknown code.
// Every root is examined before choosing reuse. Any generic or overflow means
// the ENTIRE original validation loop, not partial reuse around callbacks.
template<class Writer,class GetWriter,class GetProof,std::size_t Capacity=32>
bool CollectNativePublishRoots(std::size_t count,
    std::array<const Writer*,Capacity>& unique,std::size_t& used,GetWriter writer_at,GetProof get_proof) {
    used=0;std::shared_ptr<const std::uint8_t> queue;
    std::array<const NativePublicationProof*,Capacity> graphs{};
    for(std::size_t i=0;i<count;++i) {
        const auto* writer=writer_at(i);
        if(!writer)return false;
        const auto* proof=get_proof(writer);
        if(!proof||proof->self!=writer||!proof->queue||!proof->serial||!proof->command)return false;
        if(queue && queue!=proof->queue)return false;queue=proof->queue;
        bool seen=false;
        for(std::size_t j=0;j<used;++j) {
            const auto* other=graphs[j];
            seen|=proof->serial==other->serial && proof->command==other->command &&
                proof->predecessors==other->predecessors && proof->validation==other->validation;
        }
        if(!seen) {
            if(used==Capacity)return false;
            graphs[used]=proof;unique[used++]=writer;
        }
    }
    return used!=0;
}
} // namespace Cara
