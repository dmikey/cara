// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <memory>
#include <stdexcept>
namespace Cara {
// Producer-only pool. A slot is mutable only while the pool is its sole owner.
// Worker packets pin it through shared ownership. Idle retention is byte-bounded;
// busy inputs are bounded independently by the backend queue's payload charge.
template<class T, std::size_t Count> class MetalOwnedSlotPool {
public:
    static_assert(Count > 0);
    static constexpr std::size_t Unpooled = Count;
    struct Lease { std::shared_ptr<T> value; std::size_t slot; };
    explicit MetalOwnedSlotPool(std::size_t budget) : budget_(budget) {}
    Lease Acquire() {
        for (std::size_t n=0;n<Count;++n) {
            const auto i=(next_+n)%Count;
            auto& e=slots_[i];
            if (e.value && e.value.use_count()!=1) continue;
            if (!e.value) e.value=std::make_shared<T>();
            next_=(i+1)%Count;
            return {e.value,i};
        }
        return {std::make_shared<T>(),Unpooled};
    }
    void Account(const Lease& lease, std::size_t bytes) {
        if (lease.slot==Unpooled) return;
        if (lease.slot>=Count || slots_[lease.slot].value!=lease.value)
            throw std::logic_error("Metal input pool lease changed");
        auto& e=slots_[lease.slot];
        retained_-=e.bytes;
        e.bytes=0;
        if (bytes>budget_) { e.value.reset(); return; }
        // Evict only idle snapshots; never revoke a worker's immutable lease.
        for (std::size_t n=0;retained_>budget_-bytes && n<Count;++n) {
            auto& victim=slots_[(next_+n)%Count];
            if (&victim!=&e && victim.value && victim.value.use_count()==1) {
                retained_-=victim.bytes;victim={};
            }
        }
        if (retained_>budget_-bytes) { e.value.reset(); return; }
        e.bytes=bytes;retained_+=bytes;
    }
    std::size_t RetainedBytes() const { return retained_; }
private:
    struct Slot { std::shared_ptr<T> value; std::size_t bytes=0; };
    std::array<Slot,Count> slots_{};
    std::size_t budget_,retained_=0,next_=0;
};
} // namespace Cara
