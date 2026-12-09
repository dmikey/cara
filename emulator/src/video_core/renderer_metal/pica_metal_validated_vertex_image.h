// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
namespace Pica { struct State; }
namespace Cara {
struct PicaMetalPackedInputs;
// Owned, immutable raw-capture image. Only CaptureMetalRawIndices can certify
// the zero-filled complement after ALL authoritative reads have succeeded.
// Texture reuse still compares every populated byte. This is not a guest-page
// revision, pointer-only cache key, or permission to skip a guest memory read.
class ValidatedVertexImage {
public:
    struct Range {
        std::size_t offset, size;
        bool operator==(const Range&) const = default;
    };
    std::span<const std::byte> Bytes() const { return std::as_bytes(std::span(data)); }
    std::span<const Range> Coverage() const { return coverage; }
    bool Matches(std::span<const std::byte> source) const {
        return source.data() == Bytes().data() && source.size() == Bytes().size();
    }
    bool SameCoverage(std::span<const Range> other) const {
        return std::ranges::equal(coverage, other);
    }
    std::size_t PopulatedBytes() const {
        std::size_t n = 0;
        for (const auto& r : coverage) n += r.size;
        return n;
    }
    bool EqualPopulated(std::span<const std::byte> previous) const {
        if (previous.size() != Bytes().size()) return false;
        for (const auto& r : coverage)
            if (std::memcmp(previous.data()+r.offset, Bytes().data()+r.offset, r.size))
                return false;
        return true;
    }
private:
    friend std::optional<PicaMetalPackedInputs> CaptureMetalRawIndices(
        const Pica::State&, bool, u16, const MetalGuestAuthority::GuestReader&,
        PicaMetalPackedInputs*);
#ifdef CARA_VERTEX_IMAGE_TEST_ACCESS
    friend struct ValidatedVertexImageTestAccess;
#endif
    ValidatedVertexImage(std::vector<u8>&& bytes, std::vector<Range>&& ranges)
        : data(std::move(bytes)), coverage(std::move(ranges)) {
        if (data.empty() || coverage.empty())
            throw std::invalid_argument("Empty validated vertex image");
        std::size_t end = 0;
        for (const auto& r : coverage) {
            if (!r.size || r.offset < end || r.offset > data.size() ||
                r.size > data.size()-r.offset)
                throw std::invalid_argument("Invalid validated vertex coverage");
            end = r.offset+r.size;
        }
    }
    // Objects are initially constructed non-const and exposed only as const.
    // Reclaim only the SOLE owning lease; any draw/deferred reader prevents it.
    // The caller also holds the existing exclusive BindingStorage lease.
    static bool Reclaim(std::shared_ptr<const ValidatedVertexImage>& image,
                        std::vector<u8>& out) {
        if (!image || image.use_count()!=1 || !out.empty()) return false;
        auto sole = std::const_pointer_cast<ValidatedVertexImage>(std::move(image));
        out.swap(sole->data);
        return true;
    }
    std::vector<u8> data;
    std::vector<Range> coverage;
};
} // namespace Cara
