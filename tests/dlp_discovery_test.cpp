#include <cassert>
#include <vector>
#include "core/hle/service/dlp/discovery.h"

using namespace Service::DLP;

int main() {
    constexpr std::uint32_t seed = 0xabcdef21;
    std::array<std::vector<std::uint8_t>, 4> packets;
    auto seal = [](auto& data) {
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
    std::array<Frame, 4> frames{packets[3], packets[1], packets[2], m};
    auto ad = DecodeAdvertisement(frames, seed, false);
    assert(ad && ad->title_id == 0x0004000100001200ULL && ad->chunk_size == 0x3ffc0);
    assert(ad->name == u"A" && ad->description == u"あ");
    assert(ad->tiled_icon.front() == 0xfe00 && ad->tiled_icon.back() == 3);
    assert(!DecodeAdvertisement(frames, seed, true));
    assert(!DecodeAdvertisement(frames, seed + 1, false));
    assert(!DecodeAdvertisement(std::span(frames).first(3), seed, false));
    for (size_t i = 0; i < m.size(); ++i) {
        frames[3] = Frame(m).first(i);
        assert(!DecodeAdvertisement(frames, seed, false));
    }
    frames[3] = frames[1];
    assert(!DecodeAdvertisement(frames, seed, false));
    frames[3] = m;
    for (auto offset : {0, 4, 8, 12, 13, 17, 23, 0x3c}) {
        m[offset] ^= 0xff;
        if (offset != 8)
            seal(m);
        assert(!DecodeAdvertisement(frames, seed, false));
        m[offset] ^= 0xff;
        seal(m);
    }
}
