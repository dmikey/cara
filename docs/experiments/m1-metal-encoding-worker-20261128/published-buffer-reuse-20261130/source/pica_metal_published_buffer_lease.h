// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
#include <array>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <string_view>
#include <utility>
#include "video_core/renderer_metal/pica_metal_surface_writer.h"

namespace Cara {
// Owner-thread pool. Logical leases may be destroyed by a CPU exporter thread;
// that thread only publishes the release signal. It never polls Metal or mutates
// the pool. Every GPU consumer is separately registered before its first bind.
class MetalPublishedBufferPool {
    struct Use {
        id<MTLCommandBuffer> command = nil;
        std::shared_ptr<const PicaMetalValidationReceipt> validation;
        std::shared_ptr<const MetalProducerPredecessors> before;
        bool bound = false;
        bool synchronous_required = false, synchronous_passed = false;
    };
    struct State {
        id<MTLBuffer> buffer = nil;
        std::array<Use, 64> uses{};
        std::size_t count = 0;
        std::atomic<bool> logical_gone{false};
        std::uint64_t generation = 0;
        bool poisoned = false;
    };
public:
    class LogicalLease {
    public:
        ~LogicalLease() { state->logical_gone.store(true, std::memory_order_release); }
        LogicalLease(const LogicalLease&) = delete;
        LogicalLease& operator=(const LogicalLease&) = delete;
        std::uint64_t Generation() const { return state->generation; }
    private:
        friend class MetalPublishedBufferPool;
        explicit LogicalLease(std::shared_ptr<State> value) : state(std::move(value)) {}
        const std::shared_ptr<State> state;
    };
    using Lease = std::shared_ptr<const LogicalLease>;
    struct Counters {
        std::uint64_t requests = 0, new_backings = 0, reuses = 0, exhausted = 0;
        std::uint64_t declined = 0, poisoned = 0, registrations = 0, retired = 0;
        std::uint64_t allocated_bytes = 0, zeroed_bytes = 0;
        bool overflow = false;
    };
    MetalPublishedBufferPool() = default;
    ~MetalPublishedBufferPool() {
        // Lane shutdown already drains original submissions. Break auxiliary
        // proof/lease cycles even for quarantined or abandoned generations.
        for (auto& slot : slots) if (slot.state) {
            slot.state->poisoned = true;
            slot.state->uses = {}; slot.state->count = 0;
        }
    }
    MetalPublishedBufferPool(const MetalPublishedBufferPool&) = delete;
    MetalPublishedBufferPool& operator=(const MetalPublishedBufferPool&) = delete;
    bool Requested() const { return Enabled(); }
    const Counters& Stats() const { return counters; }

    id<MTLBuffer> Acquire(id<MTLCommandQueue> queue, NSUInteger length,
                          id<MTLCommandBuffer> producer, Lease& lease) {
        if (!Enabled() || !queue || lease || (owner_queue && owner_queue != queue)) return nil;
        owner_queue = queue;
        Count(counters.requests, 1);
        for (auto& slot : slots) if (slot.state) Retire(*slot.state);
        if (!length || length > SlotBytes || serial == std::numeric_limits<std::uint64_t>::max()) {
            Count(counters.declined, 1); return nil;
        }
        for (auto& slot : slots) {
            if (!slot.state || slot.state->buffer.length != length || slot.state->poisoned ||
                slot.state->count || !slot.state->logical_gone.load(std::memory_order_acquire)) continue;
            Count(counters.reuses, 1);
            return Take(slot, producer, lease);
        }
        for (auto& slot : slots) {
            if (slot.state) continue; // Poisoned slots retain their backing; never replace.
            const auto buffer = [queue.device newBufferWithLength:length options:
                MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked];
            if (!buffer || !buffer.contents || buffer.device != queue.device || buffer.heap ||
                buffer.isAliasable || buffer.length != length || !buffer.allocatedSize ||
                buffer.allocatedSize > SlotBytes || buffer.storageMode != MTLStorageModeShared ||
                buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
                buffer.cpuCacheMode != MTLCPUCacheModeDefaultCache) {
                Count(counters.declined, 1); return nil;
            }
            slot.state = std::make_shared<State>(); slot.state->buffer = buffer;
            Count(counters.new_backings, 1); Count(counters.allocated_bytes, buffer.allocatedSize);
            return Take(slot, producer, lease);
        }
        Count(counters.exhausted, 1); return nil; // Original fresh allocation; never wait.
    }
    Lease Hold(id<MTLBuffer> buffer) const {
        if (!Enabled()) return {};
        for (const auto& slot : slots)
            if (slot.state && slot.state->buffer == buffer) return slot.logical.lock();
        return {};
    }
    // Failure permanently quarantines the backing but does not omit the
    // caller's original GPU work or error checks.
    void Register(id<MTLBuffer> buffer, id<MTLCommandBuffer> command) {
        if (!Enabled()) return;
        for (auto& slot : slots) if (slot.state && slot.state->buffer == buffer) {
            auto& state = *slot.state;
            if (state.poisoned) return;
            if (state.logical_gone.load(std::memory_order_acquire) || !command ||
                command.commandQueue != owner_queue || !command.retainedReferences ||
                command.status != MTLCommandBufferStatusNotEnqueued) {
                Poison(state); return;
            }
            for (std::size_t i = 0; i < state.count; ++i)
                if (state.uses[i].command == command) return;
            // Registration is idempotent for one immutable generation/command.
            // Do not revisit older proof graphs for every stripe of that same
            // source. Original ResolveBytes validation remains unchanged.
            Retire(state);
            if (state.poisoned) return;
            if (state.count == state.uses.size()) { Poison(state); return; }
            state.uses[state.count++].command = command;
            Count(counters.registrations, 1); return;
        }
    }
    void RequireSynchronous(id<MTLCommandBuffer> command) {
        if (!Enabled()) return;
        for (auto& slot : slots) if (slot.state && !slot.state->poisoned) {
            auto& state = *slot.state;
            for (std::size_t i = 0; i < state.count; ++i) {
                auto& use = state.uses[i];
                if (use.command != command) continue;
                if (use.bound || command.status != MTLCommandBufferStatusNotEnqueued) {
                    Poison(state); break;
                }
                use.synchronous_required = true;
            }
        }
    }
    void AcceptSynchronous(id<MTLCommandBuffer> command) {
        if (!Enabled()) return;
        for (auto& slot : slots) if (slot.state && !slot.state->poisoned) {
            auto& state = *slot.state;
            for (std::size_t i = 0; i < state.count; ++i) {
                auto& use = state.uses[i];
                if (use.command != command) continue;
                if (!use.bound || !use.synchronous_required ||
                    command.status != MTLCommandBufferStatusCompleted || command.error) {
                    Poison(state); break;
                }
                use.synchronous_passed = true;
            }
        }
    }
    bool HasUses(id<MTLCommandBuffer> command) const {
        if (!Enabled()) return false;
        for (const auto& slot : slots) if (slot.state && !slot.state->poisoned)
            for (std::size_t i = 0; i < slot.state->count; ++i)
                if (slot.state->uses[i].command == command) return true;
        return false;
    }
    // Called after the ORIGINAL submission Track succeeds, with a snapshot
    // taken before it. No uncommitted command is polled as a validation receipt.
    void Bind(id<MTLCommandBuffer> command,
              const std::shared_ptr<const PicaMetalValidationReceipt>& validation,
              const std::shared_ptr<const MetalProducerPredecessors>& before) {
        if (!Enabled()) return;
        for (auto& slot : slots) if (slot.state && !slot.state->poisoned) {
            auto& state = *slot.state;
            for (std::size_t i = 0; i < state.count; ++i) {
                auto& use = state.uses[i];
                if (use.command != command) continue;
                if (use.bound || !command || command.commandQueue != owner_queue ||
                    command.status < MTLCommandBufferStatusCommitted ||
                    (validation && validation->Command() != command)) { Poison(state); break; }
                use.validation = validation; use.before = before; use.bound = true;
            }
        }
    }
private:
    // A separate 32 MiB upper bound for owned backing. This is NOT a bound on
    // command/validation graphs, cached textures or whole-process memory.
    static constexpr NSUInteger SlotBytes = 2 * 1024 * 1024;
    struct Slot { std::shared_ptr<State> state; std::weak_ptr<const LogicalLease> logical; };
    std::array<Slot, 16> slots{};
    id<MTLCommandQueue> owner_queue = nil;
    std::uint64_t serial = 0;
    Counters counters;
    static bool Enabled() {
        static const bool value = [] {
            const auto* policy = std::getenv("CARA_METAL_PUBLISHED_BUFFER_REUSE");
            const auto* diagnostics = std::getenv("CARA_NATIVE_DIAGNOSTICS");
            return policy && std::string_view(policy) == "1" && diagnostics &&
                   std::string_view(diagnostics) == "1";
        }();
        return value;
    }
    void Count(std::uint64_t& counter, std::uint64_t amount) {
        if (amount > std::numeric_limits<std::uint64_t>::max() - counter) counters.overflow = true;
        else counter += amount;
    }
    void Poison(State& state) {
        if (!state.poisoned) Count(counters.poisoned, 1);
        state.poisoned = true;
        // Never reuse this backing. Original commands retain their resources;
        // release auxiliary proof graphs to avoid self-referential lease cycles.
        state.uses = {}; state.count = 0;
    }
    void Retire(State& state) {
        if (state.poisoned) return;
        for (std::size_t i = 0; i < state.count;) {
            auto& use = state.uses[i];
            const auto command = use.command;
            if (!command || command.status == MTLCommandBufferStatusError || command.error) {
                Poison(state); return;
            }
            if (!use.bound || command.status != MTLCommandBufferStatusCompleted) { ++i; continue; }
            if (use.synchronous_required && !use.synchronous_passed) { ++i; continue; }
            const auto before = use.before ? use.before->Status() : MetalGuestWriteStatus::Complete;
            if (before == MetalGuestWriteStatus::Failed) { Poison(state); return; }
            if (before != MetalGuestWriteStatus::Complete) { ++i; continue; }
            const auto checked = use.validation ? use.validation->Poll() : PicaMetalCompletion::Complete;
            if (checked == PicaMetalCompletion::Failed) { Poison(state); return; }
            if (checked != PicaMetalCompletion::Complete) { ++i; continue; }
            // Retire even while logical holders remain: proof graphs may retain
            // writer leases. Clear them before testing logical quiescence.
            use = {}; state.uses[i] = std::move(state.uses[--state.count]);
            state.uses[state.count] = {}; Count(counters.retired, 1);
        }
    }
    id<MTLBuffer> Take(Slot& slot, id<MTLCommandBuffer> producer, Lease& lease) {
        auto& state = *slot.state;
        state.generation = ++serial;
        state.logical_gone.store(false, std::memory_order_release);
        lease = Lease(new LogicalLease(slot.state)); slot.logical = lease;
        std::memset(state.buffer.contents, 0, state.buffer.length);
        Count(counters.zeroed_bytes, state.buffer.length);
        Register(state.buffer, producer);
        return state.buffer;
    }
};
} // namespace Cara
