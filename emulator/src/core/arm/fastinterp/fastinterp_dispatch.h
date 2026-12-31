// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace Core::FastInterp {

// AArch64 instructions are four bytes wide. Encode only complete, aligned
// tables. A zero base keeps the entire CPU on ordinary indexed dispatch.
template <std::size_t N>
struct HandlerOffsets {
    std::uintptr_t base{};
    std::array<std::uint16_t, N> words{};

    static constexpr HandlerOffsets Build(const std::array<std::uintptr_t, N>& addresses) {
        static_assert(N > 0);
        const auto low = *std::min_element(addresses.begin(), addresses.end());
        HandlerOffsets result{};
        for (std::size_t i = 0; i < N; ++i) {
            const auto delta = addresses[i] - low;
            if (!low || addresses[i] % 4 || delta / 4 > std::numeric_limits<std::uint16_t>::max())
                return {};
            result.words[i] = static_cast<std::uint16_t>(delta / 4);
        }
        result.base = low;
        return result;
    }
};

} // namespace Core::FastInterp
