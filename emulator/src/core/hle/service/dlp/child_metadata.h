// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <span>
#include "discovery.h"

namespace Service::DLP {
struct ChildRange {
    std::uint64_t offset{}, length{};
    bool encrypted{};
};

// Read only the directory, package header, title ID and SMDH. This is discovery,
// never permission to install or execute a child. Support the single-child layout.
template <class Reader>
std::optional<Advertisement> ReadChildMetadata(Reader& reader, std::uint64_t parent,
                                               unsigned language, ChildRange* range = nullptr) {
    if (range)
        *range = {};
    using Byte = std::uint8_t;
    using Offset = std::uint64_t;
    const Offset size = reader.GetSize();
    const auto read = [&](Offset pos, std::span<Byte> bytes) {
        return pos <= size && bytes.size() <= size - pos &&
               reader.ReadFile(pos, bytes.size(), bytes.data()) == bytes.size();
    };
    const auto le16 = [](Frame buf, size_t i) -> std::uint16_t {
        return buf[i] | (buf[i + 1] << 8);
    };
    const auto le32 = [&](Frame buf, size_t i) -> Offset {
        return le16(buf, i) | (Offset{le16(buf, i + 2)} << 16);
    };
    const auto align = [](Offset n) { return (n + 63) & ~Offset{63}; };
    std::array<Byte, 40> header{};
    std::array<Byte, 24> root{};
    std::array<Byte, 72> entry{};
    if ((parent >> 32) != 0x00040000 || (parent & 15) || !read(0, header) ||
        le32(header, 0) != header.size() || le32(header, 16) < root.size() ||
        !read(le32(header, 12), root) || le32(root, 12) != 0 ||
        le32(header, 32) != entry.size() || !read(le32(header, 28), entry) ||
        le32(entry, 0) != 0 || le32(entry, 4) != 0xffffffff || le32(entry, 28) != 40 ||
        le32(entry, 12) != 0 || le32(entry, 20) != 0)
        return std::nullopt;
    const Offset child = 0x0004000100000000ULL | (parent & 0xffffffff);
    constexpr char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 20; ++i) {
        const char expected = i < 16 ? hex[(child >> (60 - 4 * i)) & 15] : ".cia"[i - 16];
        const auto ch = le16(entry, 32 + 2 * i);
        if ((ch >= 'A' && ch <= 'F' ? ch + 32 : ch) != expected)
            return std::nullopt;
    }
    const Offset base = le32(header, 36) + le32(entry, 8);
    const Offset length = le32(entry, 16);
    std::array<Byte, 32> cia{};
    if (base < le32(header, 28) + entry.size() || base > size || length > size - base ||
        length < cia.size() || !read(base, cia) || le32(cia, 0) != 0x2020 ||
        le32(cia, 20) != 0x3ac0 || le32(cia, 28) || !le32(cia, 24))
        return std::nullopt;
    const auto tmd = align(le32(cia, 0)) + align(le32(cia, 8)) + align(le32(cia, 12));
    const auto meta = tmd + align(le32(cia, 16)) + align(le32(cia, 24));
    std::array<Byte, 0x194> info{};
    std::array<Byte, 0x36c0> icon{};
    if (meta + le32(cia, 20) != length || le32(cia, 16) < info.size() ||
        !read(base + tmd, info) || Detail::Read32(info, 0) != 0x10004 ||
        Detail::Read32(info, 0x18c) != child >> 32 ||
        Detail::Read32(info, 0x190) != (child & 0xffffffff) ||
        !read(base + meta + 0x400, icon) || Detail::Read32(icon, 0) != 0x534d4448)
        return std::nullopt;
    Advertisement ad{};
    ad.title_id = child;
    ad.chunk_size = 182 * 1440;
    ad.transfer_size = static_cast<std::uint32_t>(meta);
    const auto title = [&](unsigned lang) {
        const auto start = 8 + 0x200 * lang;
        const auto text = [&](size_t pos, size_t limit) {
            std::u16string result;
            for (size_t i = 0; i < limit; ++i) {
                const auto ch = le16(icon, pos + 2 * i);
                if (!ch)
                    break;
                result.push_back(ch);
            }
            return result;
        };
        ad.name = text(start, 63);
        ad.description = text(start + 128, 127);
    };
    title(language < 16 ? language : 1);
    if (ad.name.empty())
        title(1);
    if (ad.name.empty())
        return std::nullopt;
    for (size_t i = 0; i < ad.tiled_icon.size(); ++i)
        ad.tiled_icon[i] = le16(icon, 0x24c0 + 2 * i);
    if (range) {
        // RSA-2048 TMD: one content record, with the encrypted bit in its type.
        std::array<Byte, 2> count{}, type{};
        if (le32(cia, 16) < 0xb34 || !read(base + tmd + 0x1de, count) ||
            count[0] != 0 || count[1] != 1 || !read(base + tmd + 0xb0a, type))
            return std::nullopt;
        *range = {base, length, (type[1] & 1) != 0};
    }
    return ad;
}
} // namespace Service::DLP
