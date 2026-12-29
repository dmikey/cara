// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vector>
#include "core/hle/service/dlp/discovery.h"

namespace Service::DLP::Test {
inline auto MakePackets(std::uint32_t seed) {
    std::array<std::vector<std::uint8_t>, 4> packets;
    auto seal = [seed](auto& data) {
        const auto checksum = Detail::SpectatorChecksum(data, seed);
        for (unsigned i = 0; i < 4; ++i)
            data[8 + i] = checksum >> (24 - 8 * i);
    };
    for (unsigned i = 0; i < 4; ++i) {
        auto& data = packets[i];
        data.resize(i ? 0x5a8 : 0x300);
        data[0] = 1;
        data[4] = data.size() >> 8;
        data[5] = data.size() & 255;
        data[12] = i;
        data[13] = 4;
        data.back() = i;
        seal(data);
    }
    auto& m = packets[0];
    m[17] = 4;
    m[19] = 1;
    m[22] = 0x12;
    m[29] = 3;
    m[30] = 0xff;
    m[31] = 0xc0;
    m[0x41] = 'A';
    m[0xc0] = 0x30;
    m[0xc1] = 0x42;
    m[0x1c0] = 0xfe;
    seal(m);
    return packets;
}
} // namespace Service::DLP::Test
