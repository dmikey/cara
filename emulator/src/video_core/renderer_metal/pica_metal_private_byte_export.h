// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
#include <cstring>
#include <functional>
#include <span>
#include "common/common_types.h"
#if !__has_feature(objc_arc)
#error Private byte exporters require ARC lifetime retention
#endif
namespace Cara {
// A fresh, dense GPU-authored backing. This closed exporter never invokes RAM,
// cache callbacks, arbitrary code, or a permanent CPU mirror. The standard
// MetalSurfaceWriter must validate all producer/predecessor/receipt work first.
using PrivateByteExport = std::function<bool(id<MTLCommandQueue>, id<MTLResource>, u64,
                                             PAddr, PAddr, std::span<u8>)>;
inline PrivateByteExport MakePrivateByteExport(id<MTLBuffer> buffer,
    id<MTLCommandBuffer> producer, u64 generation, PAddr begin, PAddr end) {
    constexpr u64 limit = 16u * 1024u * 1024u;
    if (!buffer || !producer || !producer.commandQueue || !producer.retainedReferences ||
        producer.status != MTLCommandBufferStatusNotEnqueued || !generation ||
        begin >= end || u64(end)-begin > limit || (u64(end)-begin)%4 ||
        buffer.device != producer.commandQueue.device || buffer.heap ||
        buffer.storageMode != MTLStorageModePrivate ||
        buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
        buffer.length < u64(end)-begin)
        return {};
    return [buffer, producer, generation, begin, end](id<MTLCommandQueue> queue,
        id<MTLResource> resource, u64 expected, PAddr first, PAddr last,
        std::span<u8> output) {
        if (!queue || queue != producer.commandQueue || resource != buffer ||
            expected != generation || first < begin || first >= last || last > end ||
            output.size() != u64(last)-first ||
            producer.status != MTLCommandBufferStatusCompleted || producer.error)
            return false;
        // macOS buffer blits require four-byte-aligned offsets AND size.
        // Enclose only within this fully initialized immutable backing; copy
        // just the exact requested bytes to the caller after successful wait.
        const u64 from = (u64(first)-begin) & ~u64{3};
        const u64 stop = (u64(last)-begin+3u) & ~u64{3};
        if (stop > u64(end)-begin || stop <= from) return false;
        const auto scratch = [queue.device newBufferWithLength:stop-from
            options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked];
        const auto readback = [queue commandBuffer];
        if (!scratch || !readback || !readback.retainedReferences ||
            readback.commandQueue != queue || !scratch.contents)
            return false;
        const auto blit = [readback blitCommandEncoder];
        if (!blit) return false;
        [blit copyFromBuffer:buffer sourceOffset:from toBuffer:scratch
          destinationOffset:0 size:stop-from];
        [blit endEncoding];
        [readback commit];
        [readback waitUntilCompleted];
        if (readback.status != MTLCommandBufferStatusCompleted || readback.error)
            return false;
        const auto* bytes = static_cast<const u8*>(scratch.contents);
        if (!bytes) return false;
        std::memcpy(output.data(), bytes + (u64(first)-begin-from), output.size());
        return true;
    };
}
} // namespace Cara
