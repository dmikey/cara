// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string_view>
namespace Cara::Tuning {
struct WarmupProfile {
    std::uint64_t title;
    std::string_view hardware;
};
// Generated rows from tools/qualify_apple_warmup.py, reviewed with the replay report.
// These select scheduling only. Real driver, shader and game keys still control cache hits.
inline constexpr WarmupProfile profiles[] = {
    {0x0004000000055F00ULL, "iPad16,3"},
};

constexpr bool Predict(std::uint64_t title, std::string_view hardware, bool fastinterp,
                       unsigned resolution, bool capped, unsigned speed, bool fixed,
                       unsigned clock, bool skipping, bool effects) {
    if (!fastinterp || resolution != 1 || !capped || speed != 100 || !fixed || clock != 100 ||
        skipping || effects) return false;
    for (auto profile : profiles)
        if (title == profile.title && hardware == profile.hardware) return true;
    return false;
}
}
