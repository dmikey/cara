// Copyright 2026 Cara contributors. GPL-2.0-or-later.
#pragma once

#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <limits>
#include "common/cpu_category_timing.h"
#include "common/frame_timing.h"
#if defined(__ANDROID__)
#include <android/log.h>
#include <unistd.h>
#endif

// Private attribution only. No GL calls, cached state, binding suppression or
// guest timing changes. The original outer StateApply elapsed scope remains.
namespace OpenGL::StateApplyCPU {
#if defined(CARA_STATE_APPLY_CPU_TEST)
// Component-only injectable inputs. Normal engine builds never define this.
namespace Test {
inline bool enabled{};
inline std::uint64_t owner{1};
inline unsigned category{3};
inline bool (*clock)(bool cpu, std::uint64_t& ns) noexcept{};
}
#endif
enum class Site : unsigned { FullApply, SubApply, AcceptedBlitApply, Count };
inline constexpr unsigned SiteCount = static_cast<unsigned>(Site::Count);
inline constexpr unsigned Categories = Common::CPUCategoryTiming::CategoryCount + 1;
static_assert(Categories == 6, "Update the bounded row schema for new CPU categories");
struct Row {
    std::uint64_t calls{}, completed{}, cpu_ns{}, wall_ns{}, clock_calls{}, clock_failures{};
    std::uint64_t force_true{}, force_false{}, force_failures{}, category_changed{};
    std::array<std::uint64_t, Categories> entry_categories{}, exit_categories{};
};
struct State {
    std::array<Row, SiteCount> rows{};
    std::array<std::uint64_t, Categories> fallback_categories{};
    std::uint64_t owner{}, generation{}, reentries{}, overflows{}, active_resets{}, invalid_blit_fallbacks{};
    bool active{}, poisoned{};
};
inline thread_local State state;
// Only mismatched-thread observations use shared counters. A foreign thread
// cannot disappear silently merely because its TLS rows are not emitted here.
inline std::atomic<std::uint64_t> expected_owner{}, foreign_calls{};
inline std::atomic<bool> foreign_overflow{};
inline bool ExactOne(const char* value) noexcept {
    return value && std::strcmp(value, "1") == 0;
}
inline bool Enabled() noexcept {
#if defined(CARA_STATE_APPLY_CPU_TEST)
    return Test::enabled;
#elif defined(__ANDROID__)
    static const bool enabled = [] {
        const char* value = std::getenv("CARA_STATE_APPLY_CPU_PROFILE");
        return ExactOne(value);
    }();
    return enabled;
#else
    return false;
#endif
}
inline std::uint64_t Owner() noexcept {
#if defined(CARA_STATE_APPLY_CPU_TEST)
    return Test::owner;
#elif defined(__ANDROID__)
    // One OS query per thread, outside all measured spans; no per-call syscall.
    static thread_local const auto tid = static_cast<std::uint64_t>(gettid());
    return tid;
#else
    return 0;
#endif
}
inline void Add(std::uint64_t& dst, std::uint64_t value) noexcept {
    if (value > std::numeric_limits<std::uint64_t>::max() - dst) {
        dst = std::numeric_limits<std::uint64_t>::max();
        state.poisoned = true;
        if (state.overflows != std::numeric_limits<std::uint64_t>::max()) ++state.overflows;
    } else dst += value;
}
inline void Foreign() noexcept {
    auto prior = foreign_calls.load(std::memory_order_relaxed);
    for (;;) {
        if (prior == std::numeric_limits<std::uint64_t>::max()) {
            foreign_overflow.store(true, std::memory_order_relaxed);
            return;
        }
        if (foreign_calls.compare_exchange_weak(prior, prior + 1, std::memory_order_relaxed)) return;
    }
}
inline bool CheckOwner() noexcept {
    const auto owner = Owner();
    if (owner == 0 || owner != expected_owner.load(std::memory_order_relaxed) || state.owner != owner) {
        Foreign();
        return false;
    }
    return true;
}
inline unsigned Category() noexcept {
#if defined(CARA_STATE_APPLY_CPU_TEST)
    return Test::category;
#else
    if (!Common::CPUCategoryTiming::DiagnosticEnabled() || !Common::FrameTiming::counters.enabled)
        return Categories - 1;
    // Enter(Inactive) reads current_ before Transition/Add and does not sample.
    return static_cast<unsigned>(Common::CPUCategoryTiming::ThreadTracker().Enter(
        Common::CPUCategoryTiming::Category::Inactive));
#endif
}
inline void BeginSession() noexcept {
    const int saved = errno;
    if (Enabled()) {
        if (state.active) { Add(state.reentries, 1); state.poisoned = true; }
        else {
            state = {};
            state.owner = Owner();
            expected_owner.store(state.owner, std::memory_order_relaxed);
            foreign_calls.store(0, std::memory_order_relaxed);
            foreign_overflow.store(false, std::memory_order_relaxed);
            if (state.owner == 0) state.poisoned = true;
        }
    }
    errno = saved;
}
inline bool ReadCPU(std::uint64_t& ns, Row& row) noexcept {
    Add(row.clock_calls, 1);
    #if defined(CARA_STATE_APPLY_CPU_TEST)
    const bool ok = Test::clock && Test::clock(true, ns);
#else
    const bool ok = Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr, ns);
#endif
    if (!ok) {
        Add(row.clock_failures, 1); state.poisoned = true; return false;
    }
    return true;
}
inline bool ReadWall(std::uint64_t& ns, Row& row) noexcept {
    Add(row.clock_calls, 1);
#if defined(CARA_STATE_APPLY_CPU_TEST)
    if (!Test::clock || !Test::clock(false, ns)) {
        Add(row.clock_failures, 1); state.poisoned = true; return false;
    }
    return true;
#elif defined(CLOCK_MONOTONIC)
    timespec stamp{};
    if (clock_gettime(CLOCK_MONOTONIC, &stamp) != 0 || stamp.tv_sec < 0 || stamp.tv_nsec < 0 ||
        stamp.tv_nsec >= 1000000000L || static_cast<std::uint64_t>(stamp.tv_sec) >
            (std::numeric_limits<std::uint64_t>::max() - static_cast<std::uint64_t>(stamp.tv_nsec)) /
                1000000000ULL) {
        Add(row.clock_failures, 1); state.poisoned = true; return false;
    }
    ns = static_cast<std::uint64_t>(stamp.tv_sec) * 1000000000ULL +
         static_cast<std::uint64_t>(stamp.tv_nsec);
    return true;
    #else
    (void)ns;
    Add(row.clock_failures, 1); state.poisoned = true; return false;
    #endif
}
class Scope {
public:
    explicit Scope(Site site) noexcept {
        const int saved = errno;
        if (Enabled() && CheckOwner() && Common::FrameTiming::counters.enabled) {
            if (state.active) { Add(state.reentries, 1); state.poisoned = true; }
            else {
                state.active = true;
                row = &state.rows[static_cast<unsigned>(site)];
                force_expected = site != Site::AcceptedBlitApply;
                Add(row->calls, 1);
                category_started = Category();
                Add(row->entry_categories[category_started], 1);
                // CPU encloses elapsed reads. Clock/counter cost remains in
                // the diagnostic; neither elapsed nor CPU is GPU completion.
                cpu_ok = ReadCPU(cpu_started, *row);
                wall_ok = ReadWall(wall_started, *row);
            }
        }
        errno = saved;
    }
    void Force(bool force) noexcept {
        if (!row) return;
        if (force_seen || !force_expected) { Add(row->force_failures, 1); state.poisoned = true; }
        else { force_seen = true; Add(force ? row->force_true : row->force_false, 1); }
    }
    ~Scope() noexcept {
        if (!row) return;
        const int saved = errno;
        std::uint64_t wall_ended{}, cpu_ended{};
        const bool wall_end_ok = ReadWall(wall_ended, *row);
        const bool cpu_end_ok = ReadCPU(cpu_ended, *row);
        if (force_expected && !force_seen) { Add(row->force_failures, 1); state.poisoned = true; }
        const auto category_ended = Category();
        Add(row->exit_categories[category_ended], 1);
        if (category_ended != category_started) Add(row->category_changed, 1);
        if (cpu_ok && wall_ok && wall_end_ok && cpu_end_ok &&
            cpu_ended >= cpu_started && wall_ended >= wall_started) {
            Add(row->cpu_ns, cpu_ended - cpu_started);
            Add(row->wall_ns, wall_ended - wall_started);
            Add(row->completed, 1);
        } else if (cpu_ok && wall_ok && wall_end_ok && cpu_end_ok) {
            Add(row->clock_failures, 1); state.poisoned = true;
        }
        state.active = false;
        errno = saved;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    Row* row{};
    unsigned category_started{Categories - 1};
    std::uint64_t cpu_started{}, wall_started{};
    bool cpu_ok{}, wall_ok{}, force_expected{}, force_seen{};
};
inline void InvalidBlitFallback() noexcept {
    const int saved = errno;
    if (Enabled() && CheckOwner() && Common::FrameTiming::counters.enabled) {
        Add(state.invalid_blit_fallbacks, 1);
        Add(state.fallback_categories[Category()], 1);
    }
    errno = saved;
}
inline State Snapshot() noexcept { return state; }
inline void Reset() noexcept {
    const int saved = errno;
    if (Enabled() && CheckOwner()) {
        if (state.active) { Add(state.active_resets, 1); state.poisoned = true; }
        else {
            const auto owner = state.owner, generation = state.generation;
            const auto overflows = state.overflows, reentries = state.reentries;
            const auto active_resets = state.active_resets;
            const bool poisoned = state.poisoned;
            state = {};
            state.owner = owner; state.generation = generation;
            state.overflows = overflows; state.reentries = reentries; state.active_resets = active_resets; state.poisoned = poisoned;
            Add(state.generation, 1);
        }
    }
    errno = saved;
}
inline void Report(unsigned frame) noexcept {
    const int saved = errno;
#if defined(__ANDROID__)
    if (Enabled()) {
        const auto snapshot = Snapshot();
        constexpr std::array names = {"full_apply", "sub_apply", "accepted_blit_apply"};
        for (unsigned i = 0; i < SiteCount; ++i) {
            const auto& r = snapshot.rows[i];
            __android_log_print(ANDROID_LOG_INFO, "CaraStateCPU",
                "window protocol=1 end=%u generation=%llu phase=%s enabled=1 owner=%llu "
                "active=%u poisoned=%u reentries=%llu overflows=%llu active_resets=%llu foreign_calls=%llu foreign_overflow=%u "
                "calls=%llu completed=%llu cpu_ns=%llu wall_ns=%llu clock_calls=%llu clock_failures=%llu "
                "force_true=%llu force_false=%llu force_failures=%llu category_changed=%llu "
                "entry0=%llu entry1=%llu entry2=%llu entry3=%llu entry4=%llu entry5=%llu "
                "exit0=%llu exit1=%llu exit2=%llu exit3=%llu exit4=%llu exit5=%llu "
                "invalid_blit=%llu fallback0=%llu fallback1=%llu fallback2=%llu fallback3=%llu fallback4=%llu fallback5=%llu",
                frame, static_cast<unsigned long long>(snapshot.generation), names[i],
                static_cast<unsigned long long>(snapshot.owner), unsigned(snapshot.active), unsigned(snapshot.poisoned),
                static_cast<unsigned long long>(snapshot.reentries), static_cast<unsigned long long>(snapshot.overflows),
                static_cast<unsigned long long>(snapshot.active_resets),
                static_cast<unsigned long long>(foreign_calls.load(std::memory_order_relaxed)),
                unsigned(foreign_overflow.load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(r.calls), static_cast<unsigned long long>(r.completed),
                static_cast<unsigned long long>(r.cpu_ns), static_cast<unsigned long long>(r.wall_ns),
                static_cast<unsigned long long>(r.clock_calls), static_cast<unsigned long long>(r.clock_failures),
                static_cast<unsigned long long>(r.force_true), static_cast<unsigned long long>(r.force_false),
                static_cast<unsigned long long>(r.force_failures),
                static_cast<unsigned long long>(r.category_changed),
                static_cast<unsigned long long>(r.entry_categories[0]), static_cast<unsigned long long>(r.entry_categories[1]),
                static_cast<unsigned long long>(r.entry_categories[2]), static_cast<unsigned long long>(r.entry_categories[3]),
                static_cast<unsigned long long>(r.entry_categories[4]), static_cast<unsigned long long>(r.entry_categories[5]),
                static_cast<unsigned long long>(r.exit_categories[0]), static_cast<unsigned long long>(r.exit_categories[1]),
                static_cast<unsigned long long>(r.exit_categories[2]), static_cast<unsigned long long>(r.exit_categories[3]),
                static_cast<unsigned long long>(r.exit_categories[4]), static_cast<unsigned long long>(r.exit_categories[5]),
                static_cast<unsigned long long>(snapshot.invalid_blit_fallbacks),
                static_cast<unsigned long long>(snapshot.fallback_categories[0]), static_cast<unsigned long long>(snapshot.fallback_categories[1]),
                static_cast<unsigned long long>(snapshot.fallback_categories[2]), static_cast<unsigned long long>(snapshot.fallback_categories[3]),
                static_cast<unsigned long long>(snapshot.fallback_categories[4]), static_cast<unsigned long long>(snapshot.fallback_categories[5]));
        }
    }
#else
    (void)frame;
#endif
    errno = saved;
}
} // namespace OpenGL::StateApplyCPU
