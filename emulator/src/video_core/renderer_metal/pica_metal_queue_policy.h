// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <limits>

namespace Cara {

struct MetalQueueSample {
    std::uint64_t p99_ns;
    std::uint64_t queue_wait_ns;
    std::uint64_t upload_wait_ns;
    bool resource_pressure;
};

class MetalQueuePolicy {
public:
    static constexpr std::size_t MinSlots = 8;
    static constexpr std::size_t MaxSlots = 32;
    static constexpr std::size_t Window = 120;

    explicit MetalQueuePolicy(std::size_t initial, bool combined_wait_ = false)
        : slots(initial), combined_wait(combined_wait_) {}

    std::size_t Slots() const { return slots; }
    bool CombinedWait() const { return combined_wait; }

    // Wait values are per-refresh averages. Trial the next level and retain
    // it when the selected legacy or combined-wait retention guard passes.
    const char* Update(const MetalQueueSample sample) {
        if (sample.resource_pressure) {
            trial.reset();
            cooldown = RetryWindows;
            if (slots > MinSlots) {
                slots /= 2;
                return "resource-pressure";
            }
            return nullptr;
        }

        if (trial) {
            const auto baseline = *trial;
            trial.reset();
            // These waits are disjoint owner-thread intervals. A trial must
            // reduce their combined blocking, not merely relocate the wait.
            const auto total_wait = [](const MetalQueueSample& value) {
                constexpr auto max = std::numeric_limits<std::uint64_t>::max();
                return value.queue_wait_ns > max - value.upload_wait_ns
                    ? max : value.queue_wait_ns + value.upload_wait_ns;
            };
            const auto before = total_wait(baseline), after = total_wait(sample);
            const bool tail_regressed = sample.p99_ns > baseline.p99_ns &&
                sample.p99_ns - baseline.p99_ns > FrameTolerance;
            const bool blocking_improved = before > after &&
                before - after > WaitTolerance / 2;
            const bool rollback = combined_wait
                ? (tail_regressed || !blocking_improved)
                : (sample.p99_ns > baseline.p99_ns + FrameTolerance ||
                   sample.upload_wait_ns > baseline.upload_wait_ns + WaitTolerance ||
                   (sample.p99_ns >= baseline.p99_ns &&
                    sample.queue_wait_ns + WaitTolerance / 2 > baseline.queue_wait_ns));
            if (rollback) {
                slots /= 2;
                cooldown = RetryWindows;
                return "rollback";
            }
            return "accepted";
        }

        if (cooldown) {
            --cooldown;
            return nullptr;
        }
        if (slots < MaxSlots && sample.queue_wait_ns >= WaitTolerance &&
            sample.upload_wait_ns < sample.queue_wait_ns) {
            trial = sample;
            slots *= 2;
            return "trial";
        }
        return nullptr;
    }

private:
    static constexpr std::uint64_t WaitTolerance = 250'000;
    static constexpr std::uint64_t FrameTolerance = 500'000;
    static constexpr unsigned RetryWindows = 3;
    std::size_t slots;
    bool combined_wait;
    std::optional<MetalQueueSample> trial;
    unsigned cooldown = 0;
};

} // namespace Cara
