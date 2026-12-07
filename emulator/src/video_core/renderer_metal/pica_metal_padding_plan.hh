// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "video_core/renderer_metal/pica_transfer_plan.h"

namespace Cara::MetalTransfer {
struct PreservedPaddingPlan {
    GuestInterval full_source;
    Rows old_rows;
    Rows payload_rows;
    std::uint32_t payload_to;
    std::uint64_t old_bytes, payload_bytes;
    bool original_pages_cover_full_source;
};

// The source consists of a preserved row prefix followed by original copy
// payload, for every row. No title/address/row-count specialization.
inline constexpr std::optional<PreservedPaddingPlan> PlanPreservedPadding(
    GuestInterval source, Rows payload, std::uint32_t page_size) {
    constexpr std::uint64_t MaxBytes = 16u * 1024u * 1024u;
    constexpr std::uint32_t MaxRows = 4096;
    if (!source.begin || source.begin >= source.end || source.Size() > MaxBytes ||
        !page_size || (page_size & (page_size-1)) ||
        payload.count < 2 || payload.count > MaxRows || !payload.width_bytes ||
        payload.width_bytes >= payload.stride_bytes ||
        ((source.begin | source.end | payload.width_bytes | payload.stride_bytes) & 3u))
        return std::nullopt;
    const auto gap = payload.stride_bytes - payload.width_bytes;
    const std::uint64_t full_bytes = std::uint64_t{payload.count} * payload.stride_bytes;
    const std::uint64_t payload_footprint = std::uint64_t{payload.count-1} *
        payload.stride_bytes + payload.width_bytes;
    if (full_bytes != source.Size() || std::uint64_t{source.begin}+gap != payload.footprint.begin ||
        payload.footprint.end != source.end ||
        payload.footprint.begin >= payload.footprint.end ||
        payload_footprint != payload.footprint.Size())
        return std::nullopt;
    const Rows old{{source.begin,source.end-payload.width_bytes},gap,payload.stride_bytes,payload.count};
    // Prove every newly owned page was already marked by a payload notice.
    // Rows and pages increase monotonically: O(rows+pages), not per-byte work.
    bool covered = true;
    std::uint32_t row = 0;
    for (std::uint64_t page = source.begin & ~std::uint64_t(page_size-1);
         page < source.end; page += page_size) {
        while (row < payload.count && payload.Stripe(row).end <= page) ++row;
        if (row == payload.count || payload.Stripe(row).begin >= page+page_size) {
            covered = false; break;
        }
    }
    return PreservedPaddingPlan{source,old,payload,gap,
        std::uint64_t{payload.count}*gap,std::uint64_t{payload.count}*payload.width_bytes,covered};
}
} // namespace Cara::MetalTransfer
