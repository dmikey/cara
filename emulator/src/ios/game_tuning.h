// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string_view>
namespace Cara::Tuning {
struct WarmupProfile {
    std::uint64_t title;
    std::string_view hardware;
    std::string_view os_build;
};
enum class Decision {
    Predict,
    PreparedIndices,
    UnsupportedCPU,
    Resolution,
    SpeedLimit,
    GuestClock,
    FrameSkip,
    DisplayEffects,
    OSBuild,
    NoMeasuredProfile,
};
// Generated rows from tools/qualify_apple_warmup.py, reviewed with the replay report.
// These select scheduling only. Real driver, shader and game keys still control cache hits.
inline constexpr WarmupProfile profiles[] = {
    {0x0004000000055F00ULL, "iPad16,3", "24C69"},
};

constexpr Decision Evaluate(std::uint64_t title, std::string_view hardware, std::string_view os_build, bool fastinterp,
                            unsigned resolution, bool capped, unsigned speed, bool fixed,
                            unsigned clock, bool skipping, bool effects) {
    if (!fastinterp) return Decision::UnsupportedCPU;
    if (resolution != 1) return Decision::Resolution;
    if (!capped || speed != 100) return Decision::SpeedLimit;
    if (!fixed || clock != 100) return Decision::GuestClock;
    if (skipping) return Decision::FrameSkip;
    if (effects) return Decision::DisplayEffects;
    // SE3 Luigi replays qualified the prepared index cache independently.
    // Leave upload shadows and driver warmup on their existing policies.
    if (title == 0x0004000000055F00ULL && hardware == "iPhone14,6")
        return os_build == "24B156" ? Decision::PreparedIndices : Decision::OSBuild;
    bool matched_title_and_device = false;
    for (auto profile : profiles) {
        if (title != profile.title || hardware != profile.hardware) continue;
        matched_title_and_device = true;
        if (os_build == profile.os_build) return Decision::Predict;
    }
    return matched_title_and_device ? Decision::OSBuild : Decision::NoMeasuredProfile;
}

constexpr std::string_view Reason(Decision decision) {
    switch (decision) {
    case Decision::PreparedIndices: return "measured vertex index caching";
    case Decision::Predict: return "measured shader preparation";
    case Decision::UnsupportedCPU: return "CPU backend differs from measured profile";
    case Decision::Resolution: return "resolution differs from measured profile";
    case Decision::SpeedLimit: return "speed limit differs from measured profile";
    case Decision::GuestClock: return "guest clock differs from measured profile";
    case Decision::FrameSkip: return "frame skip differs from measured profile";
    case Decision::DisplayEffects: return "display effects differ from measured profile";
    case Decision::OSBuild: return "OS graphics driver differs from measured profile";
    case Decision::NoMeasuredProfile: return "no measured profile for this title and device";
    }
    return "unknown";
}

constexpr bool Predict(std::uint64_t title, std::string_view hardware, std::string_view os_build, bool fastinterp,
                       unsigned resolution, bool capped, unsigned speed, bool fixed,
                       unsigned clock, bool skipping, bool effects) {
    return Evaluate(title, hardware, os_build, fastinterp, resolution, capped, speed, fixed, clock,
                    skipping, effects) == Decision::Predict;
}
}
