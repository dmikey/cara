// SOURCE-ONLY PRIVATE CANDIDATE. Not applied, compiled, or runtime validated.
#pragma once
#import <Metal/Metal.h>
#include <array>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string_view>
#include "video_core/renderer_metal/pica_metal_surface_writer.h"

#if !__has_feature(objc_arc)
#error Depth staging leases require ARC
#endif

namespace Cara {
// Only the owner thread calls this helper. No completion callback, waits,
// resource aliasing, guest authority publication, or overwrite of busy slots.
class MetalDepthStagingLeasePool {
    struct Slot {
        id<MTLBuffer> buffer = nil;
        id<MTLCommandBuffer> command = nil;
        std::shared_ptr<const PicaMetalValidationReceipt> validation;
        std::shared_ptr<const MetalProducerPredecessors> before;
        bool cpu_active = false, armed = false, poisoned = false, certified_complete = false;
        bool synchronous_required = false, synchronous_passed = false;
    };
public:
    struct Counters {
        std::uint64_t requests = 0, new_backings = 0, new_backing_bytes = 0;
        std::uint64_t reuses = 0, exhaustion = 0, declines = 0, poisoned = 0;
        std::uint64_t full_zero_bytes = 0, retired_graphs = 0;
        std::uint64_t highwater_own_allocated_bytes = 0;
        bool overflow = false;
    };
    bool Requested() const { return Enabled(); }
    const Counters& Stats() const { return stats; }
    MetalDepthStagingLeasePool() = default;
    MetalDepthStagingLeasePool(const MetalDepthStagingLeasePool&) = delete;
    MetalDepthStagingLeasePool& operator=(const MetalDepthStagingLeasePool&) = delete;
    MetalDepthStagingLeasePool(MetalDepthStagingLeasePool&&) = delete;
    MetalDepthStagingLeasePool& operator=(MetalDepthStagingLeasePool&&) = delete;
    class Lease {
    public:
        Lease() = default;
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        ~Lease() {
            if (!slot) return;
            // An abandoned encoding never becomes an eligible reusable slot.
            if (!slot->armed || std::uncaught_exceptions() > exceptions)
                Poison(*slot, *stats);
            slot->cpu_active = false;
        }
        bool Active() const { return slot != nullptr; }
        void Arm(id<MTLCommandBuffer> command,
                 std::shared_ptr<const PicaMetalValidationReceipt> validation,
                 std::shared_ptr<const MetalProducerPredecessors> before) {
            if (!slot) return;
            if (slot->armed || slot->poisoned || !slot->cpu_active || !command ||
                command.commandQueue != queue || !command.retainedReferences ||
                command.status != MTLCommandBufferStatusNotEnqueued ||
                (validation && validation->Command() != command)) {
                Poison(*slot, *stats);
                throw std::logic_error("Invalid private depth staging lease arm");
            }
            slot->command = command;
            slot->validation = std::move(validation);
            slot->before = std::move(before);
            slot->synchronous_required = !slot->validation;
            slot->armed = true;
        }
        void AcceptSynchronousValidation() {
            if (!slot) return;
            if (!slot->armed || !slot->synchronous_required || slot->poisoned) {
                Poison(*slot, *stats);
                throw std::logic_error("Invalid synchronous depth staging completion");
            }
            // Called only after ALL original synchronous checks have passed.
            slot->synchronous_passed = true;
        }
    private:
        friend class MetalDepthStagingLeasePool;
        Slot* slot = nullptr;
        id<MTLCommandQueue> queue = nil;
        int exceptions = 0;
        Counters* stats = nullptr;
    };

    id<MTLBuffer> Acquire(id<MTLCommandQueue> queue, NSUInteger length, Lease& lease) {
        if (!Enabled() || !queue || lease.Active()) return nil;
        if (owner_queue && owner_queue != queue) return nil;
        owner_queue = queue;
        // Retire successful metadata on EVERY slot, even when this request has
        // another size. Slot backing stays bounded; completed command resource
        // graphs must not be retained merely because their old size is unused.
        for (auto& slot : slots) Retire(slot, stats);
        Count(stats.requests, 1, stats);
        if (!length || length > SlotLimit) { Count(stats.declines, 1, stats); return nil; }
        for (auto& slot : slots) {
            if (!slot.buffer || slot.buffer.length != length || !Reusable(slot)) continue;
            Count(stats.reuses, 1, stats);
            return Take(slot, queue, length, lease, stats);
        }
        for (auto& slot : slots) {
            if (slot.buffer) continue; // Poisoned backing still occupies its slot.
            constexpr auto options = MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked;
            const auto buffer = [queue.device newBufferWithLength:length options:options];
            if (!buffer || !buffer.contents || buffer.device != queue.device || buffer.heap ||
                buffer.length != length || buffer.isAliasable ||
                buffer.storageMode != MTLStorageModeShared ||
                buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
                buffer.cpuCacheMode != MTLCPUCacheModeDefaultCache ||
                !buffer.allocatedSize || buffer.allocatedSize > SlotLimit) {
                Count(stats.declines, 1, stats); return nil;
            }
            slot.buffer = buffer;
            Count(stats.new_backings, 1, stats);
            Count(stats.new_backing_bytes, buffer.allocatedSize, stats);
            stats.highwater_own_allocated_bytes = stats.new_backing_bytes;
            return Take(slot, queue, length, lease, stats);
        }
        Count(stats.exhaustion, 1, stats);
        return nil; // Exact original fresh-allocation fallback, never a wait.
    }
private:
    static constexpr NSUInteger SlotLimit = 1024 * 1024;
    // Four occupied/poisoned slots, each allocatedSize <=1MiB. No replacement
    // allocation while an old poisoned backing remains retained in that slot.
    std::array<Slot, 4> slots{};
    Counters stats;
    static void Count(std::uint64_t& counter, std::uint64_t amount, Counters& stats) noexcept {
        if (amount > std::numeric_limits<std::uint64_t>::max() - counter) stats.overflow = true;
        else counter += amount;
    }
    static void Poison(Slot& slot, Counters& stats) noexcept {
        if (!slot.poisoned) Count(stats.poisoned, 1, stats);
        slot.poisoned = true;
    }
    id<MTLCommandQueue> owner_queue = nil;
    static bool Enabled() {
        static const bool enabled = [] {
            const auto* option = std::getenv("CARA_METAL_DEPTH_STAGING_LEASE");
            const auto* diagnostics = std::getenv("CARA_NATIVE_DIAGNOSTICS");
            return option && std::string_view(option) == "1" &&
                   diagnostics && std::string_view(diagnostics) == "1";
        }();
        return enabled;
    }
    static bool Reusable(const Slot& slot) {
        return !slot.poisoned && !slot.cpu_active && slot.certified_complete;
    }
    static void Retire(Slot& slot, Counters& stats) {
        if (slot.poisoned || slot.cpu_active || !slot.armed || slot.certified_complete) return;
        const auto command = slot.command;
        if (!command || command.status == MTLCommandBufferStatusError || command.error) {
            Poison(slot, stats); return;
        }
        // Never invoke validation Poll on an uncommitted command.
        if (command.status != MTLCommandBufferStatusCompleted) return;
        if (slot.before) {
            const auto status = slot.before->Status();
            if (status == MetalGuestWriteStatus::Failed) { Poison(slot, stats); return; }
            if (status != MetalGuestWriteStatus::Complete) return;
        }
        if (slot.validation) {
            const auto status = slot.validation->Poll();
            if (status == PicaMetalCompletion::Failed) { Poison(slot, stats); return; }
            if (status != PicaMetalCompletion::Complete) return;
        } else if (!slot.synchronous_required || !slot.synchronous_passed) {
            return;
        }
        // Metal Completed/noerror is terminal. Original validation and immutable
        // predecessor contracts likewise certify terminal success. Cache ONLY
        // that result locally; original queue/authority receipts are unchanged.
        slot.certified_complete = true;
        Count(stats.retired_graphs, 1, stats);
        slot.command = nil;
        slot.validation.reset(); slot.before.reset();
    }
    static id<MTLBuffer> Take(Slot& slot, id<MTLCommandQueue> queue,
                              NSUInteger length, Lease& lease, Counters& stats) {
        slot.command = nil;
        slot.validation.reset(); slot.before.reset();
        slot.cpu_active = true; slot.armed = false; slot.certified_complete = false;
        slot.synchronous_required = slot.synchronous_passed = false;
        lease.slot = &slot; lease.queue = queue;
        lease.exceptions = std::uncaught_exceptions();
        lease.stats = &stats;
        // Fresh Metal allocations are cleared; preserve every requested byte,
        // including padding, for recycled backing before CPU/GPU initialization.
        std::memset(slot.buffer.contents, 0, length);
        Count(stats.full_zero_bytes, length, stats);
        return slot.buffer;
    }
};
} // namespace Cara
