// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <zlib.h>
#include "core/hle/service/dlp/discovery.h"
#include "network/relay_client.h"

namespace Service::DLP {

// Private discovery envelope carried in a bounded local UDS broadcast. The nonce
// belongs to one scan, not a guest identity, password or hardware checksum key.
namespace Nearby {
using Clock = std::chrono::steady_clock;
using Packet = Network::RelayClient::Packet;
using Bytes = Cara::Relay::Bytes;
constexpr std::uint16_t Channels = 0x421; // channels 1, 6, 11
constexpr std::array<std::uint8_t, 4> Magic{'C','D','P',2};
enum ControlType : std::uint8_t {
    Identity = 2, Join, Admit, ReadyCheck, HasCopy, Launch, Received, Leave,
    RequestChild, Unavailable, Encrypted
};
// Set only for an explicitly authorized host running on this emulation worker.
inline thread_local bool share_child = false;
constexpr unsigned PrefixSize = 8;
constexpr unsigned DataOffset = 22;

inline Bytes Prefix(std::uint32_t nonce) {
    Bytes data(Magic.begin(), Magic.end());
    for (int shift = 24; shift >= 0; shift -= 8)
        data.push_back(static_cast<std::uint8_t>(nonce >> shift));
    return data;
}

inline std::optional<Frame> Body(const Packet& packet) {
    const auto& p = packet.payload;
    if (packet.kind != Cara::Relay::Kind::Data || packet.channel != 1 ||
        packet.destination != Cara::Relay::Broadcast || p.size() < DataOffset + PrefixSize ||
        !Cara::Relay::Valid(packet) || Cara::Relay::BE(p,6) != 0x876d || p[15] != 1 ||
        Cara::Relay::BE(p,18) != 0xffff || Cara::Relay::BE(p,20) != 1 ||
        !std::equal(Magic.begin(), Magic.end(), p.begin() + DataOffset))
        return {};
    return Frame(p).subspan(DataOffset);
}

inline Bytes Query(std::uint32_t nonce, std::uint64_t title) {
    auto data = Prefix(nonce);
    for (int shift = 56; shift >= 0; shift -= 8)
        data.push_back(static_cast<std::uint8_t>(title >> shift));
    return data;
}

inline std::optional<AdvertisementPackets> Respond(const Advertisement& ad, Frame query) {
    if (query.size() != PrefixSize + 8 || !std::equal(Magic.begin(), Magic.end(), query.begin()))
        return {};
    const auto title = (std::uint64_t{Detail::Read32(query, 8)} << 32) | Detail::Read32(query, 12);
    const auto nonce = Detail::Read32(query, 4);
    if (!nonce || (title && title != ad.title_id))
        return {};
    auto frames = EncodeAdvertisement(ad, nonce, true);
    if (!frames)
        return {};
    // Cover the complete private packet independently of the guest checksum.
    // This detects accidental corruption. Peer admission remains with Nearby.
    for (auto& frame : *frames) {
        frame.insert(frame.begin(), query.begin(), query.begin() + PrefixSize);
        const auto crc = crc32(0, frame.data(), static_cast<uInt>(frame.size()));
        for (int shift = 24; shift >= 0; shift -= 8)
            frame.push_back(static_cast<std::uint8_t>(crc >> shift));
    }
    return frames;
}

class Scan {
public:
    bool Begin(std::uint32_t epoch, std::uint64_t child) {
        if (!epoch || nonce || child >> 32 != 0x00040001 || (child & 15))
            return false;
        nonce = epoch;
        title = child;
        return true;
    }
    // A Download Play browser has no title until discovery. Keep the
    // title-bound Begin() strict for callers that already know the child.
    bool BeginAny(std::uint32_t epoch) {
        if (!epoch || nonce)
            return false;
        nonce = epoch;
        title = 0;
        return true;
    }
    void Forget() {
        match.reset();
        source = {};
        parts = {};
    }
    bool Active() const { return nonce != 0; }
    void End() { *this = {}; }
    std::optional<Bytes> Poll(Clock::time_point now) {
        if (!Active() || now < next_query)
            return {};
        next_query = now + std::chrono::milliseconds(600);
        if (now >= expires)
            match.reset();
        parts = {};
        source = {};
        return Query(nonce, title);
    }
    bool Accept(Frame data, const Cara::Relay::Mac& sender, Clock::time_point now) {
        if (!Active() || !Cara::Relay::Unicast(sender) ||
            (data.size() != PrefixSize + 4 + 0x300 && data.size() != PrefixSize + 4 + 0x5a8) ||
            !std::equal(Magic.begin(), Magic.end(), data.begin()) ||
            Detail::Read32(data, 4) != nonce || (source != Cara::Relay::Mac{} && sender != source))
            return false;
        const auto payload = data.first(data.size() - 4);
        if (crc32(0, payload.data(), static_cast<uInt>(payload.size())) !=
            Detail::Read32(data, payload.size()))
            return false;
        auto frame = payload.subspan(PrefixSize);
        const auto index = frame[12];
        if (index >= parts.size() || !parts[index].empty())
            return false;
        source = sender;
        parts[index].assign(frame.begin(), frame.end());
        std::array<Frame, 4> views;
        for (unsigned i = 0; i < parts.size(); ++i) {
            if (parts[i].empty())
                return false;
            views[i] = parts[i];
        }
        auto ad = DecodeAdvertisement(views, nonce, true);
        if (!ad || (title && ad->title_id != title))
            return false;
        const bool discovered = !match || now >= expires;
        expires = now + std::chrono::seconds(2);
        match = std::move(ad);
        return discovered;
    }
    const Advertisement* Result(Clock::time_point now) const {
        return match && now < expires ? &*match : nullptr;
    }

private:
    std::uint32_t nonce{};
    std::uint64_t title{};
    Clock::time_point next_query{}, expires{};
    Cara::Relay::Mac source{};
    AdvertisementPackets parts;
    std::optional<Advertisement> match;
};
} // namespace Nearby
} // namespace Service::DLP
