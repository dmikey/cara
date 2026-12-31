// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cassert>
#include <random>
#include <vector>
#include "core/hw/y2r_neon.h"

#if defined(__aarch64__) && defined(__ARM_NEON)
using Tile = std::array<u32, 64>;
using Coefficients = std::array<s16, 8>;

// Keep the scalar hardware shifts separate to check rounding and saturation.
static u32 Reference(int y, int u, int v, const Coefficients& c) {
    const int luma = c[0] * y;
    auto channel = [](int value, int offset) {
        return static_cast<u32>(std::clamp(((value >> 3) + offset + 0x18) >> 5, 0, 255));
    };
    const u32 r = channel(luma + c[1] * v, c[5]);
    const u32 g = channel(luma - c[2] * v - c[3] * u, c[6]);
    const u32 b = channel(luma + c[4] * u, c[7]);
    return (r << 24) | (g << 16) | (b << 8);
}

int main() {
    std::mt19937 rng(0xa5331);
    for (unsigned trial = 0; trial < 4096; ++trial) {
        const unsigned width = 8 * (1 + trial % 128);
        const unsigned rows = 2 * (1 + (trial / 128) % 4);
        const unsigned pad = rng() % 16;
        const unsigned size = width * rows;
        std::vector<u8> y(size + pad), u(size / 4 + pad), v(size / 4 + pad);
        for (auto* plane : {&y, &u, &v}) {
            for (auto& sample : *plane)
                sample = static_cast<u8>(rng());
        }
        Coefficients c{0x100, 0x166, 0xB6, 0x58, 0x1C5, -0x166F, 0x10EE, -0x1C5B};
        if (trial % 3 != 0) {
            for (auto& k : c) {
                const int range = trial % 3 == 1 ? 1024 : 32768;
                k = static_cast<s16>(int(rng() % (2 * range)) - range);
            }
        }
        std::vector<Tile> expected(width / 8 + 2);
        for (auto& tile : expected)
            tile.fill(0x55aa55aa);
        auto actual = expected;
        auto convert = [&](unsigned w, unsigned h) {
            return HW::Y2R::TryConvert420Strip(y.data() + pad, u.data() + pad, v.data() + pad,
                                                actual.data() + 1, w, h, c);
        };
        assert(!convert(width - 1, rows));
        assert(!convert(width, rows - 1));
        assert(!convert(width, 10));
        assert(actual == expected);
        assert(convert(width, rows));
        for (unsigned row = 0; row < rows; ++row) {
            for (unsigned x = 0; x < width; ++x) {
                const unsigned chroma = pad + ((row / 2) * width + x) / 2;
                expected[1 + x / 8][row * 8 + x % 8] =
                    Reference(y[pad + row * width + x], u[chroma], v[chroma], c);
            }
        }
        assert(actual == expected);
    }
}
#else
int main() {
    return 77;
}
#endif
