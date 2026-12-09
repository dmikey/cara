// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pica_metal_captured_vertex_input.h"

#import <Metal/Metal.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <optional>
#include <span>

namespace Cara {

// Original mode leases one page per command. Private packed mode appends
// disjoint command ranges; a page resets only after ALL readers complete.
// All access, including completion polling, is on the renderer owner thread.
class PicaMetalUploadArena {
public:
    struct Range {
        id<MTLBuffer> buffer;
        NSUInteger offset;
        NSUInteger bytes;
    };

    PicaMetalUploadArena(id<MTLDevice> device, NSUInteger page_bytes);
    PicaMetalUploadArena(const PicaMetalUploadArena&) = delete;
    PicaMetalUploadArena& operator=(const PicaMetalUploadArena&) = delete;

    bool Begin(id<MTLCommandBuffer> command);
    std::optional<Range> Copy(std::span<const std::byte> source, NSUInteger alignment);
    id<MTLTexture> Copy2D(std::span<const std::byte> source, MTLPixelFormat format,
                         NSUInteger width, NSUInteger height, NSUInteger source_row_bytes,
                         const CapturedVertexInput* captured = nullptr);
    bool Submit();
    void Cancel();
    bool Failed() const { return failed; }
    std::uint64_t TakeWaitNs() { return std::exchange(wait_ns, 0); }

private:
    struct Page {
        id<MTLBuffer> buffer = nil;
        id<MTLCommandBuffer> command = nil;
        NSUInteger next = 0;
        std::array<id<MTLCommandBuffer>,16> readers{};
        std::size_t reader_count=0;
        std::uint64_t serial=0; // Scheduling hint only, never resource validity.
    };

    std::array<Page, 8> pages{};
    id<MTLDevice> device;
    NSUInteger page_bytes;
    std::size_t next_page = 0;
    Page* active = nullptr;
    bool failed = false;
    std::uint64_t wait_ns = 0;
    id<MTLCommandBuffer> range_command=nil;
    std::array<std::optional<NSUInteger>,8> range_starts{};
    std::uint64_t range_serial=0;
    bool PollRangeReaders(Page& page);
    std::optional<Range> ReservePacked(NSUInteger bytes,NSUInteger alignment);

    std::optional<Range> Reserve(NSUInteger bytes, NSUInteger alignment);
};

} // namespace Cara
