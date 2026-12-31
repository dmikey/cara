// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#include <array>
#include <cstring>
#include "common/common_types.h"

namespace HW::Y2R {

// Four chroma samples cover two rows of eight pixels. Read exactly four bytes
// so the final tile cannot access memory beyond the chroma plane.
inline int16x4_t LoadChroma(const u8* data) {
    std::array<u8, 8> bytes{};
    std::memcpy(bytes.data(), data, 4);
    return vget_low_s16(vreinterpretq_s16_u16(vmovl_u8(vld1_u8(bytes.data()))));
}

inline bool TryConvert420Strip(const u8* input_Y, const u8* input_U, const u8* input_V,
                               std::array<u32, 64> output[], unsigned width, unsigned height,
                               const std::array<s16, 8>& c) {
    // A partial final pair of rows must stay on the existing scalar path.
    if (width % 8 != 0 || height % 2 != 0 || height > 8)
        return false;

    // For arithmetic shifts, ((p >> 3) + b) >> 5 equals (p + 8*b) >> 8.
    // Three products of an s16 and a byte plus the bias fit in s32.
    const auto bias = [](s16 offset) { return vdupq_n_s32((offset + 0x18) * 8); };
    const auto channel = [](int32x4_t luma, int32x4_t chroma) {
        const auto rgb = vshrq_n_s32(vaddq_s32(luma, chroma), 8);
        return vreinterpretq_u32_s32(vminq_s32(vmaxq_s32(rgb, vdupq_n_s32(0)), vdupq_n_s32(255)));
    };
    for (unsigned y = 0; y < height; y += 2) {
        for (unsigned x = 0; x < width; x += 8) {
            const unsigned index = ((y / 2) * width + x) / 2;
            const auto u = LoadChroma(input_U + index);
            const auto v = LoadChroma(input_V + index);
            const auto r = vmlal_n_s16(bias(c[5]), v, c[1]);
            const auto g = vmlsl_n_s16(vmlsl_n_s16(bias(c[6]), v, c[2]), u, c[3]);
            const auto b = vmlal_n_s16(bias(c[7]), u, c[4]);
            const auto pack = [&](int16x4_t ys) {
                const auto luma = vmull_n_s16(ys, c[0]);
                return vorrq_u32(vshlq_n_u32(channel(luma, r), 24),
                                 vorrq_u32(vshlq_n_u32(channel(luma, g), 16),
                                           vshlq_n_u32(channel(luma, b), 8)));
            };
            for (unsigned row = y; row < y + 2; ++row) {
                const auto ys = vreinterpretq_s16_u16(vmovl_u8(vld1_u8(input_Y + row * width + x)));
                auto* dst = output[x / 8].data() + row * 8;
                // Separate even/odd luma so each lane uses its own chroma sample.
                const auto lo = vget_low_s16(ys);
                const auto hi = vget_high_s16(ys);
                const uint32x4x2_t pixels{{pack(vuzp1_s16(lo, hi)), pack(vuzp2_s16(lo, hi))}};
                vst2q_u32(dst, pixels);
            }
        }
    }
    return true;
}

} // namespace HW::Y2R
#endif
