// SOURCE ONLY. Portable SYNTHETIC lifecycle model, not a Metal/Poll adapter.
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <thread>

namespace PublishedBackingReview {
// Command numbers stand for retained exact command identities in this MODEL.
// Production must retain actual MTLCommandBuffer objects and original proofs.
template<std::size_t TicketCapacity> class Lifecycle {
    static_assert(TicketCapacity > 0);
    struct Ticket { std::uint64_t command = 0; bool certified = false; };
    struct State {
        std::uint64_t generation = 0;
        std::atomic<bool> logical_released{false};
        std::array<Ticket, TicketCapacity> tickets{};
        std::size_t ticket_count = 0;
        bool poisoned = false;
    };
public:
    class LogicalLease {
        friend class Lifecycle;
        explicit LogicalLease(std::shared_ptr<State> s) : state(std::move(s)) {}
        std::shared_ptr<State> state;
    public:
        LogicalLease(const LogicalLease&) = delete;
        LogicalLease& operator=(const LogicalLease&) = delete;
        // Shared pointer COPIES extend one logical generation's lease. The last
        // copy sets a signal; no use_count, retainCount or polling callback.
        ~LogicalLease() { state->logical_released.store(true, std::memory_order_release); }
        std::uint64_t Generation() const { return state->generation; }
    };
    using Lease = std::shared_ptr<const LogicalLease>;
    struct Certificate {
        bool terminal = false;
        bool command_error = false;
        bool validation_failed = false;
        bool predecessor_failed = false;
        bool validation_complete = false;
        bool predecessors_complete = false;
        bool original_success_checks_complete = false;
    };
    explicit Lifecycle(bool enabled) : enabled(enabled), owner(std::this_thread::get_id()) {}
    Lifecycle(const Lifecycle&) = delete;
    Lifecycle& operator=(const Lifecycle&) = delete;
    Lifecycle(Lifecycle&&) = delete;
    Lifecycle& operator=(Lifecycle&&) = delete;
    // Called only after a physical slot exists and full requested bytes were
    // initialized. This model does NOT allocate/zero a GPU buffer.
    Lease Begin(bool full_requested_span_initialized) {
        if (!Owner() || !enabled || exhausted || !full_requested_span_initialized ||
            (current && !Reusable())) return {};
        if (serial == std::numeric_limits<std::uint64_t>::max()) { exhausted = true; return {}; }
        auto next = std::make_shared<State>(); next->generation = ++serial;
        auto result = Lease(new LogicalLease(next)); current = std::move(next); return result;
    }
    // Must run BEFORE encoder binding. false means non-reusable generation;
    // production continues original valid work and fresh-fallback allocations.
    bool Register(const Lease& lease, std::uint64_t command) {
        if (!Owner() || !Valid(lease) || !command) { PoisonCurrent(); return false; }
        auto& s = *current;
        for (std::size_t i=0; i<s.ticket_count; ++i)
            if (s.tickets[i].command == command) return !s.poisoned;
        if (s.poisoned || s.ticket_count == TicketCapacity) { s.poisoned = true; return false; }
        s.tickets[s.ticket_count++] = {command, false}; return true;
    }
    // The production adapter must certify the UNION of ALL original obligations
    // for this command, including obligations attached after Register/encoding.
    // This MODEL accepts synthetic certificates; it cannot establish that proof.
    bool Observe(std::uint64_t generation, std::uint64_t command, Certificate c) {
        if (!Owner() || !current || current->generation != generation) return false;
        auto& s=*current;
        for (std::size_t i=0; i<s.ticket_count; ++i) if (s.tickets[i].command == command) {
            if (c.command_error || c.validation_failed || c.predecessor_failed) s.poisoned=true;
            if (s.poisoned) return false;
            if (c.terminal && c.validation_complete && c.predecessors_complete &&
                c.original_success_checks_complete) s.tickets[i].certified=true;
            return s.tickets[i].certified;
        }
        s.poisoned=true; return false;
    }
    void UnknownAbandon(std::uint64_t generation) {
        if (Owner() && current && current->generation == generation) current->poisoned=true;
    }
    bool Reusable() const {
        if (!Owner() || !current || current->poisoned || !current->ticket_count ||
            !current->logical_released.load(std::memory_order_acquire)) return false;
        for (std::size_t i=0; i<current->ticket_count; ++i)
            if (!current->tickets[i].certified) return false;
        return true;
    }
    bool Poisoned() const { return current && current->poisoned; }
private:
    bool Owner() const { return std::this_thread::get_id()==owner; }
    bool Valid(const Lease& lease) const { return current && lease && lease->state==current; }
    void PoisonCurrent() { if (Owner() && current) current->poisoned=true; }
    const bool enabled;
    const std::thread::id owner;
    std::shared_ptr<State> current;
    std::uint64_t serial = 0;
    bool exhausted = false;
};
} // namespace PublishedBackingReview
