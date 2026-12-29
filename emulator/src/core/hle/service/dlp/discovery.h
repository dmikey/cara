// Licensed under GPLv2 or any later version.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

namespace Service::DLP {

// https://www.3dbrew.org/wiki/Download_Play
// UDS spectator channel 1. The transport must group packets by host and scan epoch.
// The checksum seed is supplied as a big-endian numeric value by the session owner.
using Frame = std::span<const std::uint8_t>;

struct Advertisement {
    std::uint64_t title_id;
    std::uint32_t chunk_size;
    std::u16string name;
    std::u16string description;
    std::array<std::uint16_t, 48 * 48> tiled_icon;
};

namespace Detail {
inline std::uint16_t Read16(Frame data, size_t offset) {
    return (data[offset] << 8) | data[offset + 1];
}

inline std::uint32_t Read32(Frame data, size_t offset) {
    return (std::uint32_t{Read16(data, offset)} << 16) | Read16(data, offset + 2);
}

// All four supported spectator frames are word-aligned. Skip the checksum field.
inline std::uint32_t SpectatorChecksum(Frame data, std::uint32_t seed) {
    std::uint32_t sum = 0;
    for (size_t i = 0; i + 4 <= data.size(); i += 4) {
        if (i != 8)
            sum += Read32(data, i);
    }
    const auto shift = 4 + ((seed >> 8) & 15);
    for (unsigned n = 2 + (seed & 7); n; --n)
        sum = ((sum << shift) | (sum >> shift)) ^ seed;
    return sum;
}

inline std::u16string ReadString(Frame data, size_t offset, size_t limit) {
    std::u16string result;
    for (size_t i = 0; i < limit; ++i) {
        const auto ch = Read16(data, offset + 2 * i);
        if (!ch)
            break;
        result.push_back(static_cast<char16_t>(ch));
    }
    return result;
}
} // namespace Detail

// Reject incomplete advertisements and those carrying system updates. Never expose
// a partial icon or use an advertised chunk size as an allocation request.
inline std::optional<Advertisement> DecodeAdvertisement(std::span<const Frame> frames,
                                                       std::uint32_t seed, bool state) {
    using namespace Detail;
    std::array<Frame, 4> ordered{};
    if (frames.size() != ordered.size())
        return std::nullopt;
    for (const auto frame : frames) {
        if (frame.size() < 16 || frame[0] != 1 || frame[13] != ordered.size() ||
            (frame[14] != 0) != state)
            return std::nullopt;
        const auto id = frame[12];
        if (id >= ordered.size() || !ordered[id].empty() ||
            frame.size() != (id == 0 ? 0x300 : 0x5a8) || Read16(frame, 4) != frame.size() ||
            Read32(frame, 8) != SpectatorChecksum(frame, seed))
            return std::nullopt;
        ordered[id] = frame.subspan(16);
    }

    const auto metadata = ordered[0];
    const auto high = Read32(metadata, 0);
    const auto low = Read32(metadata, 4);
    const auto chunk_size = Read32(metadata, 12);
    if (high != 0x00040001 || (low & 15) || !chunk_size || Read32(metadata, 0x2c) > 0x02000000)
        return std::nullopt;

    Advertisement result{};
    result.title_id = (std::uint64_t{high} << 32) | low;
    result.chunk_size = chunk_size;
    result.name = ReadString(metadata, 0x30, 63);
    result.description = ReadString(metadata, 0xb0, 127);
    ordered[0] = metadata.subspan(0x1b0, 0x138);
    static_assert(0x138 + 3 * 0x598 == 48 * 48 * 2);
    size_t pixel = 0;
    for (const auto payload : ordered)
        for (size_t i = 0; i < payload.size(); i += 2)
            result.tiled_icon[pixel++] = Read16(payload, i);
    return result;
}

} // namespace Service::DLP
