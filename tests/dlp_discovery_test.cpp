#include <cassert>
#include <vector>
#include "dlp_fixture.h"

using namespace Service::DLP;

int main() {
    constexpr std::uint32_t seed = 0xabcdef21;
    auto packets = Test::MakePackets(seed);
    auto& m = packets[0];
    auto seal = [](auto& data) {
        const auto checksum = Detail::SpectatorChecksum(data, seed);
        for (unsigned i = 0; i < 4; ++i)
            data[8 + i] = checksum >> (24 - 8 * i);
    };
    std::array<Frame, 4> frames{packets[3], packets[1], packets[2], m};
    auto ad = DecodeAdvertisement(frames, seed, false);
    assert(ad && ad->title_id == 0x0004000100001200ULL && ad->chunk_size == 0x3ffc0);
    assert(ad->name == u"A" && ad->description == u"あ");
    assert(ad->tiled_icon.front() == 0xfe00 && ad->tiled_icon.back() == 3);
    assert(EncodeAdvertisement(*ad, seed, false) == packets);
    auto full = *ad;
    full.transfer_size = 0x12345678;
    full.name.assign(63, u'A');
    full.description.assign(127, u'あ');
    for (size_t i = 0; i < full.tiled_icon.size(); ++i)
        full.tiled_icon[i] = static_cast<std::uint16_t>(i * 79);
    auto parts = EncodeAdvertisement(full, seed, true);
    assert(parts);
    auto& v = *parts;
    const std::array<Frame, 4> shuffled{v[2], v[0], v[3], v[1]};
    const auto copy = DecodeAdvertisement(shuffled, seed, true);
    assert(copy && copy->name == full.name && copy->description == full.description);
    assert(copy->transfer_size == full.transfer_size);
    assert(copy->tiled_icon == full.tiled_icon && copy->title_id == full.title_id);
    full.name.push_back(u'a');
    assert(!EncodeAdvertisement(full, seed, true));
    full.name = u"";
    full.description[1] = 0;
    assert(!EncodeAdvertisement(full, seed, true));
    full.description.clear();
    full.title_id = 0x0004000000001200ULL;
    assert(!EncodeAdvertisement(full, seed, true));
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
