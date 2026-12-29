// Licensed under GPLv2 or any later version.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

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
    std::uint32_t transfer_size = 0; // Informational only. Never allocate from a peer size.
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
    result.transfer_size = Read32(metadata, 8);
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

using AdvertisementPackets = std::array<std::vector<std::uint8_t>, 4>;

// Cara-to-Cara discovery only. No update payload or installation instructions.
// Use the child application's metadata, never the parent game's program ID.
inline std::optional<AdvertisementPackets> EncodeAdvertisement(const Advertisement& ad,
                                                              std::uint32_t seed, bool state) {
    if ((ad.title_id >> 32) != 0x00040001 || (ad.title_id & 15) || !ad.chunk_size ||
        ad.name.size() > 63 || ad.description.size() > 127 ||
        ad.name.find(u'\0') != std::u16string::npos ||
        ad.description.find(u'\0') != std::u16string::npos)
        return std::nullopt;

    AdvertisementPackets packets;
    size_t pixel = 0;
    for (size_t i = 0; i < packets.size(); ++i) {
        auto& bytes = packets[i];
        bytes.resize(i == 0 ? 0x300 : 0x5a8);
        const auto write16 = [&](size_t at, std::uint16_t value) {
            bytes[at] = static_cast<std::uint8_t>(value >> 8);
            bytes[at + 1] = static_cast<std::uint8_t>(value);
        };
        const auto write32 = [&](size_t at, std::uint32_t value) {
            write16(at, static_cast<std::uint16_t>(value >> 16));
            write16(at + 2, static_cast<std::uint16_t>(value));
        };
        bytes[0] = 1;
        write16(4, static_cast<std::uint16_t>(bytes.size()));
        bytes[12] = static_cast<std::uint8_t>(i);
        bytes[13] = static_cast<std::uint8_t>(packets.size());
        bytes[14] = state;
        if (i == 0) {
            write32(0x10, static_cast<std::uint32_t>(ad.title_id >> 32));
            write32(0x14, static_cast<std::uint32_t>(ad.title_id));
            write32(0x18, ad.transfer_size);
            write32(0x1c, ad.chunk_size);
            for (size_t j = 0; j < ad.name.size(); ++j)
                write16(0x40 + 2 * j, ad.name[j]);
            for (size_t j = 0; j < ad.description.size(); ++j)
                write16(0xc0 + 2 * j, ad.description[j]);
        }
        const size_t start = i == 0 ? 0x1c0 : 16;
        const size_t end = i == 0 ? start + 0x138 : bytes.size();
        for (size_t at = start; at < end; at += 2)
            write16(at, ad.tiled_icon[pixel++]);
        write32(8, Detail::SpectatorChecksum(bytes, seed));
    }
    return packets;
}

} // namespace Service::DLP
