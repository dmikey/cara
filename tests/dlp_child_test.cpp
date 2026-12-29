// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include "core/hle/service/dlp/child_metadata.h"

namespace {
struct Memory {
    std::vector<std::uint8_t> bytes;
    size_t GetSize() const { return bytes.size(); }
    size_t ReadFile(size_t pos, size_t count, std::uint8_t* out) const {
        assert(pos <= bytes.size() && count <= bytes.size() - pos);
        std::copy_n(bytes.data() + pos, count, out);
        return count;
    }
};
}

int main() {
    constexpr size_t base = 160;
    constexpr size_t tmd = base + 0x2dc0;
    constexpr size_t icon = base + 0x3900 + 0x40 + 0x400;
    constexpr size_t length = icon + 0x36c0 - base;
    constexpr std::uint64_t parent = 0x0004000000012300ULL;
    Memory rom{std::vector<std::uint8_t>(base + length)};
    auto put = [&](size_t pos, std::uint32_t n) {
        for (unsigned j = 0; j < 4; ++j)
            rom.bytes[pos + j] = static_cast<std::uint8_t>(n >> (8 * j));
    };
    put(0, 40);
    put(12, 52);
    put(16, 24);
    put(28, 88);
    put(32, 72);
    put(36, base);
    put(92, 0xffffffff);
    put(104, length);
    put(116, 40);
    for (size_t i = 0; i < 20; ++i)
        rom.bytes[120 + i * 2] = "0004000100012300.cia"[i];
    put(base, 0x2020);
    put(base + 8, 0xa00);
    put(base + 12, 0x350);
    put(base + 16, 0xb34);
    put(base + 20, 0x3ac0);
    put(base + 24, 64);
    put(tmd, 0x04000100);
    put(tmd + 0x18c, 0x01000400);
    put(tmd + 0x190, 0x00230100);
    put(icon, 0x48444d53);
    put(icon + 8 + 512, 'A');
    put(icon + 0x24c0, 0xabcdef01);
    auto read = [&] { return Service::DLP::ReadChildMetadata(rom, parent, 99); };
    const auto child = read();
    assert(child && child->name == u"A" && child->transfer_size == 0x3940);
    assert(child->tiled_icon.front() == 0xef01 && child->title_id == 0x0004000100012300ULL);
    Service::DLP::ChildRange range{};
    assert(!Service::DLP::ReadChildMetadata(rom, parent, 1, &range));
    rom.bytes[tmd + 0x1df] = 1;
    assert(Service::DLP::ReadChildMetadata(rom, parent, 1, &range));
    assert(range.offset == base && range.length == length && !range.encrypted);
    rom.bytes[tmd + 0xb0b] = 1;
    assert(Service::DLP::ReadChildMetadata(rom, parent, 1, &range) && range.encrypted);
    rom.bytes[tmd + 0x1df] = 2;
    assert(!Service::DLP::ReadChildMetadata(rom, parent, 1, &range) && !range.length);
    assert(!Service::DLP::ReadChildMetadata(rom, parent + 16, 1));
    for (size_t pos : std::array<size_t, 13>{0, 64, 88, 104, 116, 120, base,
                                              base + 20, base + 28, tmd, tmd + 0x190,
                                              icon, icon + 520}) {
        const auto before = rom.bytes[pos];
        rom.bytes[pos] = before == 0 ? 0xff : 0;
        assert(!read());
        rom.bytes[pos] = before;
    }
    for (size_t n = rom.GetSize(); n-- > 0;) {
        rom.bytes.resize(n);
        assert(!read());
    }
}
