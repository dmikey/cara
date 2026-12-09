// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <tuple>
#include <cstdlib>
#include <cstring>
namespace OpenGL {
inline bool StableSubrectTiesEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("CARA_SURFACE_STABLE_SUBRECT_TIES");
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
}
// Called only after equal existing scale, validity and coverage ranks in a
// successful SubRect|Invalid search. Logical layout order avoids using shared
// ownership/allocation order to choose among overlapping byte views. This does
// not replace eligibility, validity, source ownership or later validation.
template <typename Params>
bool PreferStableSubrectTie(const Params& candidate, const Params& current) {
    return std::tie(candidate.addr, candidate.end, candidate.stride, candidate.width,
                    candidate.height, candidate.pixel_format, candidate.is_tiled) <
           std::tie(current.addr, current.end, current.stride, current.width,
                    current.height, current.pixel_format, current.is_tiled);
}
} // namespace OpenGL
