// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

namespace Cara::Reports {
using Clock = std::chrono::steady_clock;
struct Costs {
    unsigned builds{}, failures{};
    double build_ms{}, fence_ms{}, present_ms{}, read_ms{};
};
inline thread_local Costs costs{};
struct Timer {
    double& total;
    Clock::time_point start = Clock::now();
    ~Timer() { total += std::chrono::duration<double,std::milli>(Clock::now()-start).count(); }
};
struct Sample {
    int64_t second = -1;
    unsigned frames{}, late{}, worst_index{};
    double worst_ms{}, elapsed_ms{}, game_fps = -1;
    Costs work{};
};
struct History {
    // Emulation thread only. Index by active time, never by expected frame rate.
    std::array<Sample,30> slots{};
    Clock::time_point last{};
    std::chrono::nanoseconds active{};
    int64_t latest = -1;
    void start(Clock::time_point now) { last=now; costs={}; }
    void frame(unsigned index, Clock::time_point now) {
        const auto delta=now-last;
        last=now;
        active+=std::chrono::duration_cast<std::chrono::nanoseconds>(delta);
        latest=std::chrono::duration_cast<std::chrono::seconds>(active).count();
        auto& s=slots[latest%slots.size()];
        if (s.second!=latest) { s={}; s.second=latest; }
        const double ms=std::chrono::duration<double,std::milli>(delta).count();
        ++s.frames;
        s.elapsed_ms+=ms;
        if (ms>33.4) ++s.late;
        if (ms>s.worst_ms) { s.worst_ms=ms; s.worst_index=index; }
        s.work.builds+=costs.builds;
        s.work.failures+=costs.failures;
        s.work.build_ms+=costs.build_ms;
        s.work.fence_ms+=costs.fence_ms;
        s.work.present_ms+=costs.present_ms;
        s.work.read_ms+=costs.read_ms;
        costs={};
    }
    template<class F> void visit(F fn) const {
        for (auto i=std::max<int64_t>(0,latest-29);i<=latest;++i) {
            const auto& s=slots[i%slots.size()];
            if (s.second==i) fn(s);
        }
    }
};
}
