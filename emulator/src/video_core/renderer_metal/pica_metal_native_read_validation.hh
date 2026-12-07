// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <iterator>
#include <stdexcept>
#include "video_core/renderer_metal/pica_metal_native_dependency_proof.h"

namespace Cara {

struct NativeReadValidationResult {
    bool reused=false;
    std::size_t segments=0, roots=0;
};

// Call-local checked traversal, never an unchecked authority query. GetProof
// must be the nonvirtual self-bound native getter; Visit must perform every
// original Covers and append only to the caller's private result. Only a
// successful complete preflight permits Status reuse. All unknown input goes
// through Visit(it,true) for the ENTIRE range, not a partially reused prefix.
// Native seals prove final concrete writers with an immutable Status graph.
template<class Writer,class Iterator,class GetWriter,class GetProof,class IsFailed,class Visit>
NativeReadValidationResult VisitCheckedNativeRead(
    Iterator first,Iterator last,bool request_reuse,GetWriter get_writer,GetProof get_proof,
    IsFailed failed,Visit visit) {
    NativeReadValidationResult result;
    std::array<const Writer*,32> roots{};
    std::size_t used=0;
    bool reuse=false;
    if (request_reuse) {
        // This is an additional O(n) map walk; preflight is another O(n*r),
        // r<=32. Cursor access stays O(1), never repeated std::advance(index).
        result.segments=static_cast<std::size_t>(std::distance(first,last));
        auto cursor=first;
        reuse=CollectNativePublishRoots<Writer>(result.segments,roots,used,
            [&](std::size_t) {
                const auto* writer=get_writer(cursor);
                ++cursor;
                return writer;
            },get_proof);
        // Equal or greater polling cannot justify the extra proof traversal.
        reuse=reuse && result.segments>2*used;
    }
    if (!reuse) {
        for (auto it=first;it!=last;++it) visit(it,true);
        return result;
    }
    // Pending is NOT cached. Two complete root checks bracket every original
    // extent Covers check and vector append. No result can escape on failure.
    for (std::size_t i=0;i<used;++i)
        if (failed(roots[i])) throw std::runtime_error("Guest read depends on an invalid Metal write");
    for (auto it=first;it!=last;++it) visit(it,false);
    for (std::size_t i=0;i<used;++i)
        if (failed(roots[i])) throw std::runtime_error("Guest read depends on an invalid Metal write");
    result.reused=true;
    result.roots=used;
    return result;
}
} // namespace Cara
