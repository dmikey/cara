// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>
#include "common/common_types.h"
namespace Cara {
class PicaMetalUploadArena;
struct CapturedVertexGpuUpload;
struct VertexCaptureRange {
    std::size_t offset, size;
    bool operator==(const VertexCaptureRange&) const = default;
};
struct SinglePassVertexWitness {
    bool enabled=[] { const auto* v=std::getenv("CARA_METAL_CAPTURE_WITNESS"); return v && std::string_view(v)=="1"; }();
    u64 hits=0,misses=0,borrowed=0,fallback=0,observed=0,copied=0,verified=0,gpu_hits=0,gpu_binds=0,texture_uploads=0,upload_bytes=0,read_ranges=0,read_bytes=0,failures=0;
    ~SinglePassVertexWitness() {
        if(enabled) std::fprintf(stderr,"Single pass vertex witness hits=%llu misses=%llu borrowed=%llu fallback=%llu observed=%llu copied=%llu verified=%llu gpu_hits=%llu gpu_binds=%llu texture_uploads=%llu upload_bytes=%llu read_ranges=%llu read_bytes=%llu failures=%llu\n",
            (unsigned long long)hits,(unsigned long long)misses,(unsigned long long)borrowed,
            (unsigned long long)fallback,(unsigned long long)observed,(unsigned long long)copied,
            (unsigned long long)verified,(unsigned long long)gpu_hits,(unsigned long long)gpu_binds,
            (unsigned long long)texture_uploads,(unsigned long long)upload_bytes,
            (unsigned long long)read_ranges,(unsigned long long)read_bytes,(unsigned long long)failures);
    }
};
inline thread_local SinglePassVertexWitness single_pass_vertex_witness;
inline bool VerifySinglePassVertex() {
    static const bool value=[] { const auto* v=std::getenv("CARA_METAL_VERIFY_CAPTURE"); return v && std::string_view(v)=="1"; }();
    return value;
}
class CapturedVertexImage {
    friend class SinglePassVertexBuilder;
    friend class SinglePassVertexCache;
    friend class CapturedVertexInput;
    friend class PicaMetalUploadArena;
    std::vector<u8> bytes;
    std::array<VertexCaptureRange,17> coverage{};
    std::size_t ranges=0;
    // Only the upload arena can attach a proven independent immutable texture.
    // Never an arena-page view. The opaque child cannot own its parent.
    mutable std::shared_ptr<const CapturedVertexGpuUpload> uploaded;
    // Arena-only, immutable Shared/Tracked input buffer owned by uploaded.
    // Original CPU shadow stays retained and remains the output proof. This
    // view is only a byte-for-byte comparison backing, never guest ownership.
    mutable std::span<const u8> comparison_bytes;
    std::span<const u8> ComparisonBytes() const {
        return comparison_bytes.empty() ? std::span<const u8>(bytes) : comparison_bytes;
    }
};
// Value proof: no per-hit allocation. Minted only after every required current
// guest read and constant comparison succeeds. Strong ownership survives cache
// replacement and reentrant callbacks; neither address nor frame proves bytes.
class CapturedVertexInput {
public:
    std::span<const std::byte> Bytes() const { return image ? std::as_bytes(std::span(image->bytes)) : std::span<const std::byte>{}; }
private:
    friend class SinglePassVertexBuilder;
    friend class SinglePassVertexCache;
    friend class PicaMetalUploadArena;
    explicit CapturedVertexInput(std::shared_ptr<const CapturedVertexImage> p):image(std::move(p)){}
    std::shared_ptr<const CapturedVertexImage> image;
};
class SinglePassVertexBuilder {
public:
    using Read=std::function<bool(PAddr,std::span<u8>)>;
    // nullopt: unavailable, original read still required. false: current
    // differing bytes MUST be owned in observed before another callback.
    // With verification ON, true must supply the same observed bytes too.
    using Compare=std::function<std::optional<bool>(PAddr,std::span<const u8>,std::vector<u8>&)>;
    static constexpr std::size_t MaxBytes=8*1024*1024;
    SinglePassVertexBuilder(std::size_t size,std::span<const u8> constants,
        std::span<const VertexCaptureRange> ranges,std::optional<CapturedVertexInput> candidate,
        bool verify):total(size),verify(verify) {
        if(!size || size>MaxBytes || ranges.empty() || ranges.size()>coverage.size() ||
            ranges.front()!=VertexCaptureRange{0,constants.size()} || constants.empty())
            throw std::invalid_argument("Invalid capture extent");
        std::size_t end=0;
        for(auto x:ranges) {
            if(!x.size || x.offset<end || x.offset>size || x.size>size-x.offset)
                throw std::invalid_argument("Invalid capture coverage");
            end=x.offset+x.size;
        }
        count=ranges.size();std::copy(ranges.begin(),ranges.end(),coverage.begin());
        if(candidate && candidate->image && candidate->image->bytes.size()==size && candidate->image->ranges==count &&
            std::equal(ranges.begin(),ranges.end(),candidate->image->coverage.begin()) &&
            !std::memcmp(constants.data(),candidate->image->ComparisonBytes().data(),constants.size()))
            previous=candidate->image;
        if(!previous) {owned.resize(total);std::memcpy(owned.data(),constants.data(),constants.size());}
        if(verify) {oracle.resize(total);std::memcpy(oracle.data(),constants.data(),constants.size());}
    }
    bool Range(PAddr address,VertexCaptureRange range,const Read& read,const Compare& compare) {
        if(failed || finished || next>=count || range!=coverage[next] || !read ||
            range.size>std::numeric_limits<PAddr>::max()-address) {failed=true;return false;}
        try {
            if(previous && owned.empty()) {
                const auto expected=previous->ComparisonBytes().subspan(range.offset,range.size);
                std::vector<u8> observed;std::optional<bool> equal;
                if(compare) equal=compare(address,expected,observed);
                if(!equal.has_value()) {
                    observed.resize(range.size);
                    if(!read(address,observed)) {failed=true;return false;}
                    equal=std::memcmp(observed.data(),expected.data(),range.size)==0;
                    if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.fallback;
                } else if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.borrowed;
                if((verify || !*equal) && observed.size()!=range.size) {failed=true;return false;}
                if(verify) {
                    if(*equal != (std::memcmp(observed.data(),expected.data(),range.size)==0)) {
                        if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.failures;
                        throw std::runtime_error("Capture compare oracle disagreed");
                    }
                    std::memcpy(oracle.data()+range.offset,observed.data(),range.size);
                }
                if(!*equal) {
                    // Copy the already validated immutable image, including
                    // earlier read-time values. Later ranges are overwritten
                    // by their original reads before a proof can be minted.
                    owned=previous->bytes;
                    std::memcpy(owned.data()+range.offset,observed.data(),range.size);
                    if(single_pass_vertex_witness.enabled) single_pass_vertex_witness.copied+=total+range.size;
                }
            } else {
                auto target=std::span(owned).subspan(range.offset,range.size);
                if(!read(address,target)) {failed=true;return false;}
                if(verify) std::memcpy(oracle.data()+range.offset,target.data(),range.size);
                if(single_pass_vertex_witness.enabled) single_pass_vertex_witness.copied+=range.size;
            }
            if(single_pass_vertex_witness.enabled) single_pass_vertex_witness.observed+=range.size;
            ++next;return true;
        } catch(...) {failed=true;throw;}
    }
    std::optional<CapturedVertexInput> Finish() {
        if(failed || finished || next!=count) {failed=true;return std::nullopt;}
        finished=true;
        if(verify) {
            const auto& actual=owned.empty()?previous->bytes:owned;
            if(actual!=oracle) {
                if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.failures;
                throw std::runtime_error("Captured image differs from independent complete assembly");
            }
            if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.verified;
        }
        if(previous && owned.empty()) {
            if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.hits;
            return CapturedVertexInput(previous);
        }
        auto image=std::make_shared<CapturedVertexImage>();image->bytes=std::move(owned);
        image->coverage=coverage;image->ranges=count;
        if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.misses;
        return CapturedVertexInput(std::move(image));
    }
private:
    std::size_t total,count=0,next=1;bool verify,failed=false,finished=false;
    std::array<VertexCaptureRange,17> coverage{};
    std::shared_ptr<const CapturedVertexImage> previous;
    std::vector<u8> owned,oracle;
};
// Bounded previous-frame candidate ordering, not a validity shortcut. Payload
// is checked above on every capture. Slots are values; no node crosses callbacks.
class SinglePassVertexCache {
public:
    static constexpr std::size_t Slots=1024, Budget=24*1024*1024;
    struct Ticket {u64 frame,generation;std::size_t slot;bool valid;};
    Ticket Begin(u64 frame) {
        if(!current || *current!=frame) {
            if(current && frame<*current) {entries={};used=0;}
            current=frame;ordinal=0;
            if(generation==std::numeric_limits<u64>::max()) {entries={};used=0;generation=0;}
            ++generation;
        }
        const auto slot=ordinal++;return {frame,generation,slot,slot<Slots};
    }
    std::optional<CapturedVertexInput> Candidate(Ticket t) {
        if(!Valid(t) || !entries[t.slot].image)return std::nullopt;
        entries[t.slot].use=++clock;return CapturedVertexInput(entries[t.slot].image);
    }
    void Store(Ticket t,const CapturedVertexInput& input) {
        if(!Valid(t) || !input.image)return;
        const auto bytes=input.image->bytes.size();
        if(bytes> (Budget-1024)/2)return;
        const std::size_t cost=2*bytes+1024; // CPU plus possible independent GPU backing.
        auto& slot=entries[t.slot];
        if(slot.image==input.image) {slot.use=++clock;return;}
        used-=slot.cost;slot={};
        while(cost>Budget-used) {
            auto victim=entries.end();
            for(auto it=entries.begin();it!=entries.end();++it)
                if(it->image && (victim==entries.end() || it->use<victim->use))victim=it;
            if(victim==entries.end())return;
            used-=victim->cost;*victim={};
        }
        slot={input.image,cost,++clock};used+=cost;
    }
    std::size_t ResidentBudgetBytes() const {return used;}
private:
    struct Entry {std::shared_ptr<const CapturedVertexImage> image;std::size_t cost=0;u64 use=0;};
    bool Valid(Ticket t) const {return t.valid && current && *current==t.frame && t.generation==generation && t.slot<Slots;}
    std::array<Entry,Slots> entries{};
    std::optional<u64> current;std::size_t ordinal=0,used=0;u64 generation=0,clock=0;
};
} // namespace Cara
