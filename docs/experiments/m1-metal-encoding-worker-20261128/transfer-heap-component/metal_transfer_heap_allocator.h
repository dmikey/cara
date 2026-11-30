// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#if !__has_feature(objc_arc)
#error Transfer heap resources require ARC
#endif
namespace Cara {
// Automatic, non-aliasable, shared and tracked resources ONLY. Never calls
// makeAliasable, changes completion obligations, or repurposes a live buffer.
class MetalTransferHeapAllocator {
public:
    static constexpr NSUInteger HeapCount=2, HeapBytes=16*1024*1024;
    static constexpr MTLResourceOptions Options=MTLResourceStorageModeShared|MTLResourceHazardTrackingModeTracked;
    struct Stats { std::uint64_t heap_created=0, heap_buffers=0, heap_bytes=0,
        direct_requests=0, direct_requested_bytes=0, contract_declines=0; bool saturated=false; };
    MetalTransferHeapAllocator(id<MTLDevice> device_,bool requested_)
        : device(device_), enabled(requested_ && device_ && [device_ supportsFamily:MTLGPUFamilyApple1]) {}
    MetalTransferHeapAllocator(const MetalTransferHeapAllocator&)=delete;
    MetalTransferHeapAllocator& operator=(const MetalTransferHeapAllocator&)=delete;
    bool Enabled() const { return enabled; }
    const Stats& Counters() const { return stats; }
    static bool TryAdd(std::uint64_t& value,std::uint64_t delta) noexcept {
        if(delta>std::numeric_limits<std::uint64_t>::max()-value)return false;
        value+=delta;return true;
    }
    id<MTLBuffer> Allocate(NSUInteger length) {
        if(!length || length>device.maxBufferLength)return nil;
        if(!enabled)return [device newBufferWithLength:length options:Options];
        const auto original=[&]() -> id<MTLBuffer> {
            Count(stats.direct_requests,1);Count(stats.direct_requested_bytes,length);
            return [device newBufferWithLength:length options:Options];
        };
        const auto requirement=[device heapBufferSizeAndAlignWithLength:length options:Options];
        if(!requirement.size || !requirement.align || requirement.size>HeapBytes || HeapBytes%requirement.align)return original();
        for(NSUInteger i=0;i<HeapCount;++i) {
            auto& heap=heaps[i];
            if(!heap) {
                auto* descriptor=[[MTLHeapDescriptor alloc] init];
                descriptor.type=MTLHeapTypeAutomatic;
                descriptor.size=HeapBytes;
                descriptor.storageMode=MTLStorageModeShared;
                descriptor.cpuCacheMode=MTLCPUCacheModeDefaultCache;
                descriptor.hazardTrackingMode=MTLHazardTrackingModeTracked;
                heap=[device newHeapWithDescriptor:descriptor];
                if(!heap)continue;
                Count(stats.heap_created,1);
            }
            if(heap.device!=device || heap.size>HeapBytes ||
               heap.storageMode!=MTLStorageModeShared || heap.hazardTrackingMode!=MTLHazardTrackingModeTracked) {
                Count(stats.contract_declines,1);return original();
            }
            if([heap maxAvailableSizeWithAlignment:requirement.align]<requirement.size)continue;
            const auto buffer=[heap newBufferWithLength:length options:Options];
            if(!buffer)continue;
            if(buffer.device!=device || buffer.heap!=heap || buffer.length!=length ||
               buffer.storageMode!=MTLStorageModeShared || buffer.hazardTrackingMode!=MTLHazardTrackingModeTracked ||
               buffer.cpuCacheMode!=MTLCPUCacheModeDefaultCache || buffer.isAliasable || !buffer.contents) {
                Count(stats.contract_declines,1);return original();
            }
            // Device allocation clears bytes. Heap storage can contain old
            // process data; clear EVERY requested byte before exposing it.
            std::memset(buffer.contents,0,length);
            Count(stats.heap_buffers,1);Count(stats.heap_bytes,length);
            return buffer;
        }
        // Bounded cache exhaustion/fragmentation NEVER omits work or waits.
        return original();
    }
private:
    void Count(std::uint64_t& value,std::uint64_t delta) noexcept {
        // Diagnostic saturation invalidates a later result, NEVER changes
        // allocation success, resource identity or guest work.
        stats.saturated |= !TryAdd(value,delta);
    }
    const id<MTLDevice> device;
    const bool enabled;
    std::array<id<MTLHeap>,HeapCount> heaps{};
    Stats stats;
};
} // namespace Cara
