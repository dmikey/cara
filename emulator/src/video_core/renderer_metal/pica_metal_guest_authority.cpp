// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
#include "common/logging/log.h"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include <array>
#include <limits>

#include <algorithm>
#include <cstdlib>
#include <string_view>
#include <iterator>
#include <limits>
#include <stdexcept>

namespace Cara {

MetalGuestAuthority::~MetalGuestAuthority() {
    if(NativePublishLedgerEnabled())
        LOG_INFO(Render_OpenGL,"Metal native Publish ledger batches={} original_status_calls_saved={}",
                 native_publish_batches,native_publish_checks_saved);
}

void MetalGuestAuthority::CheckLane() const {
    if (std::this_thread::get_id() != lane)
        throw std::logic_error("Metal guest authority accessed outside its rasterizer lane");
    if (faulted)
        throw std::runtime_error("Metal guest write authority cannot resume after a fault");
}

void MetalGuestAuthority::SplitAt(PAddr position) {
    const auto next = regions.upper_bound(position);
    if (next == regions.begin())
        return;
    const auto containing = std::prev(next);
    if (position <= containing->first || position >= containing->second.end)
        return;
    regions.emplace_hint(next, position, containing->second);
    containing->second.end = position;
}

void MetalGuestAuthority::Replace(PAddr begin, PAddr end, const MetalGuestWriterRef& writer) {
    if (!materialized.empty())
        materialized.subtract(MaterializedIntervals::interval_type::right_open(begin, end));
    SplitAt(begin);
    SplitAt(end);
    const auto next = regions.erase(regions.lower_bound(begin), regions.lower_bound(end));
    if (!writer)
        return;

    // Join only identical leases, never merely matching addresses or formats.
    const auto previous = next == regions.begin() ? regions.end() : std::prev(next);
    const bool join_left = previous != regions.end() && previous->second.end == begin &&
                           previous->second.writer == writer;
    const bool join_right = next != regions.end() && next->first == end &&
                            next->second.writer == writer;
    const PAddr last = join_right ? next->second.end : end;
    if (join_left) {
        previous->second.end = last;
    } else {
        regions.emplace_hint(next, begin, Region{last, writer});
    }
    if (join_right)
        regions.erase(next);
}

void MetalGuestAuthority::Publish(std::span<const MetalGuestWrite> writes) {
    NativeMetalCost::Scope cost(NativeMetalCost::AuthorityPublishHost);
    CheckLane();
    // A committed producer cannot be replayed after a failed publication.
    faulted = true;
    static const bool reuse_coverage = [] {
        const auto* value = std::getenv("CARA_METAL_REUSE_PUBLICATION_COVERAGE");
        return value && std::string_view(value) == "1";
    }();
    std::array<const MetalGuestWriter*,32> native_roots{};
    std::size_t native_count=0;
    const bool native_batch=NativePublishLedgerEnabled() &&
        CollectNativePublishRoots<MetalGuestWriter>(writes.size(),native_roots,native_count,
            [&](std::size_t i){return writes[i].writer.get();},
            [](const MetalGuestWriter* writer){return writer->NativePublishProof();}) &&
        native_count<=writes.size()/2 && writes.size()>2*native_count;
    if(native_batch)for(std::size_t i=0;i<native_count;++i)
        if(native_roots[i]->Status()==MetalGuestWriteStatus::Failed)
            throw std::runtime_error("Invalid sealed native Metal guest write");
    const MetalGuestWriter* previous=nullptr;
    std::optional<MetalPublicationCoverage> coverage;
    for (const auto& write : writes) {
        if (write.begin >= write.end || !write.writer)
            throw std::runtime_error("Invalid committed Metal guest write");
        if (reuse_coverage && write.writer.get()!=previous) {
            previous=write.writer.get();
            coverage=previous->PublicationCoverage();
        }
        const bool covered=reuse_coverage && coverage
            ? write.begin>=coverage->begin && write.end<=coverage->end
            : write.writer->Covers(write.begin,write.end);
        if (!covered || (!native_batch && write.writer->Status()==MetalGuestWriteStatus::Failed))
            throw std::runtime_error("Invalid committed Metal guest write");
    }
    if(native_batch)for(std::size_t i=0;i<native_count;++i)
        if(native_roots[i]->Status()==MetalGuestWriteStatus::Failed)
            throw std::runtime_error("Sealed native Metal write failed during publication");
    if(native_batch) {
        const auto saved=static_cast<std::uint64_t>(writes.size()-2*native_count);
        if(native_publish_batches==std::numeric_limits<std::uint64_t>::max() ||
           saved>std::numeric_limits<std::uint64_t>::max()-native_publish_checks_saved)
            throw std::runtime_error("Native Publish ledger witness exhausted");
        ++native_publish_batches;native_publish_checks_saved+=saved;
        // Explicit benchmark CSV witnesses do not depend on logger/destructor lifetime.
        NativeMetalCost::Count(NativeMetalCost::NativePublishBatches, 1);
        NativeMetalCost::Count(NativeMetalCost::NativePublishStatusCallsSaved, saved);
    }
    static const bool reuse_exact = [] {
        const char* value = std::getenv("CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS");
        return value && std::string_view(value) == "1";
    }();
    if (reuse_exact && !writes.empty()) {
        auto position = regions.end();
        for (const auto& write : writes) {
            if (position != regions.end() && position->second.end <= write.begin)
                ++position; // One untouched interval may separate the stripes.
            if (position == regions.end() || position->first != write.begin)
                position = regions.lower_bound(write.begin);
            if (position != regions.end() && position->first == write.begin &&
                position->second.end == write.end) {
                const auto next = std::next(position);
                const auto previous = position == regions.begin() ? regions.end()
                                                                   : std::prev(position);
                const bool joins_left = previous != regions.end() &&
                    previous->second.end == write.begin && previous->second.writer == write.writer;
                const bool joins_right = next != regions.end() &&
                    next->first == write.end && next->second.writer == write.writer;
                if (!joins_left && !joins_right) {
                    // Reuse the existing node, including its key and exact byte bounds.
                    if (!materialized.empty())
                        materialized.subtract(
                            MaterializedIntervals::interval_type::right_open(write.begin, write.end));
                    position->second.writer = write.writer;
                    position = next;
                    continue;
                }
            }
            Replace(write.begin, write.end, write.writer);
            // Replace can erase or join either neighbour. Invalidate the cursor.
            position = regions.end();
        }
    } else {
        for (const auto& write : writes)
            Replace(write.begin, write.end, write.writer);
    }
    faulted = false;
}

void MetalGuestAuthority::Invalidate(PAddr begin, PAddr end) {
    CheckLane();
    if (begin > end)
        throw std::invalid_argument("Invalid guest overwrite interval");
    if (begin == end)
        return;
    faulted = true;
    Replace(begin, end, {});
    faulted = false;
}

std::vector<MetalGuestWrite> MetalGuestAuthority::NativeSegments(PAddr begin, PAddr end) const {
    static const bool reuse = [] {
        const auto* value = std::getenv("CARA_METAL_REUSE_QUERY_PROOF_GRAPHS");
        return value && std::string_view(value) == "1";
    }();
    if (!reuse)
        return OriginalNativeSegments(begin, end);
    CheckLane();
    if (begin > end)
        throw std::invalid_argument("Invalid guest read interval");
    if (begin == end)
        return {};
    NativeMetalCost::Count(NativeMetalCost::AuthorityQueryMapSearches, 1);
    auto first = regions.lower_bound(begin);
    if (first != regions.begin() && std::prev(first)->second.end > begin)
        --first;
    // At least three pieces are necessary to save even one Status call with
    // both before/after checks. The common ownerless/single-piece queries keep
    // the exact original path, without a staging-vector allocation.
    auto probe = first;
    for (unsigned i = 0; i < 3; ++i) {
        if (probe == regions.end() || probe->first >= end ||
            !probe->second.writer->NativePublishProof())
            return OriginalNativeSegments(begin, end, &first);
        ++probe;
    }
    NativeMetalCost::Scope cost(NativeMetalCost::AuthoritySegmentsHost);
    std::vector<MetalGuestWrite> result;
    for (auto it = first; it != regions.end() && it->first < end; ++it)
        result.push_back({std::max(begin, it->first), std::min(end, it->second.end),
                          it->second.writer});
    std::array<const MetalGuestWriter*, 32> roots{};
    std::size_t used = 0;
    const bool sealed = CollectNativePublishRoots<MetalGuestWriter>(result.size(), roots, used,
        [&](std::size_t i) { return result[i].writer.get(); },
        [](const MetalGuestWriter* writer) { return writer->NativePublishProof(); });
    // Generic writers, mixed queues, unknown graphs, overflow and small
    // batches use the ENTIRE original loop. No partial reuse around callbacks.
    if (!sealed || used > result.size() / 2 || result.size() <= 2 * used)
        return OriginalNativeSegments(begin, end, &first);
    const auto check_graphs = [&] {
        for (std::size_t i = 0; i < used; ++i)
            if (roots[i]->Status() == MetalGuestWriteStatus::Failed)
                throw std::runtime_error("Guest read depends on an invalid Metal write");
    };
    check_graphs();
    for (const auto& piece : result)
        if (!piece.writer->Covers(piece.begin, piece.end))
            throw std::runtime_error("Guest read depends on an invalid Metal write");
    check_graphs();
    // This only shares the same self-bound queue/dependency graph check used
    // by Publish. It does not certify completion, skip Covers, defer a wait,
    // cache an owner, or change the returned byte ranges/strong writer leases.
    NativeMetalCost::Count(NativeMetalCost::AuthorityQueryGraphReuse, 1);
    NativeMetalCost::Count(NativeMetalCost::AuthorityQueryGraphStatusesAvoided,
                           result.size() - 2 * used);
    static const bool verify = [] {
        const auto* value = std::getenv("CARA_METAL_VERIFY_QUERY_PROOF_GRAPHS");
        return value && std::string_view(value) == "1";
    }();
    if (verify) {
        const auto original = OriginalNativeSegments(begin, end);
        NativeMetalCost::Count(NativeMetalCost::AuthorityQueryGraphOracle, 1);
        bool same = original.size() == result.size();
        for (std::size_t i = 0; same && i < result.size(); ++i)
            same = original[i].begin == result[i].begin && original[i].end == result[i].end &&
                   original[i].writer == result[i].writer;
        if (!same) {
            NativeMetalCost::Count(NativeMetalCost::AuthorityQueryGraphOracleFailed, 1);
            throw std::logic_error("Sealed query differs from complete original ownership query");
        }
    }
    return result;
}

std::vector<MetalGuestWrite> MetalGuestAuthority::OriginalNativeSegments(
    PAddr begin, PAddr end, const RegionMap::const_iterator* prepared) const {
    NativeMetalCost::Scope cost(NativeMetalCost::AuthoritySegmentsHost);
    CheckLane();
    if (begin > end)
        throw std::invalid_argument("Invalid guest read interval");
    std::vector<MetalGuestWrite> result;
    if (begin == end)
        return result;

    auto it = regions.end();
    if (prepared) {
        NativeMetalCost::Count(NativeMetalCost::AuthorityQueryPreparedCursorUses, 1);
        it = *prepared;
    } else {
        NativeMetalCost::Count(NativeMetalCost::AuthorityQueryMapSearches, 1);
        it = regions.lower_bound(begin);
        if (it != regions.begin() && std::prev(it)->second.end > begin)
            --it;
    }
    for (; it != regions.end() && it->first < end; ++it) {
        const auto first = std::max(begin, it->first);
        const auto last = std::min(end, it->second.end);
        const auto& writer = it->second.writer;
        bool covered;
        {
            NativeMetalCost::Scope part(NativeMetalCost::AuthorityQueryCovers);
            covered = writer->Covers(first, last);
        }
        if (!covered)
            throw std::runtime_error("Guest read depends on an invalid Metal write");
        MetalGuestWriteStatus status;
        {
            NativeMetalCost::Scope part(NativeMetalCost::AuthorityQueryStatus);
            status = writer->Status();
        }
        if (status == MetalGuestWriteStatus::Failed)
            throw std::runtime_error("Guest read depends on an invalid Metal write");
        {
            NativeMetalCost::Scope part(NativeMetalCost::AuthorityQueryAppend);
            result.push_back({first, last, writer});
        }
    }
    // Passive census AFTER the complete original Covers/Status loop. No status
    // call is skipped or added. This is not a proof that a faster path is safe.
    if (NativeMetalCost::Enabled()) {
        NativeMetalCost::Count(NativeMetalCost::AuthorityQueryNodes, result.size());
        std::array<const MetalGuestWriter*, 32> roots{};
        std::size_t used = 0;
        if (CollectNativePublishRoots<MetalGuestWriter>(result.size(), roots, used,
                [&](std::size_t i) { return result[i].writer.get(); },
                [](const MetalGuestWriter* writer) { return writer->NativePublishProof(); }) &&
            used <= result.size() / 2 && result.size() > 2 * used) {
            NativeMetalCost::Count(NativeMetalCost::AuthorityQueryNativeBatches, 1);
            NativeMetalCost::Count(NativeMetalCost::AuthorityQueryGraphRoots, used);
            NativeMetalCost::Count(NativeMetalCost::AuthorityQueryStatusSavingsBound,
                                   result.size() - 2 * used);
        }
    }
    return result;
}

std::vector<MetalGuestWrite> MetalGuestAuthority::UnmaterializedSegments(
    const MetalGuestWrite& piece) const {
    CheckLane();
    if (materialized.empty())
        return {piece};
    MaterializedIntervals missing;
    const auto range = MaterializedIntervals::interval_type::right_open(piece.begin, piece.end);
    missing.add(range);
    for (auto it = materialized.lower_bound(range);
         it != materialized.end() && boost::icl::lower(*it) < piece.end; ++it) {
        missing.subtract(*it);
    }
    std::vector<MetalGuestWrite> result;
    for (const auto& interval : missing)
        result.push_back({boost::icl::first(interval), boost::icl::last(interval) + 1,
                          piece.writer});
    return result;
}

void MetalGuestAuthority::MarkMaterialized(PAddr begin, PAddr end) {
    CheckLane();
    materialized.add(MaterializedIntervals::interval_type::right_open(begin, end));
}

MetalGuestWrite MetalGuestAuthority::OwningExtent(const MetalGuestWrite& piece) const {
    CheckLane();
    const auto after = regions.upper_bound(piece.begin);
    if (after != regions.begin()) {
        const auto owner = std::prev(after);
        if (owner->second.writer == piece.writer && piece.end <= owner->second.end)
            return {owner->first, owner->second.end, piece.writer};
    }
    return piece;
}

bool MetalGuestAuthority::ReadIntoScratch(PAddr begin, std::span<u8> output,
                                         const GuestReader& read_guest) {
    CheckLane();
    if (!read_guest || output.size() > std::numeric_limits<PAddr>::max() - begin)
        return false;
    const auto end = begin + static_cast<PAddr>(output.size());
    const auto bytes = [&](PAddr first, PAddr last) {
        return output.subspan(first - begin, last - first);
    };
    auto cursor = begin;
    for (const auto& piece : NativeSegments(begin, end)) {
        if (cursor < piece.begin && !read_guest(cursor, bytes(cursor, piece.begin)))
            return false;
        if (!piece.writer->ExportGuestBytes(piece.begin, piece.end, bytes(piece.begin, piece.end))) {
            RejectSubmittedWrites();
            return false;
        }
        cursor = piece.end;
    }
    return cursor == end || read_guest(cursor, bytes(cursor, end));
}

} // namespace Cara
