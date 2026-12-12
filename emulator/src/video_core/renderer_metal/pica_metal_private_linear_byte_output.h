// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstring>
#include <memory>
#include <optional>
#include "video_core/renderer_metal/pica_metal_surface_writer.h"
#include "video_core/renderer_metal/pica_transfer_plan.h"

namespace Cara {

// A fresh, dense, GPU-authored byte allocation. This is not a reuse pool and
// cannot adopt an arbitrary allocation or replace its exporter with a callback.
// The caller must encode the complete existing byte kernel before publishing.
class PrivateLinearByteOutput {
public:
    static std::optional<PrivateLinearByteOutput> Allocate(
        id<MTLCommandQueue> queue, MetalTransfer::GuestInterval bytes) {
        if (!queue || !queue.device || bytes.begin >= bytes.end ||
            (bytes.Size() & 3u) || bytes.Size() > 16u * 1024u * 1024u ||
            bytes.Size() > queue.device.maxBufferLength)
            return std::nullopt;
        const auto buffer = [queue.device newBufferWithLength:bytes.Size()
            options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeTracked];
        if (!buffer || buffer.device != queue.device || buffer.heap ||
            buffer.storageMode != MTLStorageModePrivate ||
            buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
            buffer.length != bytes.Size())
            {PrivateByteObservation::Add(PrivateByteObservation::AllocationFailures);return std::nullopt;}
        PrivateByteObservation::Allocated(bytes.Size());
        return PrivateLinearByteOutput(queue, buffer, bytes);
    }

    id<MTLBuffer> Buffer() const { return buffer; }
    MetalTransfer::GuestInterval Bytes() const { return bytes; }

    std::shared_ptr<MetalSurfaceWriter> MakeWriter(
        id<MTLCommandBuffer> producer, u64 generation,
        std::shared_ptr<const MetalProducerPredecessors> predecessors) const {
        if (!producer || producer.commandQueue != queue || !producer.retainedReferences ||
            producer.status != MTLCommandBufferStatusNotEnqueued || !generation)
            return {};
        // MetalSurfaceWriter validates original producer, predecessors and any
        // receipt BEFORE invoking this exact exporter. Raw GPU readers retain
        // the same allocation through the unchanged authority lease.
        const auto export_queue = queue;
        const auto export_buffer = buffer;
        const auto export_bytes = bytes;
        const auto export_predecessors = predecessors;
        const auto exporter = [export_queue, export_buffer, export_bytes, generation,
                               producer, export_predecessors](
            id<MTLCommandQueue> actual_queue, id<MTLResource> actual_resource,
            u64 actual_generation, PAddr first, PAddr last, std::span<u8> output) {
            PrivateByteObservation::Transaction observation;
            if (actual_queue != export_queue || actual_resource != export_buffer ||
                actual_generation != generation || !producer ||
                producer.commandQueue != export_queue || !producer.retainedReferences ||
                producer.status != MTLCommandBufferStatusCompleted || producer.error ||
                (export_predecessors && export_predecessors->Status() != MetalGuestWriteStatus::Complete) ||
                !export_bytes.Contains({first, last}) ||
                output.size() != last - first || !export_buffer || export_buffer.heap ||
                export_buffer.device != export_queue.device ||
                export_buffer.storageMode != MTLStorageModePrivate ||
                export_buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
                export_buffer.length != export_bytes.Size())
                return false;
            // CPU reads can split a pixel or start at an odd guest address.
            // Copy an enclosing aligned range, never expose neighboring bytes.
            const NSUInteger start = (first - export_bytes.begin) & ~NSUInteger{3};
            const NSUInteger stop = (NSUInteger{last - export_bytes.begin} + 3u) & ~NSUInteger{3};
            if (stop <= start || stop > export_buffer.length)
                return false;
            observation.Request(output.size(),stop-start);
            const auto scratch = [export_queue.device newBufferWithLength:stop - start
                options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked];
            const auto readback = [export_queue commandBuffer];
            if (!scratch || !scratch.contents || scratch.heap ||
                scratch.device != export_queue.device ||
                scratch.storageMode != MTLStorageModeShared ||
                scratch.hazardTrackingMode != MTLHazardTrackingModeTracked ||
                scratch.length != stop - start || !readback ||
                readback.commandQueue != export_queue || !readback.retainedReferences ||
                readback.status != MTLCommandBufferStatusNotEnqueued)
                return false;
            const auto encoder = [readback blitCommandEncoder];
            if (!encoder)
                return false;
            [encoder copyFromBuffer:export_buffer sourceOffset:start
                          toBuffer:scratch destinationOffset:0 size:stop - start];
            [encoder endEncoding];
            observation.CommitAttempt();
            [readback commit];
            observation.Committed();
            observation.WaitBegin();
            [readback waitUntilCompleted];
            observation.WaitEnd();
            if (readback.status != MTLCommandBufferStatusCompleted || readback.error) {
                observation.CommandFailed();
                return false;
            }
            observation.CommandCompleted();
            const auto* data = static_cast<const u8*>(scratch.contents);
            if (!data)
                return false;
            std::memcpy(output.data(), data + (first - export_bytes.begin - start), output.size());
            observation.Succeeded();
            return true;
        };
        return std::make_shared<MetalSurfaceWriter>(buffer, producer, generation,
            bytes.begin, bytes.end, exporter, 0, std::move(predecessors), buffer);
    }

private:
    PrivateLinearByteOutput(id<MTLCommandQueue> queue_, id<MTLBuffer> buffer_,
                            MetalTransfer::GuestInterval bytes_)
        : queue(queue_), buffer(buffer_), bytes(bytes_) {}
    const id<MTLCommandQueue> queue;
    const id<MTLBuffer> buffer;
    const MetalTransfer::GuestInterval bytes;
};

} // namespace Cara
