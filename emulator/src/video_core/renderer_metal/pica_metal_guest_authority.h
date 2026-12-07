// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <functional>
#include <array>
#include <map>
#include <thread>
#include <vector>
#include <boost/icl/interval_set.hpp>
#include "video_core/renderer_metal/pica_metal_guest_writer.h"

namespace Cara {

struct MetalGuestWrite {
    PAddr begin;
    PAddr end;
    MetalGuestWriterRef writer;
};

// Access on the rasterizer lane, after the caller publishes any pending draws.
// Missing intervals are guest RAM. A lease certifies exact bytes, not that
// an entire texture with a matching address is safe to sample.
class MetalGuestAuthority {
public:
    using GuestReader = std::function<bool(PAddr, std::span<u8>)>;

    MetalGuestAuthority() = default;
    ~MetalGuestAuthority();
    MetalGuestAuthority(const MetalGuestAuthority&) = delete;
    MetalGuestAuthority& operator=(const MetalGuestAuthority&) = delete;

    void Publish(std::span<const MetalGuestWrite> writes);
    // Invalidate only the bytes covered by a successful guest overwrite.
    void Invalidate(PAddr begin, PAddr end);
    // Original validation is default. Padding may request call-local sealed
    // graph checks; unsupported provenance retains the entire original loop.
    std::vector<MetalGuestWrite> NativeSegments(PAddr begin, PAddr end,
                                               bool reuse_native_status=false) const;
    // These bytes have already been copied to guest RAM from the current
    // native producer. The producer's lease is still needed for GPU readers.
    std::vector<MetalGuestWrite> UnmaterializedSegments(const MetalGuestWrite& piece) const;
    void MarkMaterialized(PAddr begin, PAddr end);
    // Bounds of the current contiguous producer, including bytes adjacent to
    // a clipped CPU read. A wider export may use only this producer.
    MetalGuestWrite OwningExtent(const MetalGuestWrite& piece) const;

    // The caller owns private scratch and must not expose a failed result to
    // guest RAM. Guest gaps come from the supplied physical-memory reader.
    bool ReadIntoScratch(PAddr begin, std::span<u8> output, const GuestReader& read_guest);
    void RejectSubmittedWrites() noexcept { faulted = true; }

private:
    friend class PicaMetalNativeDrawLane;
    std::uint64_t native_publish_batches=0,native_publish_checks_saved=0;
    struct NativeReadStats {
        std::uint64_t queries=0,batches=0,fallbacks=0,segments=0,roots=0,status_calls=0,saved=0;
    };
    mutable NativeReadStats native_read;
    struct Region {
        PAddr end;
        MetalGuestWriterRef writer;
    };

    // Lane-private, lexical transaction. No token or preparatory writer may
    // escape to guest readers. Nonmovable so publication cannot be replayed
    // through a second live token. Old leases pin resource destruction until
    // after both original publication phases and destination callbacks.
    struct PreparedExact {
        PreparedExact() = default;
        PreparedExact(const PreparedExact&) = delete;
        PreparedExact& operator=(const PreparedExact&) = delete;
        PreparedExact(PreparedExact&&) = delete;
        PreparedExact& operator=(PreparedExact&&) = delete;
        const MetalGuestAuthority* owner = nullptr;
        std::array<MetalGuestWrite, 3> writes{};
        std::array<MetalGuestWriterRef, 3> old_writers{};
        std::array<Region*, 3> nodes{};
        std::size_t count = 0, draw_count = 0, phase = 0;
    };
    struct ExactBounds { PAddr begin, end; };
    bool CanPrepareExactBounds(std::span<const ExactBounds> bounds) const;
    bool PrepareExact(std::span<const MetalGuestWrite> writes,
                      std::size_t draw_count, PreparedExact& token);
    bool ValidateExactBeforeAppend(const PreparedExact& token) const;
    bool ExactStateMatches(const PreparedExact& token) const;
    // Requires a physically committed/tracked command and original native
    // SealNativeWrites first. Applies draw then Display; never seals early.
    void ApplyExactPhase(PreparedExact& token, bool display,
                         std::span<const MetalGuestWrite> original_draw_writes = {});
    void ValidatePublication(std::span<const MetalGuestWrite> writes);

    void CheckLane() const;
    void SplitAt(PAddr position);
    void Replace(PAddr begin, PAddr end, const MetalGuestWriterRef& writer);
    using MaterializedIntervals = boost::icl::interval_set<PAddr>;
    std::map<PAddr, Region> regions;
    MaterializedIntervals materialized;
    const std::thread::id lane = std::this_thread::get_id();
    bool faulted = false;
};

} // namespace Cara
