// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#if defined(__aarch64__) && defined(__ARM_NEON)
#include <arm_neon.h>
#endif

namespace Cara {
// Equality only: every compared byte, including padding, remains significant.
// Unaligned inputs are accepted; no vector load crosses the supplied bounds.
inline bool ExactMetalTextureBytesEqual(const void* first, const void* second, std::size_t size) {
    if (!size || first == second)
        return true;
    auto* a = static_cast<const std::uint8_t*>(first);
    auto* b = static_cast<const std::uint8_t*>(second);
#if defined(__aarch64__) && defined(__ARM_NEON)
    while (size >= 256) {
        auto x0 = vdupq_n_u8(0), x1 = x0, x2 = x0, x3 = x0;
        for (std::size_t offset = 0; offset < 256; offset += 64) {
            x0 = vorrq_u8(x0, veorq_u8(vld1q_u8(a + offset), vld1q_u8(b + offset)));
            x1 = vorrq_u8(x1, veorq_u8(vld1q_u8(a + offset + 16), vld1q_u8(b + offset + 16)));
            x2 = vorrq_u8(x2, veorq_u8(vld1q_u8(a + offset + 32), vld1q_u8(b + offset + 32)));
            x3 = vorrq_u8(x3, veorq_u8(vld1q_u8(a + offset + 48), vld1q_u8(b + offset + 48)));
        }
        if (vmaxvq_u8(vorrq_u8(vorrq_u8(x0, x1), vorrq_u8(x2, x3))))
            return false;
        a += 256;
        b += 256;
        size -= 256;
    }
#endif
    return !size || std::memcmp(a, b, size) == 0;
}
} // namespace Cara
