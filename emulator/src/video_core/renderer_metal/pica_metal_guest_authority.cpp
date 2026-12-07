// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
#include "video_core/renderer_metal/pica_metal_native_read_validation.hh"
#include "common/logging/log.h"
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
    if(native_read.queries)
        LOG_INFO(Render_OpenGL,"Metal native Read ledger queries={} batches={} fallback={} segments={} roots={} before_after_status_calls={} original_status_calls_saved={}",
                 native_read.queries,native_read.batches,native_read.fallbacks,native_read.segments,
                 native_read.roots,native_read.status_calls,native_read.saved);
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

// Called only while publication has already latched faulted=true. Keep the
// original status/coverage/proof-ledger checks shared by both publication APIs.
void MetalGuestAuthority::ValidatePublication(std::span<const MetalGuestWrite> writes) {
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
    }
}

void MetalGuestAuthority::Publish(std::span<const MetalGuestWrite> writes) {
    CheckLane();
    // A committed producer cannot be replayed after a failed publication.
    faulted = true;
    ValidatePublication(writes);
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

bool MetalGuestAuthority::CanPrepareExactBounds(std::span<const ExactBounds> bounds) const {
    CheckLane();
    if (bounds.empty() || bounds.size() > 3 || !materialized.empty())
        return false;
    for (std::size_t i = 0; i < bounds.size(); ++i) {
        const auto& range = bounds[i];
        if (range.begin >= range.end)
            return false;
        const auto found = regions.find(range.begin);
        if (found == regions.end() || found->second.end != range.end ||
            !found->second.writer || !found->second.writer->NativePublishProof())
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if (bounds[j].begin < range.end && range.begin < bounds[j].end)
                return false;
    }
    return true;
}

bool MetalGuestAuthority::PrepareExact(std::span<const MetalGuestWrite> writes,
                                      std::size_t draw_count, PreparedExact& token) {
    CheckLane();
    if (token.owner || writes.empty() || writes.size() > token.writes.size() ||
        draw_count == 0 || draw_count > 2 ||
        (writes.size() != draw_count && writes.size() != draw_count + 1))
        return false;
    std::array<ExactBounds, 3> bounds{};
    for (std::size_t i = 0; i < writes.size(); ++i)
        bounds[i] = {writes[i].begin, writes[i].end};
    if (!CanPrepareExactBounds(std::span<const ExactBounds>(bounds).first(writes.size())))
        return false;
    // Do not invoke methods on the new, still-private uncommitted writers.
    // No allocation, authority mutation, virtual callback or destruction here.
    for (std::size_t i = 0; i < writes.size(); ++i) {
        const auto& write = writes[i];
        if (write.begin >= write.end || !write.writer)
            return false;
        const auto found = regions.find(write.begin);
        if (found == regions.end() || found->second.end != write.end ||
            !found->second.writer || !found->second.writer->NativePublishProof())
            return false;
        for (std::size_t j = 0; j < i; ++j)
            if ((writes[j].begin < write.end && write.begin < writes[j].end) ||
                writes[j].writer == write.writer)
                return false;
        const auto next = std::next(found);
        const auto previous = found == regions.begin() ? regions.end() : std::prev(found);
        if ((previous != regions.end() && previous->second.end == write.begin &&
             previous->second.writer == write.writer) ||
            (next != regions.end() && next->first == write.end &&
             next->second.writer == write.writer))
            return false;
    }
    for (std::size_t i = 0; i < writes.size(); ++i) {
        const auto found = regions.find(writes[i].begin);
        token.writes[i] = writes[i];
        token.old_writers[i] = found->second.writer;
        token.nodes[i] = &found->second;
    }
    token.count = writes.size();
    token.draw_count = draw_count;
    token.owner = this;
    return true;
}

bool MetalGuestAuthority::ExactStateMatches(const PreparedExact& token) const {
    if (token.owner != this || token.count == 0 || token.count > 3 ||
        token.draw_count == 0 || token.draw_count > 2 ||
        (token.count != token.draw_count && token.count != token.draw_count + 1) ||
        token.phase > 1 || !materialized.empty())
        return false;
    for (std::size_t i = 0; i < token.count; ++i) {
        const auto& write = token.writes[i];
        const auto found = regions.find(write.begin);
        // Never dereference a saved node pointer before a fresh key lookup.
        const auto& expected = token.phase == 1 && i < token.draw_count
                                 ? write.writer : token.old_writers[i];
        if (found == regions.end() || &found->second != token.nodes[i] ||
            found->second.end != write.end || found->second.writer != expected)
            return false;
        const auto next = std::next(found);
        const auto previous = found == regions.begin() ? regions.end() : std::prev(found);
        if ((previous != regions.end() && previous->second.end == write.begin &&
             previous->second.writer == write.writer) ||
            (next != regions.end() && next->first == write.end &&
             next->second.writer == write.writer))
            return false;
    }
    return true;
}

bool MetalGuestAuthority::ValidateExactBeforeAppend(const PreparedExact& token) const {
    CheckLane();
    return token.phase == 0 && ExactStateMatches(token);
}

void MetalGuestAuthority::ApplyExactPhase(
    PreparedExact& token, bool display,
    std::span<const MetalGuestWrite> original_draw_writes) {
    CheckLane();
    faulted = true;
    if (token.phase != (display ? 1u : 0u) ||
        (display && token.count != token.draw_count + 1) || !ExactStateMatches(token))
        throw std::logic_error("Stale prepared exact Metal publication");
    const std::size_t first = display ? token.draw_count : 0;
    const std::size_t count = display ? 1 : token.draw_count;
    const auto final_writes = std::span<const MetalGuestWrite>(token.writes).subspan(first, count);
    if (display && !original_draw_writes.empty())
        throw std::logic_error("Display publication cannot replace draw validation span");
    if (!display) {
        if (original_draw_writes.empty() || original_draw_writes.size() > 128)
            throw std::logic_error("Prepared draw publication lost original ordered writes");
        std::array<const MetalGuestWriter*, 2> last{};
        for (const auto& write : original_draw_writes) {
            std::size_t target = token.draw_count;
            for (std::size_t i = 0; i < token.draw_count; ++i)
                if (write.begin == token.writes[i].begin && write.end == token.writes[i].end)
                    target = i;
            if (target == token.draw_count || !write.writer)
                throw std::logic_error("Original draw write differs from prepared exact bounds");
            last[target] = write.writer.get();
            // Replacing exact nodes in the legacy order must not merge any
            // intermediate owner into a neighbour. Final node winners alone
            // are insufficient to prove that property for the entire span.
            const auto found = regions.find(write.begin);
            const auto next = std::next(found);
            const auto previous = found == regions.begin() ? regions.end() : std::prev(found);
            if ((previous != regions.end() && previous->second.end == write.begin &&
                 previous->second.writer == write.writer) ||
                (next != regions.end() && next->first == write.end &&
                 next->second.writer == write.writer))
                throw std::logic_error("Original draw write would merge an exact authority node");
            for (std::size_t i = 0; i < token.draw_count; ++i)
                if (i != target && (token.writes[i].end == write.begin ||
                                    token.writes[i].begin == write.end))
                    for (const auto& other : original_draw_writes)
                        if (other.begin == token.writes[i].begin && other.writer == write.writer)
                            throw std::logic_error("Original draw writer would merge prepared nodes");
        }
        for (std::size_t i = 0; i < token.draw_count; ++i)
            if (last[i] != token.writes[i].writer.get())
                throw std::logic_error("Prepared draw node is not the original last writer");
    }
    const auto writes = display ? final_writes : original_draw_writes;
    for (const auto& write : writes)
        if (!write.writer->NativePublishProof())
            throw std::runtime_error("Prepared exact writer has no committed native seal");
    ValidatePublication(writes);
    // Native sealed writers have no authority-mutating validation callbacks.
    // Recheck anyway before accessing retained node addresses. A mismatch is
    // terminal; never fall back to Replace after the suffix was appended.
    if (!ExactStateMatches(token))
        throw std::logic_error("Prepared exact Metal publication changed during validation");
    for (std::size_t i = first; i < first + count; ++i)
        token.nodes[i]->writer = token.writes[i].writer;
    ++token.phase;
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

std::vector<MetalGuestWrite> MetalGuestAuthority::NativeSegments(
    PAddr begin, PAddr end, bool reuse_native_status) const {
    CheckLane();
    if (begin > end)
        throw std::invalid_argument("Invalid guest read interval");
    std::vector<MetalGuestWrite> result;
    if (begin == end)
        return result;

    auto it = regions.lower_bound(begin);
    if (it != regions.begin() && std::prev(it)->second.end > begin)
        --it;
    if (!reuse_native_status) {
        for (; it != regions.end() && it->first < end; ++it) {
            const auto first = std::max(begin, it->first);
            const auto last = std::min(end, it->second.end);
            const auto& writer = it->second.writer;
            if (!writer->Covers(first, last) || writer->Status() == MetalGuestWriteStatus::Failed)
                throw std::runtime_error("Guest read depends on an invalid Metal write");
            result.push_back({first, last, writer});
        }
        return result;
    }
    const auto validation=VisitCheckedNativeRead<MetalGuestWriter>(it,regions.lower_bound(end),
        reuse_native_status,
        [](const auto& position){return position->second.writer.get();},
        [](const MetalGuestWriter* writer){return writer->NativePublishProof();},
        [](const MetalGuestWriter* writer){return writer->Status()==MetalGuestWriteStatus::Failed;},
        [&](const auto& it,bool check_status) {
        const auto first = std::max(begin, it->first);
        const auto last = std::min(end, it->second.end);
        const auto& writer = it->second.writer;
        if (!writer->Covers(first, last) ||
            (check_status && writer->Status() == MetalGuestWriteStatus::Failed))
            throw std::runtime_error("Guest read depends on an invalid Metal write");
        result.push_back({first, last, writer});
    });
    if(reuse_native_status) {
        // Transactional diagnostics: never wrap, retain a partial witness or
        // release a checked result after witness exhaustion.
        const auto add=[](std::uint64_t value,std::uint64_t amount) {
            if(amount>std::numeric_limits<std::uint64_t>::max()-value)
                throw std::runtime_error("Native Read ledger witness exhausted");
            return value+amount;
        };
        auto next=native_read;
        next.queries=add(next.queries,1);
        if(validation.reused) {
            next.batches=add(next.batches,1);
            next.segments=add(next.segments,validation.segments);
            next.roots=add(next.roots,validation.roots);
            next.status_calls=add(next.status_calls,2*validation.roots);
            next.saved=add(next.saved,validation.segments-2*validation.roots);
        } else next.fallbacks=add(next.fallbacks,1);
        native_read=next;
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
