// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include "common/common_types.h"

namespace Cara {
// Conservative lifetime history, not a RAM version or current-ownership cache.
// Bits never clear. Only a zero bit proves no GPU publication has touched a page.
class MetalAuthorityPageFilter {
public:
    static_assert(sizeof(PAddr) == 4);
    void Published(PAddr begin, PAddr end) {
        if (begin >= end) return;
        const auto first = begin >> PageShift, last = (end - 1) >> PageShift;
        const auto first_word = first / WordBits, last_word = last / WordBits;
        for (auto word = first_word; word <= last_word; ++word) {
            const auto low = word == first_word ? first % WordBits : 0;
            const auto high = word == last_word ? last % WordBits : WordBits - 1;
            words[word] |= (All << low) & (All >> (WordBits - 1 - high));
        }
    }
    bool NeverPublished(PAddr begin, PAddr end) const {
        if (begin >= end) return false;
        const auto first = begin >> PageShift, last = (end - 1) >> PageShift;
        // Multi-word ranges retain the original interval lookup: the hint must
        // not replace a logarithmic lookup with a long bitmap scan.
        if (first / WordBits != last / WordBits) return false;
        const auto mask = (All << (first % WordBits)) &
                          (All >> (WordBits - 1 - last % WordBits));
        return (words[first / WordBits] & mask) == 0;
    }
private:
    static constexpr unsigned PageShift = 12, WordBits = 64;
    static constexpr std::uint64_t All = std::numeric_limits<std::uint64_t>::max();
    std::array<std::uint64_t, (std::uint64_t{1} << (32 - PageShift)) / WordBits> words{};
};
} // namespace Cara
