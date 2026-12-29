// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace Core::StateFormat {
// The graph shares tracked objects between sections. Bump the corresponding
// revision on any wire change, even when the host build still has the same ABI.
inline constexpr std::array<std::uint8_t, 72> Schema{
    'C','A','R','A','6','4','L','E',
    1, // Boost graph / archive
    1, // timing
    1, // ARM
    1, // services
    1, // filesystem
    1, // LCD and GPU registers
    1, // HLE DSP
    1, // memory
    1, // kernel
    1, // PICA
    1, // movie
};
#if defined(__APPLE__) && defined(__aarch64__)
inline constexpr bool AppleArm64 = true;
#else
inline constexpr bool AppleArm64 = false;
#endif
inline bool Portable(std::uint32_t backend) {
    return AppleArm64 && (backend == 0 || backend == 2);
}
inline bool Compatible(const void* header, std::string_view engine, std::uint32_t backend) {
    const auto* bytes = static_cast<const std::uint8_t*>(header);
    std::uint32_t version, size, origin;
    std::memcpy(&version, bytes + 8, 4);
    std::memcpy(&size, bytes + 12, 4);
    std::memcpy(&origin, bytes + 180, 4);
    if (size != 256) return false;
    if (version == 2)
        return !std::memcmp(bytes, "CARAST02", 8) && Portable(origin) && Portable(backend) &&
               !std::memcmp(bytes + 184, Schema.data(), Schema.size());
    if (version != 1 || std::memcmp(bytes, "CARAST01", 8) || origin != backend) return false;
    const std::string_view writer(reinterpret_cast<const char*>(bytes + 48), 64);
    // Only accept legacy images from the same backend. These two exact
    // 64-bit Apple writer revisions passed the counter migration fixture.
    if (writer == engine) return true;
#ifdef CARA_PRE_V2_FINGERPRINT
    if (writer == CARA_PRE_V2_FINGERPRINT) return true;
#endif
    if (!Portable(backend)) return false;
    return (origin == 2 && writer == "9c673c11e98bdc4bfe54370625c43fadb8057d4c15e1553b8c0b911353498105") ||
           (origin == 0 && writer == "0a6e394562fb41b9030d86bdad8d138abc6bc66a7d8857b80cb08c2d592c7fbb");
}
} // namespace Core::StateFormat
