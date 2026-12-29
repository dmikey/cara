// Copyright 2017 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <chrono>
#include <cstddef>
#include "cara/frame_pacer.h"
#include "common/common_types.h"
#include "common/thread.h"

namespace Core {

class FrameLimiter {
public:
    using Clock = std::chrono::high_resolution_clock;
#ifdef CARA_MAC_ATLAS_PIPELINE
    // Thread-local to the host session. No core or renderer pointer survives a state load.
    inline static thread_local void (*idle_work)(std::chrono::steady_clock::time_point) = nullptr;
#endif

    Clock::duration DoFrameLimiting(std::chrono::microseconds current_system_time_us);
    void SetBoundedFramePacing(bool enabled);
    void ResetFramePacing();

private:
    Clock::duration PaceBoundedFrame(std::chrono::microseconds current_system_time_us);
    Cara::FramePacer bounded_pacer{Cara::FramePacer::DefaultSpeedPercent, true};
    bool bounded_frame_pacing = false;
    bool reset_bounded_pacer = true;

    /// Emulated system time (in microseconds) at the last limiter invocation
    std::chrono::microseconds previous_system_time_us{0};
    /// Walltime at the last limiter invocation
    Clock::time_point previous_walltime = Clock::now();

    /// Accumulated difference between walltime and emulated time
    std::chrono::microseconds frame_limiting_delta_err{0};
};

/**
 * Class to manage and query performance/timing statistics. All public functions of this class are
 * thread-safe unless stated otherwise.
 */
class PerfStats {
public:
    using Clock = std::chrono::high_resolution_clock;

    struct Results {
        /// System FPS (LCD VBlanks) in Hz
        double system_fps;
        /// Game FPS (GSP frame submissions) in Hz
        double game_fps;
        /// Ratio of walltime / emulated time elapsed
        double emulation_speed;
    };

    void BeginSystemFrame();
    void EndSystemFrame();
    void EndGameFrame();

    Results GetAndResetStats(std::chrono::microseconds current_system_time_us);

    /**
     * Gets the ratio between walltime and the emulated time of the previous system frame. This is
     * useful for scaling inputs or outputs moving between the two time domains.
     */
    double GetLastFrameTimeScale() const;

    // Emulation-loop only. Work includes renderer and driver waits, excluding pacing sleep.
    struct FrameTiming {
        Clock::duration work;
        Clock::duration elapsed;
    };
    FrameTiming GetLastFrameTiming() const;

    // Emulation-thread only. Reapply to the new PerfStats instance after loading a state.
    void SetBoundedFramePacing(bool enabled) { frame_limiter.SetBoundedFramePacing(enabled); }
    void ResetFramePacing() { frame_limiter.ResetFramePacing(); }

private:
    FrameLimiter frame_limiter;

    /// Point when the cumulative counters were reset
    Clock::time_point reset_point = Clock::now();
    /// System time when the cumulative counters were reset
    std::chrono::microseconds reset_point_system_us;

    /// Cumulative number of system frames (LCD VBlanks) presented since last reset
    u32 system_frames = 0;
    /// Cumulative number of game frames (GSP frame submissions) since last reset
    u32 game_frames = 0;

    /// Point when the previous system frame ended
    Clock::time_point previous_frame_end = reset_point;
    /// Total visible duration (including frame-limiting, etc.) of the previous system frame
    Clock::duration previous_frame_length = Clock::duration::zero();
    Clock::duration frame_pacing_sleep = Clock::duration::zero();
    Clock::duration previous_frame_pacing_sleep = Clock::duration::zero();
};

} // namespace Core
