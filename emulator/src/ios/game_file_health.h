// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace Cara::GameFile {
enum class Health { Recognized, Incomplete, Unsupported, Unreadable };

// Check the logical game image provided by OpenRom, never the size of its
// archive. Trimmed cartridges can omit unused partitions and media padding.
template <typename Reader>
Health CheckImage(std::uint64_t size, Reader read) {
    using U64 = std::uint64_t;
    constexpr U64 block = 512;
    std::array<unsigned char, block> h{};
    auto word = [&](unsigned i) { return U64(h[i]) | U64(h[i+1]) << 8; };
    auto dword = [&](unsigned i) { return word(i) | word(i+2) << 16; };
    auto magic = [&](unsigned i, const char* tag) { return std::memcmp(h.data()+i, tag, 4) == 0; };
    if (size < 4) return Health::Incomplete;
    if (!read(0, h.data(), std::min(size, block))) return Health::Unreadable;
    if (magic(0, "3DSX")) {
        if (size < 44) return Health::Incomplete;
        if (word(4) < 32 || dword(28) > dword(24)) return Health::Unsupported;
        // BSS occupies memory only. Three relocation header arrays precede code.
        const U64 minimum = word(4) + 3 * word(6) + dword(16) + dword(20) + dword(24) - dword(28);
        return minimum > size ? Health::Incomplete : Health::Recognized;
    }
    if (magic(0, "\177ELF")) {
        if (size < 52) return Health::Incomplete;
        if (h[4] != 1 || h[5] != 1 || word(18) != 40 || !word(44) || word(42) != 32)
            return Health::Unsupported; // ELF32, little-endian ARM
        const U64 start = dword(28), count = word(44);
        if (start + count * 32 > size) return Health::Incomplete;
        for (U64 i = 0; i < count; ++i) {
            if (!read(start + i*32, h.data(), 32)) return Health::Unreadable;
            if (dword(0) == 1 && dword(4) + dword(16) > size) return Health::Incomplete;
        }
        return Health::Recognized;
    }
    if (size < block) return Health::Incomplete;
    U64 base = 0;
    if (magic(256, "NCSD")) {
        base = dword(0x120) * block;
        if (base + block > size) return Health::Incomplete;
        if (!read(base, h.data(), block)) return Health::Unreadable;
    }
    if (!magic(256, "NCCH") || !dword(0x180) || !dword(0x1a4))
        return Health::Unsupported;
    for (unsigned offset : {0x1a0, 0x1b0}) { // ExeFS, RomFS
        const U64 blocks = dword(offset+4);
        if (blocks && base + block * (dword(offset) + blocks) > size) return Health::Incomplete;
    }
    return Health::Recognized;
}
} // namespace Cara::GameFile
