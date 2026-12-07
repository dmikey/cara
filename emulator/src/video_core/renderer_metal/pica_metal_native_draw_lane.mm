#include "video_core/renderer_metal/pica_metal_command_census.h"
// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_metal/pica_metal_native_draw_lane.h"
#include "video_core/renderer_metal/pica_metal_api_observer.hh"
#include "video_core/renderer_metal/pica_metal_striped_source.hh"
#include "video_core/renderer_metal/exporter-adapter/pica_metal_queued_color_export.hh"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include "video_core/renderer_metal/pica_metal_depth_clear_encoding.hh"
#include "video_core/renderer_metal/pica_metal_copy_row_runs.hh"
#include "video_core/renderer_metal/pica_metal_padding_plan.hh"

#include <algorithm>
#include <array>
#include <TargetConditionals.h>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <exception>
#include <iterator>
#include <map>
#include <list>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <fmt/format.h>
#import <Foundation/Foundation.h>
#include "core/memory.h"
#include "video_core/pica_state.h"
#include "video_core/renderer_metal/exporter-adapter/pica_metal_visibility_export.h"
#include "video_core/rasterizer_interface.h"

// SPDX-License-Identifier: GPL-2.0-or-later
// SOURCE ONLY. Observations never select/change a renderer path.
// Inlined helper: no separate production header or layout override.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <ostream>
namespace Cara::JointDeclineEvidence {
using U64 = std::uint64_t;
enum class Reason : U64 { RecordMismatch = 1, RecordCoverage = 2, Authority = 3 };
enum class Lookup : U64 { Unknown = 0, NoNode = 1, ExactStart = 2,
                         Containing = 3, NextAfterGap = 4 };
enum class Proof : U64 { Unknown = 0, Absent = 1, Present = 2 };
enum class Materialized : U64 { Unknown = 0, Empty = 1, Nonempty = 2 };
struct Key {
    U64 reason{}, flags{}, source_begin{}, source_end{};
    U64 first_color_begin{}, first_color_end{}, first_depth_begin{}, first_depth_end{};
    U64 slot = 3; // 0/1/2 requested bounds; 3 means record-only/no authority query
    U64 requested_begin{}, requested_end{}, lookup{};
    U64 found_begin{}, found_end{}, native_proof{}, materialized{};
    bool operator==(const Key&) const = default;
};
struct Row { Key key{}; U64 count{}; };
struct Journal {
    static constexpr std::size_t Capacity = 64;
    std::array<Row, Capacity> rows{};
    std::size_t size{};
    U64 observation_attempts{}, retained_observations{}, unretained_observations{};
    U64 owner_refusals{}, invalid_inputs{};
    bool capacity_overflow{}, counter_overflow{}, unknown_owner{};
    bool Bump(U64& value) noexcept {
        if (value == std::numeric_limits<U64>::max()) { counter_overflow = true; return false; }
        ++value; return true;
    }
    static bool Valid(const Key& k) noexcept {
        if (k.reason < 1 || k.reason > 3 || k.slot > 3 || k.lookup > 4 ||
            k.native_proof > 2 || k.materialized > 2) return false;
        if (k.reason == U64(Reason::Authority) && k.slot == 3) return false;
        const bool found = k.lookup >= U64(Lookup::ExactStart);
        if (found) return k.found_begin < k.found_end;
        return k.found_begin == 0 && k.found_end == 0 && k.native_proof == 0;
    }
    // Caller verifies owner BEFORE any authority lookup. This method only
    // copies scalars and never allocates/calls writer, RAM, Metal, clocks or I/O.
    void Observe(const Key& key, bool owner_thread_verified) noexcept {
        Bump(observation_attempts);
        if (!owner_thread_verified) { unknown_owner = true; Bump(owner_refusals); return; }
        if (!Valid(key)) { Bump(invalid_inputs); return; }
        for (std::size_t i = 0; i < size; ++i) if (rows[i].key == key) {
            Bump(rows[i].count); Bump(retained_observations); return;
        }
        if (size == Capacity) {
            capacity_overflow = true; Bump(unretained_observations); return;
        }
        rows[size] = {key, 1}; ++size; Bump(retained_observations);
    }
    // Post-capture Report only. Do not call this from the decline path.
    void Dump(std::ostream& out) const {
        out << "schema,capacity,rows,observation_attempts,retained_observations,unretained_observations,owner_refusals,invalid_inputs,capacity_overflow,counter_overflow,unknown_owner\n"
            << "1," << Capacity << ',' << size << ',' << observation_attempts << ','
            << retained_observations << ',' << unretained_observations << ',' << owner_refusals
            << ',' << invalid_inputs << ',' << capacity_overflow << ',' << counter_overflow
            << ',' << unknown_owner << '\n'
            << "reason,flags,source_begin,source_end,first_color_begin,first_color_end,first_depth_begin,first_depth_end,slot,requested_begin,requested_end,lookup,found_begin,found_end,native_proof,materialized,count\n";
        for (std::size_t i = 0; i < size; ++i) {
            const auto& k = rows[i].key;
            out << k.reason << ',' << k.flags << ',' << k.source_begin << ',' << k.source_end << ','
                << k.first_color_begin << ',' << k.first_color_end << ',' << k.first_depth_begin << ','
                << k.first_depth_end << ',' << k.slot << ',' << k.requested_begin << ','
                << k.requested_end << ',' << k.lookup << ',' << k.found_begin << ',' << k.found_end << ','
                << k.native_proof << ',' << k.materialized << ',' << rows[i].count << '\n';
        }
    }
};
} // namespace Cara::JointDeclineEvidence

namespace Cara {
id<MTLBuffer> EncodeQueuedCheckedDepthExport(
    id<MTLCommandBuffer> command, id<MTLTexture> texture,
    PicaGuestRange physical_surface, PicaGuestRange requested,
    id<MTLComputePipelineState> tiled_pack, id<MTLComputePipelineState> depth_pack,
    id<MTLBuffer> errors);
}

namespace Cara::MetalTransfer {
std::optional<LinearColorTransferPlan> PlanNativeLinearColorTransfer(DisplayTransferRegisters regs);
}

namespace Cara {
namespace {

// Private opt-in composite. Scalar accounting is not a timing observer.
bool DrawDisplayJointEnabled() {
    static const bool enabled=[] {
        const auto* option=std::getenv("CARA_METAL_JOIN_DRAW_DISPLAY");
        const auto* worker=std::getenv("CARA_METAL_ENCODER_WORKER");
        const auto* diagnostics=std::getenv("CARA_NATIVE_DIAGNOSTICS");
        return option && std::string_view(option)=="1" && diagnostics &&
            std::string_view(diagnostics)=="1" && (!worker || std::string_view(worker)=="0");
    }();
    return enabled;
}
struct DrawDisplayJointStats {
    u64 candidates=0,shape_reject=0,record_reject=0,authority_reject=0;
    u64 materialized_reject=0,committed=0,logical_draw_records=0;
    u64 legacy_validation_writes=0,output_bytes=0;
    bool invalid=false;
};
thread_local DrawDisplayJointStats draw_display_joint;
namespace JDE = ::Cara::JointDeclineEvidence;
thread_local JDE::Journal joint_declines;
bool JointDeclineEvidenceEnabled() {
    static const bool value = [] {
        const auto* v = std::getenv("CARA_METAL_JOIN_DRAW_DISPLAY_DECLINE_EVIDENCE");
        return v && std::string_view(v) == "1";
    }();
    return DrawDisplayJointEnabled() && value;
}


void AddJoint(u64& value,u64 amount=1) {
    if(amount>std::numeric_limits<u64>::max()-value) {
        draw_display_joint.invalid=true;
        return;
    }
    value+=amount;
}
void ReportDrawDisplayJoint(const std::string& path) {
    if(!DrawDisplayJointEnabled())return;
    if(JointDeclineEvidenceEnabled()) {
        std::ofstream decline_out(path+"metal-draw-display-declines.csv");
        joint_declines.Dump(decline_out);
    }
    const auto& s=draw_display_joint;
    std::ofstream out(path+"metal-draw-display-joint.csv");
    out << "schema,enabled,invalid,candidates,shape_reject,record_reject,authority_reject,materialized_reject,committed,logical_draw_records,legacy_validation_writes,output_bytes\n";
    out << "1,1," << s.invalid << ',' << s.candidates << ',' << s.shape_reject << ',' << s.record_reject << ','
        << s.authority_reject << ',' << s.materialized_reject << ',' << s.committed << ','
        << s.logical_draw_records << ',' << s.legacy_validation_writes << ',' << s.output_bytes << '\n';
}

// Source-only geometry evidence for a future private draw/display composite.
// Scalar metadata only: no resource registry, GPU status/query or policy change.
bool DrawDisplayGeometryEnabled() {
    static const bool enabled = [] {
        const auto* flag = std::getenv("CARA_METAL_DRAW_DISPLAY_GEOMETRY");
        const auto* diagnostics = std::getenv("CARA_NATIVE_DIAGNOSTICS");
        return flag && std::string_view(flag) == "1" && diagnostics &&
            std::string_view(diagnostics) == "1";
    }();
    return enabled;
}
struct DrawDisplayGeometry {
    using Key = std::array<u64,24>;
    struct Row { Key key{}; u64 count=0; };
    static constexpr std::size_t Capacity=256;
    const void* owner=nullptr;
    std::array<Row,Capacity> rows{};
    std::size_t size=0;
    u64 total=0,overflow=0;
    bool invalid=false;
};
thread_local DrawDisplayGeometry draw_display_geometry;
void ObserveDrawDisplayGeometry(const void* owner,const DrawDisplayGeometry::Key& key) {
    if (!DrawDisplayGeometryEnabled()) return;
    auto& trace=draw_display_geometry;
    if (trace.owner!=owner || trace.total==std::numeric_limits<u64>::max()) {
        trace.invalid=true; return;
    }
    ++trace.total;
    for(std::size_t i=0;i<trace.size;++i) {
        auto& row=trace.rows[i];
        if(row.key==key) {
            if(row.count==std::numeric_limits<u64>::max())trace.invalid=true;
            else ++row.count;
            return;
        }
    }
    if(trace.size==trace.rows.size()) {++trace.overflow;return;}
    trace.rows[trace.size++]={key,1};
}
void ReportDrawDisplayGeometry(const std::string& path) {
    if(!DrawDisplayGeometryEnabled())return;
    const auto& trace=draw_display_geometry;
    std::ofstream out(path+"metal-draw-display-geometry.csv");
    out << "schema,total,overflow,invalid,rows\n1," << trace.total << ','
        << trace.overflow << ',' << trace.invalid << ',' << trace.size << '\n';
    out << "source,destination,input_width,input_height,output_width,output_height,flags,address_override,pending,recorded,copy_batch,color_import,scale,color_begin,color_end,color_generation_valid,rgba_layout,layout_begin,layout_end,layout_width,layout_height,layout_tiled,depth_begin,depth_end,count\n";
    for(std::size_t i=0;i<trace.size;++i) {
        for(const auto value:trace.rows[i].key)out << value << ',';
        out << trace.rows[i].count << '\n';
    }
}

// Only the canonical VRAM aperture has complete write coverage here.
constexpr u32 MaxResidentSourceBytes = 1024 * 1024;
constexpr u64 MaxResidentTextureBytes = 128 * 1024 * 1024;
constexpr std::size_t MaxResidentTextures = 1024;

struct ResidentTextureKey {
    PAddr begin, end;
    u32 row_bytes, width, height, format;
    bool disable_alpha;

    auto operator<=>(const ResidentTextureKey&) const = default;
};

struct ResidentTexture {
    id<MTLTexture> texture;
    u64 last_use;
};

struct DecodedTextureResidency {
    id<MTLCommandQueue> queue;
    std::map<ResidentTextureKey, ResidentTexture> entries;
    u64 bytes = 0, time = 0, hits = 0, misses = 0, invalidations = 0, evictions = 0;
    u64 vram_decodes = 0, other_decodes = 0;

    static u64 Cost(const ResidentTextureKey& key) { return u64{key.width} * key.height * 4; }

    void Invalidate(u64 begin, u64 end) {
        if (begin >= end || begin >= Memory::VRAM_PADDR_END || end <= Memory::VRAM_PADDR)
            return;
        const auto first = static_cast<PAddr>(
            std::max<u64>(Memory::VRAM_PADDR, begin > MaxResidentSourceBytes
                ? begin - MaxResidentSourceBytes : 0));
        for (auto it = entries.lower_bound(ResidentTextureKey{.begin = first});
             it != entries.end() && it->first.begin < end;) {
            if (begin < it->first.end) {
                bytes -= Cost(it->first);
                it = entries.erase(it);
                ++invalidations;
            } else {
                ++it;
            }
        }
    }

    void Insert(const ResidentTextureKey& key, id<MTLTexture> texture) {
        const auto cost = Cost(key);
        while (entries.size() >= MaxResidentTextures || cost > MaxResidentTextureBytes - bytes) {
            const auto victim = std::min_element(entries.begin(), entries.end(),
                [](const auto& a, const auto& b) { return a.second.last_use < b.second.last_use; });
            bytes -= Cost(victim->first);
            entries.erase(victim);
            ++evictions;
        }
        entries.emplace(key, ResidentTexture{texture, ++time});
        bytes += cost;
    }
};

thread_local std::unique_ptr<DecodedTextureResidency> decoded_residency;

bool TextureResidencyEnabled() {
    static const bool enabled = [] {
        const auto* value = std::getenv("CARA_METAL_TEXTURE_RESIDENCY");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

void InvalidateDecodedTextures(id<MTLCommandQueue> queue, u64 begin, u64 end) {
    if (decoded_residency && decoded_residency->queue == queue)
        decoded_residency->Invalidate(begin, end);
}


bool OverlapsAttachment(PAddr begin, PAddr end, const PicaMetalNativeAttachment& attachment) {
    const auto range = attachment.view.authoritative_bytes;
    return begin < range.end && range.begin < end;
}

struct UniformDepthFills {
    struct Fill {
        id<MTLBuffer> backing = nil;
        u32 word = 0;
    };
    id<MTLCommandQueue> queue;
    std::array<Fill, 16> fills{};
    std::size_t next = 0;
};

UniformDepthFills* ActiveDepthFills(id<MTLCommandQueue> queue) {
    if (!NativeMetalCost::ClearUniformDepth())
        return nullptr;
    thread_local std::unique_ptr<UniformDepthFills> history;
    if (!history || history->queue != queue) {
        history = std::make_unique<UniformDepthFills>();
        history->queue = queue;
    }
    return history.get();
}

std::optional<u32> FullDepthFill(id<MTLCommandQueue> queue, MetalGuestAuthority& authority,
                                 MetalTransfer::GuestInterval bytes,
                                 const PicaMetalSubmissionQueue& submissions) {
    auto* history = ActiveDepthFills(queue);
    if (!history)
        return std::nullopt;
    const auto owners = authority.NativeSegments(bytes.begin, bytes.end);
    if (owners.size() != 1 || owners.front().begin != bytes.begin || owners.front().end != bytes.end)
        return std::nullopt;
    const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(owners.front().writer.get());
    if (!writer || writer->Queue() != queue || writer->RawGuestBegin() != bytes.begin ||
        writer->RawGuestBuffer().length != bytes.Size() ||
        (writer->Status() != MetalGuestWriteStatus::Complete &&
         !submissions.IsTrackedProducer(writer->Command())))
        return std::nullopt;
    for (const auto& fill : history->fills)
        if (fill.backing && fill.backing == writer->RawGuestBuffer())
            return fill.word;
    return std::nullopt;
}

struct DepthExportProof {
    PicaGuestRange surface;
    id<MTLTexture> texture;
    u64 generation;
    id<MTLComputePipelineState> tiled_export, depth_pack;
};
struct CheckedDepthExporter {
    MetalGuestExport exporter;
    DepthExportProof proof;
    bool operator()(id<MTLCommandQueue> queue, id<MTLResource> resource, u64 generation,
                    PAddr begin, PAddr end, std::span<u8> bytes) const {
        return exporter(queue, resource, generation, begin, end, bytes);
    }
};
struct DeferredDepthExport {
    MetalGuestExport export_bytes;
    std::shared_ptr<bool> initialized;
    u32 clear_word;
    DepthExportProof proof;

    bool operator()(id<MTLCommandQueue> command_queue, id<MTLResource> resource, u64 generation,
                    PAddr begin, PAddr end, std::span<u8> output) const {
        return *initialized && export_bytes(command_queue, resource, generation, begin, end, output);
    }
};

struct ColorExportContext {
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> tiled_pack;
};
thread_local std::unique_ptr<ColorExportContext> color_export;

// Explicitly registered by the native Apple rasterizer on its owner thread.
// This submission state does not become part of the guest checkpoint.
struct TextureCopyBatch {
    struct Copy {
        id<MTLBuffer> buffer = nil;
        MetalTransfer::Rows destination{};
    };
    PicaMetalNativeDrawLane* owner = nullptr;
    id<MTLCommandBuffer> command = nil;
    std::array<Copy, 2> copies{};
    std::size_t count = 0;
};
thread_local TextureCopyBatch texture_copy_batch;

bool HasTextureCopyBatch(const PicaMetalNativeDrawLane* lane) {
    return texture_copy_batch.count && texture_copy_batch.owner == lane;
}

MetalCommitCensus::Boundary::Snapshot CopyBoundarySnapshot(const PicaMetalNativeDrawLane* lane) noexcept {
    MetalCommitCensus::Boundary::Snapshot value{};
    if (!MetalCommitCensus::Boundary::Ready()) return value;
    if (!HasTextureCopyBatch(lane)) return value;
    value.count = texture_copy_batch.count;
    if (value.count > 2) { value.count = 3; return value; }
    for (std::size_t i=0;i<value.count;++i) {
        const auto range=texture_copy_batch.copies[i].destination.footprint;
        value.dest[i]=MetalCommitCensus::Boundary::Range::Physical(range.begin,range.end);
    }
    return value;
}

struct BytePublications {
    MetalGuestWrite dense{};
    std::vector<MetalGuestWrite> striped;

    std::span<const MetalGuestWrite> Writes() const {
        if (dense.writer)
            return {&dense, 1};
        return striped;
    }
};

BytePublications PrepareBytePublications(
    id<MTLCommandBuffer> command, id<MTLBuffer> buffer, const MetalTransfer::Rows& rows,
    u64 generation, std::shared_ptr<const MetalProducerPredecessors> predecessors) {
    const auto bytes = rows.footprint;
    const auto writer = std::make_shared<MetalSurfaceWriter>(
        buffer, command, generation, bytes.begin, bytes.end,
        [buffer, bytes](id<MTLCommandQueue>, id<MTLResource>, u64, PAddr begin, PAddr end,
                        std::span<u8> output) {
            const auto* data = static_cast<const u8*>(buffer.contents);
            if (!data || !bytes.Contains({begin, end}) || output.size() != end - begin)
                return false;
            std::memcpy(output.data(), data + (begin - bytes.begin), output.size());
            return true;
        },
        0, std::move(predecessors), buffer);
    BytePublications published;
    if (NativeMetalCost::ReduceCopyQueueWork() && rows.count == 1) {
        published.dense = {bytes.begin, bytes.end, writer};
    } else {
        published.striped.reserve(rows.count);
        for (u32 i = 0; i < rows.count; ++i) {
            const auto stripe = rows.Stripe(i);
            published.striped.push_back({stripe.begin, stripe.end, writer});
        }
    }
    return published;
}

bool SameBacking(const PicaMetalSurfaceView& a, const PicaMetalSurfaceView& b) {
    return a.texture == b.texture && a.backing_generation == b.backing_generation &&
           a.authoritative_bytes.begin == b.authoritative_bytes.begin &&
           a.authoritative_bytes.end == b.authoritative_bytes.end;
}

bool ValidRgba8(const PicaMetalNativeAttachment& attachment) {
    if (!attachment.rgba8)
        return true;
    const auto& layout = *attachment.rgba8;
    const auto& view = attachment.view;
    return layout.begin < layout.end && layout.begin == view.authoritative_bytes.begin &&
           layout.end == view.authoritative_bytes.end &&
           layout.width == view.texture.width && layout.height == view.texture.height &&
           view.texture.pixelFormat == MTLPixelFormatRGBA8Unorm &&
           layout.width && layout.height &&
           (layout.end - layout.begin) % 4 == 0 &&
           (layout.end - layout.begin) / 4 % layout.width == 0 &&
           (layout.end - layout.begin) / 4 / layout.width == layout.height &&
           (!layout.tiled || ((layout.width | layout.height) & 7u) == 0);
}

} // namespace

void RegisterNativeMetalTextureCopyBatch(PicaMetalNativeDrawLane& lane) {
    const auto* value = std::getenv("CARA_METAL_BATCH_TEXTURE_COPIES");
    if (!value || std::string_view(value) != "1")
        return;
    if (texture_copy_batch.owner)
        throw std::logic_error("Native Metal texture copy batch already owns this thread");
    texture_copy_batch.owner = &lane;
}

void UnregisterNativeMetalTextureCopyBatch(PicaMetalNativeDrawLane& lane) noexcept {
    if (texture_copy_batch.owner != &lane)
        return;
    NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchAbandoned, texture_copy_batch.count);
    texture_copy_batch = {};
}

void ReportNativeMetalTextureResidency(const std::string& path) {
    ReportDrawDisplayGeometry(path);
    ReportDrawDisplayJoint(path);
    if (!decoded_residency)
        return;
    const auto& c = *decoded_residency;
    std::ofstream out(path + "metal-texture-residency.csv");
    out << "counter,value\n"
        << "hits," << c.hits << '\n' << "misses," << c.misses << '\n'
        << "invalidations," << c.invalidations << '\n' << "evictions," << c.evictions << '\n'
        << "resident_levels," << c.entries.size() << '\n' << "resident_bytes," << c.bytes << '\n'
        << "vram_decodes," << c.vram_decodes << '\n' << "other_decodes," << c.other_decodes << '\n';
}

PicaMetalNativeDrawLane::PicaMetalNativeDrawLane(id<MTLCommandQueue> owner_queue,
                                               NSUInteger upload_page_bytes,
                                               GuestWriteNotice notice, GuestRamView ram_view_,
                                               id<MTLLibrary> scale_library, unsigned internal_scale,
                                               id<MTLComputePipelineState> copy_rows)
    : queue(owner_queue), shared_copy_rows(copy_rows), write_notice(std::move(notice)), ram_view(std::move(ram_view_)),
      submissions(queue, [this] { authority.RejectSubmittedWrites(); }),
      group(queue, upload_page_bytes, scale_library, internal_scale) {
    if(DrawDisplayGeometryEnabled()) {
        draw_display_geometry={};
        draw_display_geometry.owner=this;
    }
    if(DrawDisplayJointEnabled())draw_display_joint={};
    if(JointDeclineEvidenceEnabled())joint_declines={};
}

PicaMetalNativeDrawLane::~PicaMetalNativeDrawLane() {
    if (group.Resolution().Factor() > 1) {
        const auto& stats = group.Resolution().Stats();
        LOG_INFO(Render_OpenGL, "2x Metal resolution: {} raster groups, {} enhanced transfers, {} enhanced LCD scanouts",
                 stats.resolved_groups, stats.captured_transfers, stats.displayed_scanouts);
    }
    Abort();
}

void PicaMetalNativeDrawLane::Abort() noexcept {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Abort, CopyBoundarySnapshot(this), {});
    // Group cleanup enforces the same owner thread as normal encoding. Reject
    // authority before waiting so no failed renderer can resume guest access.
    authority.RejectSubmittedWrites();
    group.Abort();
    pending.reset();
    pending_color_import = nil;
    UnregisterNativeMetalTextureCopyBatch(*this);
    submissions.Abort();
    resident_color.reset();
    resident_depth.reset();
    previous_lcd = {};
    flush_readback.writer.reset();
    display_inputs.FinalizeAfterOriginalCleanup();
}

void PicaMetalNativeDrawLane::Record(const TexturedMetalDraw& draw, const PicaMetalDrawViews& views,
                                    const PicaMetalNativeAttachment& color,
                                    const PicaMetalNativeAttachment& depth) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Record, CopyBoundarySnapshot(this), {});
    NativeMetalCost::Scope cost(NativeMetalCost::Record);
    submissions.CheckThread();
    if (HasTextureCopyBatch(this))
        PublishPending();
    {
        NativeMetalCost::Scope retire(NativeMetalCost::RecordRetire);
        submissions.Retire(false);
    }
    const bool depth_owned = draw.unbacked_depth
        ? !depth.exporter && SameBacking(depth.view, unbacked_depth.view) && depth.view.texture
        : bool(depth.exporter);
    if (!color.exporter || !depth_owned || !SameBacking(color.view, views.color) ||
        !SameBacking(depth.view, views.depth_stencil) || !ValidRgba8(color) || depth.rgba8)
        submissions.Fail("Invalid native Metal attachment ownership");

    if (pending && (!SameBacking(pending->color.view, color.view) ||
                    !SameBacking(pending->depth.view, depth.view) || pending->color.rgba8 != color.rgba8))
        PublishPending();

    static const bool late_reserve = [] {
        const auto* value = std::getenv("CARA_METAL_LATE_DRAW_RESERVE");
        return value && std::string_view(value) == "1";
    }();
    for (;;) {
        // Metadata copying can allocate. Do it before Append records a draw.
        std::optional<Attachments> first_draw;
        if (!pending) {
            NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Draw);
            // The upload arena guards its own pages. Encoding a new command
            // does not need a submission slot until PublishPending commits it.
            if (!late_reserve)
                submissions.Reserve();
            else if (submissions.Full())
                NativeMetalCost::Count(NativeMetalCost::DrawEncodeWhileQueueFull, 1);
            first_draw.emplace(Attachments{color, depth});
        }

        NativeMetalCost::Scope append(NativeMetalCost::RecordAppend);
        const auto* deferred = first_draw ? depth.exporter.target<DeferredDepthExport>() : nullptr;
        std::optional<PicaDepthClearEncoding> clear;
        if (deferred && !*deferred->initialized)
            clear.emplace(PicaDepthClearEncoding{queue, depth.view.texture, deferred->clear_word});
        std::optional<PicaColorImportEncoding> color_import;
        if(pending_color_import) {
            if(pending || !first_draw || group.HasRecordedDraws())
                submissions.Fail("Pending color import cannot join an existing draw group");
            color_import.emplace(PicaColorImportEncoding{pending_color_import});
        }
        ScopedPicaColorImportEncoding color_scope(color_import ? &*color_import : nullptr);
        const auto result = [&] {
            if (!clear)
                return group.Append(draw, views);
            ScopedPicaDepthClearEncoding scope(&*clear);
            return group.Append(draw, views);
        }();
        if(color_import) {
            if(result!=PicaMetalDrawGroup::Result::Recorded || !color_import->adopted)
                submissions.Fail("Color import first draw was not adopted");
            pending_color_import=nil;
            NativeMetalCost::Count(NativeMetalCost::ColorImportFused,1);
            if(!reported_color_import_fusion) {
                LOG_INFO(Render_OpenGL,"Metal fused original color import into first draw command");
                reported_color_import_fusion=true;
            }
        }
        if (clear && result == PicaMetalDrawGroup::Result::Recorded) {
            if (!clear->encoded)
                submissions.Fail("Deferred native Metal depth clear was not encoded");
            *deferred->initialized = true;
            NativeMetalCost::Count(NativeMetalCost::DepthClearFused, 1);
        }
        append.Stop();
        if (result == PicaMetalDrawGroup::Result::Recorded) {
            static_assert(std::is_nothrow_move_assignable_v<decltype(pending)>);
            if (first_draw)
                pending = std::move(first_draw);
            NativeMetalCost::Scope invalidate(NativeMetalCost::RecordInvalidate);
            InvalidateAttachments(views.color_dirty, &color.view);
            InvalidateAttachments(views.depth_stencil_dirty, &depth.view);
            InvalidateDecodedTextures(queue, views.color_dirty.begin, views.color_dirty.end);
            InvalidateDecodedTextures(queue, views.depth_stencil_dirty.begin,
                                      views.depth_stencil_dirty.end);
            invalidate.Stop();
            NativeMetalCost::Scope notify(NativeMetalCost::RecordNotify);
            if (write_notice) {
                for (const auto dirty : {views.color_dirty, views.depth_stencil_dirty}) {
                    if (dirty.begin < dirty.end) {
                        if (dirty.end > std::numeric_limits<PAddr>::max())
                            submissions.Fail("Native draw address exceeds physical memory range");
                        write_notice(static_cast<PAddr>(dirty.begin), static_cast<PAddr>(dirty.end));
                    }
                }
            }
            return;
        }
        if (result != PicaMetalDrawGroup::Result::BoundaryRequired || !pending)
            submissions.Fail("Native Metal draw could not be admitted");
        PublishPending();
    }
}

void PicaMetalNativeDrawLane::RecordPica(
    const Pica::State& state, bool is_indexed, u16 selected_inputs, TexturedMetalDraw draw,
    const PicaMetalDrawViews& views, const PicaMetalNativeAttachment& color,
    const PicaMetalNativeAttachment& depth, const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::RecordPica, CopyBoundarySnapshot(this), {});
    submissions.CheckThread();
    if (HasTextureCopyBatch(this))
        PublishPending();
    submissions.Retire(false);
    const auto read = [&](PAddr first, std::span<u8> bytes) {
        if (bytes.size() > std::numeric_limits<PAddr>::max() - first)
            return false;
        const auto last = first + bytes.size();
        const auto aliases = [&](const PicaMetalNativeAttachment& attachment) {
            const auto region = attachment.view.authoritative_bytes;
            return first < region.end && region.begin < last;
        };
        if (pending && (aliases(pending->color) || aliases(pending->depth)))
            PublishPending();
        return authority.ReadIntoScratch(first, bytes, ram);
    };
    try {
        if (draw.vertex_mode != PicaMetalVertexMode::Packed)
            submissions.Fail("Native PICA draw needs the matching typed vertex producer");
        const auto inputs = CapturePicaMetalPackedInputs(state, is_indexed, selected_inputs, read);
        if (!inputs)
            submissions.Fail("Could not capture native packed PICA inputs");
        draw.packed_vertices = std::as_bytes(std::span(inputs->vertices));
        draw.expanded_indices = std::as_bytes(std::span(inputs->indices));
        draw.layout_uniform = std::as_bytes(std::span(inputs->layout));
        draw.vertex_count = inputs->vertex_count;
        Record(draw, views, color, depth);
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
}

namespace {

constexpr NSUInteger MaxBackingBytes = 16 * 1024 * 1024;
static_assert(DisplayInput::ByteBudget == MaxBackingBytes);
static_assert(DisplayInput::QueueMaxSlots == MetalQueuePolicy::MaxSlots);

bool RetireCachedInputsAtRecord() {
    static const bool enabled = [] {
        const auto* value = std::getenv("CARA_METAL_RETIRE_CACHED_INPUTS_AT_RECORD");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

MetalTransfer::Rows DenseRows(MetalTransfer::GuestInterval bytes) {
    return {bytes, bytes.Size(), bytes.Size(), 1};
}

} // namespace

id<MTLBuffer> PicaMetalNativeDrawLane::AllocateBytes(MetalTransfer::GuestInterval bytes, id<MTLBuffer> reusable) {
    if (bytes.begin >= bytes.end || bytes.Size() > MaxBackingBytes ||
        bytes.Size() > queue.device.maxBufferLength)
        return nil;
    constexpr MTLResourceOptions options =
        MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked;
    if (reusable) return reusable; // original range/device-limit checks above still run ONCE
    return [queue.device newBufferWithLength:bytes.Size() options:options];
}

void PicaMetalNativeDrawLane::Track(id<MTLCommandBuffer> command,
                                  std::shared_ptr<const PicaMetalValidationReceipt> validation,
                                  DisplayInput::Token display_input, std::uint64_t census_id) {
    PicaMetalDrawTicket ticket;
    ticket.command = command;
    ticket.validation = std::move(validation);
    ticket.display_input = display_input;
    ticket.command_census_id = census_id;
    submissions.Track(ticket);
}

void PicaMetalNativeDrawLane::SubmitSampledTextureBuild(id<MTLCommandBuffer> command) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::SampledBuild, CopyBoundarySnapshot(this), {});
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Sample);
    submissions.CheckThread();
    if (pending_color_import || HasTextureCopyBatch(this))
        PublishPending();
    if (!command || command.commandQueue != queue || !command.retainedReferences ||
        command.status != MTLCommandBufferStatusNotEnqueued)
        submissions.Fail("Invalid sampled Metal texture build");
    // Like the checked synchronous path, commit the private mip assembly
    // before the unsubmitted draw group. Its immutable source textures
    // cannot alias that group's attachments. Subsequent draws may sample
    // the new chain on the same queue without splitting the group.
    submissions.Retire(false);
    submissions.Reserve();
    try {
        MetalCommitCensus::Span census(MetalCommitCensus::Route::PrivateMip, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
        [command commit];
        census.Returned();
        Track(command, {}, {}, census.Id());
        NativeMetalCost::Count(NativeMetalCost::QueuedMipBuild, 1);
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
}

void PicaMetalNativeDrawLane::PublishBytes(id<MTLCommandBuffer> command, id<MTLBuffer> buffer,
                                          const MetalTransfer::Rows& rows, DisplayInput::Token display_input) {
    NativeMetalCost::Scope cost(NativeMetalCost::PublishBytesHost);
    if (NativeMetalCost::OverlapTransfers()) {
        NativeMetalCost::Scope reserve(NativeMetalCost::LateTransferReserve);
        // Command creation and encoding need no submitted slot. Keep the
        // original bounded queue and reserve before publishing any ownership.
        submissions.Retire(false);
        submissions.Reserve();
    }
    if (byte_generation == std::numeric_limits<u64>::max())
        submissions.Fail("Native Metal byte backing generation exhausted");

    if (submissions.Full())
        submissions.Fail("Native Metal transfer lacks a reserved submission slot");
    const auto bytes = rows.footprint;
    const auto published = PrepareBytePublications(command, buffer, rows, ++byte_generation,
                                                    submissions.Predecessors());
    const auto writes = published.Writes();

    try {
        MetalCommitCensus::Span census(MetalCommitCensus::Route::PublishBytes, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
        [command commit];
        census.Returned();
        Track(command, {}, display_input, census.Id());
        submissions.SealNativeWrites(writes);
        authority.Publish(writes);
        InvalidateAttachments({bytes.begin, bytes.end});
        for (const auto& write : writes)
            InvalidateDecodedTextures(queue, write.begin, write.end);
        if (write_notice) {
            for (const auto& write : writes)
                write_notice(write.begin, write.end);
        }
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
}

namespace {
bool JoinCheckedDepthImport() {
    static const bool on = [] {
        const auto* value = std::getenv("CARA_METAL_JOIN_CHECKED_DEPTH_IMPORT");
        return value && std::string_view(value) == "1";
    }();
    return on;
}
bool AsyncCheckedDepthImport() {
    static const bool enabled = [] {
        const auto* value = std::getenv("CARA_METAL_ASYNC_CHECKED_DEPTH_IMPORT");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

bool QueuePendingDepthExport() {
    static const bool enabled = [] {
        const auto* value = std::getenv("CARA_METAL_QUEUE_PENDING_DEPTH_EXPORT");
        return value && std::string_view(value) == "1";
    }();
    return enabled && AsyncCheckedDepthImport();
}

bool ValidatePresentationReceipts(const MetalProducerPredecessors& predecessors) {
    if (predecessors.count > predecessors.commands.size() ||
        predecessors.count > predecessors.validations.size())
        return false;
    for (std::size_t i = 0; i < predecessors.count; ++i) {
        const auto& receipt = predecessors.validations[i];
        if (receipt && (receipt->Command() != predecessors.commands[i] ||
                        receipt->Wait() != PicaMetalCompletion::Complete))
            return false;
    }
    return true;
}

struct JoinedDepthCheck {
    MetalGuestWriterRef producer;
    std::shared_ptr<const MetalSurfaceWriter> pending_source;
    PicaMetalValidationReceipt::Sources more_sources;
    id<MTLBuffer> errors = nil;
};
thread_local JoinedDepthCheck* active_depth_check = nullptr;
struct ScopedJoinedDepthCheck {
    JoinedDepthCheck* previous = active_depth_check;
    explicit ScopedJoinedDepthCheck(JoinedDepthCheck* check) { active_depth_check = check; }
    ~ScopedJoinedDepthCheck() { active_depth_check = previous; }
};
} // namespace

std::optional<MetalTransfer::ByteView> PicaMetalNativeDrawLane::ResolveBytes(
    id<MTLCommandBuffer> command, const MetalTransfer::Rows& rows, NSUInteger alignment,
    const MetalGuestAuthority::GuestReader& ram, ByteUse use,
    id<MTLComputePipelineState> copy_rows, DisplayInput::Scope* display_input) {
    const bool display_transfer = use == ByteUse::DisplayTransfer;
    NativeMetalCost::Scope cost(NativeMetalCost::ResolveBytesHost);
    const auto bytes = rows.footprint;
    if (!command || command.commandQueue != queue || !command.retainedReferences ||
        command.status != MTLCommandBufferStatusNotEnqueued || bytes.begin >= bytes.end ||
        bytes.Size() > MaxBackingBytes || !rows.count || !rows.width_bytes ||
        rows.width_bytes > rows.stride_bytes ||
        u64{rows.count - 1} * rows.stride_bytes + rows.width_bytes != bytes.Size())
        return std::nullopt;

    const auto current = authority.NativeSegments(bytes.begin, bytes.end);
    const auto raw = [&](const MetalGuestWrite& segment) -> const MetalSurfaceWriter* {
        const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(segment.writer.get());
        if (!writer || writer->Queue() != queue || !writer->RawGuestBuffer() ||
            writer->RawGuestBuffer().device != queue.device ||
            writer->RawGuestBuffer().hazardTrackingMode != MTLHazardTrackingModeTracked ||
            segment.begin < writer->RawGuestBegin() ||
            segment.end - writer->RawGuestBegin() > writer->RawGuestBuffer().length)
            return nullptr;
        if (writer->Status() != MetalGuestWriteStatus::Complete &&
            !submissions.IsTrackedProducer(writer->Command()))
            return nullptr;
        return writer;
    };
    const auto queue_texture_export = [&](const MetalGuestWrite& segment, PAddr first, PAddr last)
        -> id<MTLBuffer> {
        const bool packed = display_transfer && packed_color_export &&
                            NativeMetalCost::QueuePackedDisplayExports();
        const bool rgba = NativeMetalCost::QueueColorExports() && color_export &&
                          color_export->queue == queue;
        if (!packed && !rgba)
            return nil;
        const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(segment.writer.get());
        if (!writer || writer->Queue() != queue ||
            (writer->Status() != MetalGuestWriteStatus::Complete &&
             !submissions.IsTrackedProducer(writer->Command())))
            return nil;
        const auto resource = writer->Resource();
        if (![resource conformsToProtocol:@protocol(MTLTexture)])
            return nil;
        if (packed && writer->PackedColor()) {
            const auto buffer = EncodeQueuedPackedColorExport(
                command, packed_color_export, (id<MTLTexture>)resource,
                *writer->PackedColor(), {first, last});
            if (buffer) {
                NativeMetalCost::Count(NativeMetalCost::DisplayQueuedPackedExport, 1);
                NativeMetalCost::Count(NativeMetalCost::DisplayQueuedPackedBytes, last - first);
            }
            return buffer;
        }
        if (!rgba || !writer->Rgba8Layout())
            return nil;
        return EncodeQueuedColorExport(command, color_export->tiled_pack,
                                       (id<MTLTexture>)resource, *writer->Rgba8Layout(), {first,last});
    };
    const auto queue_depth_export = [&](const MetalGuestWrite& segment, PAddr first, PAddr last)
        -> id<MTLBuffer> {
        if (!active_depth_check || (active_depth_check->producer && !AsyncCheckedDepthImport()))
            return nil;
        const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(segment.writer.get());
        if (!writer || writer->Queue() != queue)
            return nil;
        const auto status = writer->Status();
        const bool pending = status == MetalGuestWriteStatus::Pending && QueuePendingDepthExport() &&
                             submissions.IsTrackedProducer(writer->Command());
        if (status != MetalGuestWriteStatus::Complete && !pending)
            return nil;

        const DepthExportProof* proof = nullptr;
        const auto& exporter = writer->Exporter();
        if (const auto* deferred = exporter.target<DeferredDepthExport>(); deferred && *deferred->initialized)
            proof = &deferred->proof;
        else if (const auto* checked = exporter.target<CheckedDepthExporter>())
            proof = &checked->proof;
        if (!proof || proof->texture != writer->Resource() ||
            proof->generation != writer->Generation() || !writer->Covers(first, last))
            return nil;
        // All spans share the same command and atomically OR into one
        // validation word. Keep each outstanding owner until that check retires.
        auto& joined = *active_depth_check;
        if (!joined.errors) {
            joined.errors = [queue.device newBufferWithLength:sizeof(u32)
                                                      options:MTLResourceStorageModeShared];
            if (!joined.errors)
                submissions.Fail("Could not allocate queued depth export validation");
            *static_cast<u32*>(joined.errors.contents) = 0;
        }
        const auto exported = EncodeQueuedCheckedDepthExport(command, proof->texture, proof->surface,
            {first,last}, proof->tiled_export, proof->depth_pack, joined.errors);
        if (!exported)
            submissions.Fail("Could not encode certified queued depth export");
        if (!joined.producer)
            joined.producer = segment.writer;
        if (pending) {
            if (!joined.pending_source) {
                joined.pending_source = {segment.writer, writer};
            } else if (joined.pending_source.get() != writer &&
                       std::ranges::none_of(joined.more_sources, [writer](const auto& source) {
                           return source.get() == writer;
                       })) {
                joined.more_sources.emplace_back(segment.writer, writer);
            }
            NativeMetalCost::Count(NativeMetalCost::QueuedPendingDepthExports, 1);
        }
        return exported;
    };

    if (use == ByteUse::TextureCopy && rows.count > 1) {
        static const bool borrow_striped_source = [] {
            const auto* value = std::getenv("CARA_METAL_BORROW_STRIPED_SOURCE");
            return value && std::string_view(value) == "1";
        }();
        if (borrow_striped_source && HasOneStripedSourceOwner(rows, current)) {
            if (const auto* writer = raw(current.front())) {
                const auto buffer = writer->RawGuestBuffer();
                const auto offset = bytes.begin - writer->RawGuestBegin();
                if (offset % alignment == 0 && bytes.end - writer->RawGuestBegin() <= buffer.length) {
                    NativeMetalCost::Count(NativeMetalCost::TextureCopyStripedSourceReuse, 1);
                    NativeMetalCost::Count(NativeMetalCost::TextureCopyStagingBytesAvoided, bytes.Size());
                    return MetalTransfer::ByteView{buffer, bytes, offset};
                }
            }
        }
    }

    // Common case: the last transfer produced the complete packed surface.
    if (current.size() == 1 && current.front().begin == bytes.begin &&
        current.front().end == bytes.end) {
        if (const auto* writer = raw(current.front())) {
            const auto offset = bytes.begin - writer->RawGuestBegin();
            if (offset % alignment == 0)
                return MetalTransfer::ByteView{writer->RawGuestBuffer(), bytes, offset};
        }
        if (active_depth_check && QueuePendingDepthExport() &&
            (rows.count == 1 || rows.width_bytes == rows.stride_bytes) && bytes.Size() % 4 == 0) {
            if (const auto exported = queue_depth_export(current.front(), bytes.begin, bytes.end))
                return MetalTransfer::ByteView{exported, bytes, 0};
        }
        static const bool direct_export = [] {
            const auto* value = std::getenv("CARA_METAL_DIRECT_EXPORT_CONSUMPTION");
            return value && std::string_view(value) == "1";
        }();
        // A dense source with one authoritative writer already exports the
        // exact packed interval at offset zero. Bind it directly instead of
        // blitting the result into a second buffer on the same command.
        if (direct_export && (rows.count == 1 || rows.width_bytes == rows.stride_bytes) &&
            bytes.Size() % 4 == 0) {
            if (const auto exported = queue_texture_export(current.front(), bytes.begin, bytes.end)) {
                NativeMetalCost::Count(NativeMetalCost::QueuedColorExportHost, 1);
                NativeMetalCost::Count(NativeMetalCost::DirectQueuedExport, 1);
                NativeMetalCost::Count(NativeMetalCost::DirectQueuedExportBytes, bytes.Size());
                return MetalTransfer::ByteView{exported, bytes, 0};
            }
        }
    }

    auto* lease = display_input && use == ByteUse::DisplayTransfer && alignment == 4 &&
        rows.count == 1 && rows.width_bytes == bytes.Size() && rows.stride_bytes == bytes.Size()
        ? display_input : nullptr;
    const auto buffer = AllocateBytes(bytes, lease ? lease->Borrow(bytes.Size()) : nil);
    if (lease) lease->Bind(buffer);
    auto* data = static_cast<u8*>(buffer.contents);
    if (!data)
        return std::nullopt;

    // Use ordered Metal blits for aligned raw leases. Other pieces must be
    // exported by their authoritative producer into private staging, never
    // reconstructed from underlying RAM or written back into guest memory.
    struct Copy {
        id<MTLBuffer> source;
        NSUInteger from, to, size;
    };
    std::vector<Copy> copies;
    auto owner = current.begin();
    const auto read_gap = [&](PAddr begin, PAddr end) {
        return begin == end || (ram && ram(begin, {data + (begin - bytes.begin), end - begin}));
    };
    for (u32 i = 0; i < rows.count; ++i) {
        const auto row = rows.Stripe(i);
        auto cursor = row.begin;
        while (owner != current.end() && owner->end <= cursor)
            ++owner;
        while (owner != current.end() && owner->begin < row.end) {
            const auto first = std::max(cursor, owner->begin);
            const auto last = std::min(row.end, owner->end);
            if (!read_gap(cursor, first))
                return std::nullopt;
            const auto* writer = raw(*owner);
            const NSUInteger to = first - bytes.begin;
            const NSUInteger size = last - first;
            const NSUInteger from = writer ? first - writer->RawGuestBegin() : 0;
            if (writer && ((from | to | size) & 3u) == 0) {
                copies.push_back({writer->RawGuestBuffer(), from, to, size});
            } else {
                auto exported = ((to | size) & 3u) == 0
                    ? queue_texture_export(*owner, first, last) : nil;
                const bool color_exported = exported != nil;
                if (!exported && ((to | size) & 3u) == 0)
                    exported = queue_depth_export(*owner, first, last);
                if (exported) {
                    if (color_exported)
                        NativeMetalCost::Count(NativeMetalCost::QueuedColorExportHost, 1);
                    copies.push_back({exported, 0, to, size});
                } else {
                    // Unaligned and depth spans retain the certified checked CPU read.
                    NativeMetalCost::Scope cost(NativeMetalCost::ExportSpanHost);
                    if (NativeMetalCost::Enabled()) {
                        const auto* source_writer =
                            dynamic_cast<const MetalSurfaceWriter*>(owner->writer.get());
                        auto kind = NativeMetalCost::ExportFallbackOther;
                        if (source_writer && source_writer->RawGuestBuffer()) {
                            kind = NativeMetalCost::ExportFallbackRawBuffer;
                        } else if (source_writer) {
                            const auto resource = source_writer->Resource();
                            if ([resource conformsToProtocol:@protocol(MTLTexture)]) {
                                const auto format = ((id<MTLTexture>)resource).pixelFormat;
                                kind = format == MTLPixelFormatDepth32Float ||
                                       format == MTLPixelFormatDepth32Float_Stencil8
                                           ? NativeMetalCost::ExportFallbackDepth
                                           : NativeMetalCost::ExportFallbackColor;
                            }
                        }
                        NativeMetalCost::Count(kind, 1);
                    }
                    const auto export_bytes = [&] {
                        return owner->writer->ExportGuestBytes(first, last, {data + to, size});
                    };
                    if (display_transfer && NativeMetalCost::Enabled()) {
                        using namespace NativeMetalCost;
                        const auto* surface = dynamic_cast<const MetalSurfaceWriter*>(owner->writer.get());
                        const auto resource = surface ? surface->Resource() : nil;
                        const auto format = [resource conformsToProtocol:@protocol(MTLTexture)]
                            ? ((id<MTLTexture>)resource).pixelFormat : MTLPixelFormatInvalid;
                        const auto phase = surface && surface->PackedColor() ? DisplayPackedExport :
                            format == MTLPixelFormatRGBA8Unorm ? DisplayRgbaExport :
                            format == MTLPixelFormatDepth32Float_Stencil8 ? DisplayDepthExport :
                            DisplayOtherExport;
                        Scope display_export(phase);
                        if (!export_bytes())
                            return std::nullopt;
                    } else if (!export_bytes()) {
                        return std::nullopt;
                    }
                }
            }
            cursor = last;
            if (owner->end > row.end)
                break;
            ++owner;
        }
        if (!read_gap(cursor, row.end))
            return std::nullopt;
    }
    static const bool gather_rows = [] {
        const auto* value = std::getenv("CARA_METAL_GATHER_RESOLVED_ROWS");
        return value && std::string_view(value) == "1";
    }();
    static const bool gather_shared_rows = [] {
        const auto* value = std::getenv("CARA_METAL_GATHER_SHARED_RESOLVED_ROWS");
        return value && std::string_view(value) == "1";
    }();
    const bool using_shared_copy_rows = gather_rows && gather_shared_rows && !copy_rows;
    if (using_shared_copy_rows)
        copy_rows = shared_copy_rows;
    if (gather_rows && copy_rows && copy_rows.device == queue.device) {
        const auto plan = MetalTransfer::PlanTwoSourceCopyRows<id<MTLBuffer>>(
            std::span<const Copy>{copies});
        bool usable = plan.has_value();
        if (plan) {
            for (std::size_t k = 0; k < plan->count; ++k) {
                const auto& run = plan->runs[k];
                const auto source_bytes = (run.count - 1) * run.source_stride + run.width;
                const auto destination_bytes = (run.count - 1) * run.destination_stride + run.width;
                usable = usable && run.source && run.source != buffer && !run.source.heap &&
                    run.source.device == queue.device &&
                    run.source.hazardTrackingMode == MTLHazardTrackingModeTracked &&
                    run.from <= run.source.length && source_bytes <= run.source.length - run.from &&
                    run.to <= buffer.length && destination_bytes <= buffer.length - run.to;
            }
        }
        if (usable) {
            for (std::size_t k = 0; k < plan->count; ++k) {
                const auto& run = plan->runs[k];
                if (!MetalTransfer::EncodeResolvedByteRows(command, copy_rows, run.source, run.from,
                        buffer, run.to, static_cast<u32>(run.width),
                        static_cast<u32>(run.source_stride),
                        static_cast<u32>(run.destination_stride), static_cast<u32>(run.count)))
                    submissions.Fail("Could not encode checked Metal row gather");
            }
            NativeMetalCost::Count(NativeMetalCost::ResolveRowGatherPlans, 1);
            NativeMetalCost::Count(NativeMetalCost::ResolveRowGatherCopies, copies.size());
            NativeMetalCost::Count(NativeMetalCost::ResolveRowGatherDispatches, plan->count);
            if (using_shared_copy_rows) {
                NativeMetalCost::Count(NativeMetalCost::ResolveSharedRowGatherPlans, 1);
                static thread_local bool reported_shared = false;
                if (!reported_shared) {
                    LOG_INFO(Render_OpenGL, "Metal gathered checked rows using shared copy pipeline");
                    reported_shared = true;
                }
            }
            static thread_local bool reported = false;
            if (!reported) {
                LOG_INFO(Render_OpenGL, "Metal gathered checked resolved rows with original word-copy kernel");
                reported = true;
            }
            if (lease) lease->Returned();
            return MetalTransfer::ByteView{buffer, bytes, 0};
        }
    }
    if (!copies.empty()) {
        const auto blit = [command blitCommandEncoder];
        if (!blit)
            return std::nullopt;
        for (const auto& copy : copies)
            [blit copyFromBuffer:copy.source sourceOffset:copy.from
                       toBuffer:buffer destinationOffset:copy.to size:copy.size];
        [blit endEncoding];
    }
    if (lease) lease->Returned();
    return MetalTransfer::ByteView{buffer, bytes, 0};
}

id<MTLTexture> PicaMetalNativeDrawLane::ResolveRgba8(const MetalRgba8Layout& layout,
                                                       u64* backing_generation) {
    if (resident_color && resident_color->rgba8 == layout) {
        if (backing_generation)
            *backing_generation = resident_color->view.backing_generation;
        return resident_color->view.texture;
    }
    PAddr cursor = layout.begin;
    u64 generation = 0;
    id<MTLTexture> texture = nil;
    for (const auto& segment : authority.NativeSegments(layout.begin, layout.end)) {
        const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(segment.writer.get());
        if (segment.begin != cursor || !writer || writer->Queue() != queue ||
            writer->Rgba8Layout() != layout ||
            (writer->Status() != MetalGuestWriteStatus::Complete &&
             !submissions.IsTrackedProducer(writer->Command())))
            return nil;
        const auto resource = writer->Resource();
        if (![resource conformsToProtocol:@protocol(MTLTexture)] ||
            (texture && (texture != resource || generation != writer->Generation())))
            return nil;
        texture = (id<MTLTexture>)resource;
        generation = writer->Generation();
        cursor = segment.end;
    }
    if (cursor != layout.end)
        return nil;
    if (backing_generation)
        *backing_generation = generation;
    return texture;
}

#if defined(CARA_PRIVATE_METAL_TRANSFERS)
void PicaMetalNativeDrawLane::Fill(MetalTransfer::FillRegisters registers,
                                  const MetalTransfer::Pipelines& pipelines) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Fill, CopyBoundarySnapshot(this), {});
    NativeMetalCost::Scope cost(NativeMetalCost::Transfer);
    NativeMetalCost::Scope kind(NativeMetalCost::FillHost);
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Fill);
    PublishPending();
    const auto plan = MetalTransfer::PlanFill(registers);
    if (!plan)
        submissions.Fail("Unsupported native Metal fill");
    static const bool reuse_fills = [] {
        const auto* value = std::getenv("CARA_METAL_REUSE_COMPLETED_FILLS");
        return value && std::string_view(value) == "1";
    }();
    // Retain immutable bytes from successful GPU fills. A hit publishes a new
    // byte lease, with current FIFO dependencies, at the original destination.
    struct FillBacking {
        id<MTLBuffer> buffer;
        id<MTLCommandBuffer> producer;
        u32 size, pattern, period;
    };
    struct FillCache {
        id<MTLCommandQueue> queue;
        std::array<FillBacking, 16> entries{};
        std::size_t next = 0;
    };
    constexpr u32 max_cached_fill_size = 1024 * 1024;
    thread_local std::unique_ptr<FillCache> cached_fills;
    FillCache* cache = nullptr;
    FillBacking* hit = nullptr;
    const u32 size = plan->destination.Size();
    if (reuse_fills && size <= max_cached_fill_size) {
        if (!cached_fills || cached_fills->queue != queue) {
            cached_fills = std::make_unique<FillCache>();
            cached_fills->queue = queue;
        }
        cache = cached_fills.get();
        for (auto& entry : cache->entries) {
            if (entry.buffer && entry.size == size && entry.pattern == plan->little_endian_pattern &&
                entry.period == plan->pattern_bytes &&
                entry.producer.status == MTLCommandBufferStatusCompleted && !entry.producer.error) {
                hit = &entry;
                break;
            }
        }
    }

    id<MTLBuffer> buffer = nil;
    if (hit) {
        submissions.Retire(false);
        static const bool fill_lease = [] {
            const auto* value = std::getenv("CARA_METAL_FILL_LEASE_NO_RESERVE");
            return value && std::string_view(value) == "1";
        }();
        if (!fill_lease)
            submissions.Reserve();
        else if (submissions.Full())
            NativeMetalCost::Count(NativeMetalCost::FillLeaseFullQueue, 1);
        if (byte_generation == std::numeric_limits<u64>::max())
            submissions.Fail("Native Metal byte backing generation exhausted");
        const auto before = submissions.Predecessors();
        // The bytes already exist. The latest in-flight command provides the
        // same FIFO visibility and error ordering that a new fill would have.
        const auto completion = before ? before->commands[before->count - 1] : hit->producer;
        buffer = hit->buffer;
        const auto published = PrepareBytePublications(
            completion, buffer, DenseRows(plan->destination), ++byte_generation, before);
        try {
            submissions.SealNativeWrites(published.Writes());
            authority.Publish(published.Writes());
            InvalidateAttachments({plan->destination.begin, plan->destination.end});
            InvalidateDecodedTextures(queue, plan->destination.begin, plan->destination.end);
            if (write_notice)
                write_notice(plan->destination.begin, plan->destination.end);
        } catch (...) {
            submissions.RejectWrites();
            throw;
        }
        NativeMetalCost::Count(NativeMetalCost::FillBackingHits, 1);
    } else {
        if (!NativeMetalCost::OverlapTransfers())
            submissions.Reserve();
        buffer = AllocateBytes(plan->destination);
        const auto command = [queue commandBuffer];
        if (!buffer || !MetalTransfer::EncodeFill(command, pipelines, registers,
                                                  {buffer, plan->destination, 0}))
            submissions.Fail("Could not encode native Metal fill");
        PublishBytes(command, buffer, DenseRows(plan->destination));
        if (cache) {
            cache->entries[cache->next] = {buffer, command, size, plan->little_endian_pattern,
                                          plan->pattern_bytes};
            cache->next = (cache->next + 1) % cache->entries.size();
            NativeMetalCost::Count(NativeMetalCost::FillBackingMisses, 1);
        }
    }
    // Detile reverses the guest little-endian bytes into S,Dhi,Dmid,Dlo.
    // Only depth endpoints can use a clear without any rounding difference.
    const u32 depth = plan->little_endian_pattern & 0x00ffffffu;
    if (plan->pattern_bytes == 4 && (depth == 0 || depth == 0x00ffffffu)) {
        if (auto* history = ActiveDepthFills(queue)) {
            history->fills[history->next] = {buffer, plan->little_endian_pattern};
            history->next = (history->next + 1) % history->fills.size();
        }
    }
}

void PicaMetalNativeDrawLane::CopyTexture(
    MetalTransfer::TextureCopyRegisters registers, const MetalTransfer::Pipelines& pipelines,
    const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Copy, CopyBoundarySnapshot(this), {});
    NativeMetalCost::Scope cost(NativeMetalCost::Transfer);
    NativeMetalCost::Scope kind(NativeMetalCost::TextureCopyHost);
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Copy);
    const bool had_batch = HasTextureCopyBatch(this);
    const bool may_batch = texture_copy_batch.owner == this && write_notice;
    const auto publish_pending = [&] {
        NativeMetalCost::Scope publishing(NativeMetalCost::CopyPublishPending);
        PublishPending();
    };
    const auto reserve_immediate = [&] {
        if (!NativeMetalCost::OverlapTransfers()) {
            NativeMetalCost::Scope reserve(NativeMetalCost::CopyReserve);
            submissions.Reserve();
        }
    };
    if (!had_batch)
        publish_pending();
    if (!may_batch)
        reserve_immediate();
    NativeMetalCost::Scope planning(NativeMetalCost::CopyPlan);
    const auto plan = MetalTransfer::PlanTextureCopy(registers);
    planning.Stop();
    if (!plan) {
        if (had_batch)
            publish_pending();
        submissions.Fail("Unsupported native Metal texture copy");
    }
    MetalCommitCensus::Boundary::ObservePlan(CopyBoundarySnapshot(this),
        MetalCommitCensus::Boundary::Range::Physical(plan->source.footprint.begin,plan->source.footprint.end),
        MetalCommitCensus::Boundary::Range::Physical(plan->destination.footprint.begin,plan->destination.footprint.end));
    const auto destination = plan->destination.footprint;
    const bool defer = may_batch && destination.begin >= Memory::VRAM_PADDR &&
                       destination.end <= Memory::VRAM_PADDR_END;
    // A second copy can consume a committed producer, never the still-open
    // batch. Using full footprints is conservative even for padded rows.
    const bool hazard = had_batch &&
        (texture_copy_batch.copies[0].destination.footprint.Overlaps(plan->source.footprint) ||
         texture_copy_batch.copies[0].destination.footprint.Overlaps(destination));
    if (hazard)
        NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchHazards, 1);
    if (had_batch && (!defer || hazard))
        publish_pending();
    if (may_batch && !defer)
        reserve_immediate();
    const bool dense = plan->source.count == 1 && plan->destination.count == 1;
    if (dense)
        NativeMetalCost::Count(NativeMetalCost::CopyDense, 1);
    NativeMetalCost::Scope allocate(NativeMetalCost::CopyAllocate);
    const auto command = defer && HasTextureCopyBatch(this) ? texture_copy_batch.command
                                                            : [queue commandBuffer];
    MetalApiObserve::Span copy_allocate_span(MetalApiObserve::Site::CopyAllocateHelper);
    const auto buffer = AllocateBytes(destination);
    copy_allocate_span.Stop(buffer != nil, destination.Size());
    allocate.Stop();
    NativeMetalCost::Scope resolve(NativeMetalCost::CopyResolve);
    const auto source = ResolveBytes(command, plan->source, 4, ram, ByteUse::TextureCopy, pipelines.copy_rows);
    resolve.Stop();
    NativeMetalCost::Scope encode(NativeMetalCost::CopyEncode);
    if (!buffer || !source ||
        !MetalTransfer::EncodeTextureCopy(command, pipelines, registers, *source,
                                          {buffer, destination, 0}))
        submissions.Fail("Could not encode native Metal texture copy");
    encode.Stop();
    NativeMetalCost::Count(NativeMetalCost::TextureCopyCommands, 1);
    NativeMetalCost::Count(NativeMetalCost::TextureCopyPayloadBytes, plan->payload_bytes);
    if (defer) {
        // Mark each exact destination stripe before returning to the existing
        // PPF path. Any guest access through a marked page reaches the original
        // flush/invalidate route, which submits the batch before observing data.
        try {
            for (u32 i = 0; i < plan->destination.count; ++i) {
                const auto stripe = plan->destination.Stripe(i);
                write_notice(stripe.begin, stripe.end);
            }
        } catch (...) {
            submissions.RejectWrites();
            throw;
        }
        auto& batch = texture_copy_batch;
        batch.command = command;
        batch.copies[batch.count++] = {buffer, plan->destination};
        MetalCommitCensus::Boundary::Queued(CopyBoundarySnapshot(this));
        NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchQueued, 1);
        if (batch.count == batch.copies.size()) {
            NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchFull, 1);
            PublishPending();
        }
        return;
    }

    NativeMetalCost::Scope publish(NativeMetalCost::CopyPublish);
    PublishBytes(command, buffer, plan->destination);
}

// WORK IN PROGRESS: isolated source, not compiled/integrated/released.
bool PicaMetalNativeDrawLane::TryJointRgb565Display(
    MetalTransfer::DisplayTransferRegisters regs) {
    if(!DrawDisplayJointEnabled())return false;
    auto& stats=draw_display_joint;
    AddJoint(stats.candidates);
    if(!pending || !group.HasRecordedDraws() || pending_color_import ||
       HasTextureCopyBatch(this) || group.Resolution().Factor()!=1 ||
       (regs.flags&~1u)!=0x2000u || regs.address_override_enabled ||
       !regs.input_width || !regs.input_height ||
       ((regs.input_width|regs.input_height)&7u) ||
       regs.input_width!=regs.output_width || regs.input_height!=regs.output_height) {
        AddJoint(stats.shape_reject);return false;
    }
    const auto pixels=u64{regs.input_width}*regs.input_height;
    if(pixels>MaxBackingBytes/4u) {AddJoint(stats.shape_reject);return false;}
    const auto from=MetalTransfer::AlignedGuestInterval(regs.source_address,pixels*4u);
    const auto to=MetalTransfer::AlignedGuestInterval(regs.destination_address,pixels*2u);
    if(!from || !to || from->Overlaps(*to) ||
       from->begin<Memory::VRAM_PADDR || from->end>Memory::VRAM_PADDR_END ||
       to->begin<Memory::VRAM_PADDR || to->end>Memory::VRAM_PADDR_END) {
        AddJoint(stats.shape_reject);return false;
    }
    // Protect the complete depth backing even when this group did not dirty
    // depth. A guest alias cannot be ignored because no new depth write exists.
    const auto full_depth=pending->depth.view.authoritative_bytes;
    if(full_depth.begin>full_depth.end || full_depth.end>std::numeric_limits<PAddr>::max() ||
       (full_depth.begin<full_depth.end && to->begin<full_depth.end && full_depth.begin<to->end)) {
        AddJoint(draw_display_joint.shape_reject);return false;
    }
    const auto& color=pending->color;
    const auto& view=color.view;
    const auto texture=view.texture;
    if(!resident_color || !SameBacking(resident_color->view,view) ||
       resident_color->rgba8!=color.rgba8 || !color.rgba8 ||
       !ValidRgba8(color) || !texture || texture.device!=queue.device ||
       texture.textureType!=MTLTextureType2D || texture.sampleCount!=1 ||
       texture.mipmapLevelCount!=1 || texture.arrayLength!=1 ||
       texture.hazardTrackingMode!=MTLHazardTrackingModeTracked ||
       texture.storageMode==MTLStorageModeMemoryless || texture.framebufferOnly ||
       texture.heap || texture.buffer || texture.parentTexture || texture.iosurface ||
       !(texture.usage&MTLTextureUsageShaderRead) ||
       color.rgba8->begin!=from->begin || color.rgba8->end!=from->end ||
       color.rgba8->width!=regs.input_width || color.rgba8->height!=regs.input_height ||
       !color.rgba8->tiled) {AddJoint(stats.shape_reject);return false;}
    // The private group metadata is checked before any seal. It never becomes
    // accepted guest authority or a committed producer while NotEnqueued.
    const auto& metadata=group.pending;
    if(!metadata.command || metadata.count==0 || metadata.count>64 ||
       metadata.count>metadata.Publications().size() || metadata.validation ||
       metadata.command.commandQueue!=queue || !metadata.command.retainedReferences ||
       metadata.command.status!=MTLCommandBufferStatusNotEnqueued ||
       !submissions.native_queue_identity ||
       submissions.native_last_serial==std::numeric_limits<u64>::max()) {
        AddJoint(stats.shape_reject);return false;
    }
    const auto first=metadata.Publications().front();
    const auto observe_decline = [&](JDE::Key key, bool inspect_authority) noexcept {
        if (!JointDeclineEvidenceEnabled()) return;
        // Required BEFORE reading regions/materialized/oldwriter identity.
        if (std::this_thread::get_id() != authority.lane) {
            joint_declines.Observe(key, false); return;
        }
        if (inspect_authority) {
            if (key.requested_begin >= key.requested_end || key.slot > 2 ||
                key.requested_end > std::numeric_limits<PAddr>::max()) {
                key.reason = 0; joint_declines.Observe(key, true); return;
            }
            key.lookup = 0; key.found_begin = 0; key.found_end = 0; key.native_proof = 0;
            key.materialized = JDE::U64(authority.materialized.empty()
                ? JDE::Materialized::Empty : JDE::Materialized::Nonempty);
            auto found = authority.regions.lower_bound(static_cast<PAddr>(key.requested_begin));
            if (found != authority.regions.end() && found->first == key.requested_begin) {
                key.lookup = JDE::U64(JDE::Lookup::ExactStart);
            } else {
                if (found != authority.regions.begin()) {
                    const auto previous = std::prev(found);
                    if (previous->first < key.requested_begin && key.requested_begin < previous->second.end) {
                        found = previous; key.lookup = JDE::U64(JDE::Lookup::Containing);
                    }
                }
                if (!key.lookup) key.lookup = JDE::U64(found == authority.regions.end()
                    ? JDE::Lookup::NoNode : JDE::Lookup::NextAfterGap);
            }
            if (key.lookup >= JDE::U64(JDE::Lookup::ExactStart)) {
                key.found_begin = found->first; key.found_end = found->second.end;
                // NativePublishProof is existing NONVIRTUAL noexcept self-bound
                // scalar access. Never call Status/Covers/Residency/Export here.
                key.native_proof = JDE::U64(found->second.writer && found->second.writer->NativePublishProof()
                    ? JDE::Proof::Present : JDE::Proof::Absent);
            }
        }
        joint_declines.Observe(key, true);
    };
    const auto base_decline_key=[&] {
        JDE::Key key{};
        key.flags=regs.flags;key.source_begin=from->begin;key.source_end=from->end;
        key.first_color_begin=first.color.bytes.begin;key.first_color_end=first.color.bytes.end;
        key.first_depth_begin=first.depth_stencil.bytes.begin;
        key.first_depth_end=first.depth_stencil.bytes.end;
        return key;
    };

    const auto equal=[](const PicaMetalWriter& a,const PicaMetalWriter& b) {
        return a.backing_generation==b.backing_generation &&
            a.bytes.begin==b.bytes.begin && a.bytes.end==b.bytes.end;
    };
    for(std::size_t i=0;i<metadata.count;++i)
        if(!equal(first.color,metadata.Publications()[i].color) ||
           !equal(first.depth_stencil,metadata.Publications()[i].depth_stencil)) {
            AddJoint(stats.record_reject);
            auto key=base_decline_key();key.reason=JDE::U64(JDE::Reason::RecordMismatch);
            observe_decline(key,false);return false;
        }
    if(first.color.bytes.begin!=view.authoritative_bytes.begin ||
       first.color.bytes.end!=view.authoritative_bytes.end ||
       first.color.backing_generation!=view.backing_generation) {
        AddJoint(stats.record_reject);
            auto key=base_decline_key();key.reason=JDE::U64(JDE::Reason::RecordCoverage);
            observe_decline(key,false);return false;
    }
    const auto dirty=[](const PicaMetalWriter& w) {
        return w.bytes.begin!=0 || w.bytes.end!=0;
    };
    std::array<MetalGuestAuthority::ExactBounds,3> bounds{};
    std::size_t draw_winners=1;
    bounds[0]={static_cast<PAddr>(first.color.bytes.begin),static_cast<PAddr>(first.color.bytes.end)};
    if(dirty(first.depth_stencil)) {
        const auto& depth=pending->depth.view;
        if(first.depth_stencil.bytes.begin!=depth.authoritative_bytes.begin ||
           first.depth_stencil.bytes.end!=depth.authoritative_bytes.end ||
           first.depth_stencil.backing_generation!=depth.backing_generation ||
           depth.authoritative_bytes.end>std::numeric_limits<PAddr>::max()) {
            AddJoint(stats.record_reject);
            auto key=base_decline_key();key.reason=JDE::U64(JDE::Reason::RecordCoverage);
            observe_decline(key,false);return false;
        }
        bounds[draw_winners++]={static_cast<PAddr>(first.depth_stencil.bytes.begin),
                               static_cast<PAddr>(first.depth_stencil.bytes.end)};
    }
    bounds[draw_winners]={to->begin,to->end};
    submissions.CheckThread();
    if(!authority.CanPrepareExactBounds(std::span(bounds).first(draw_winners+1))) {
        AddJoint(stats.authority_reject);
        if(!authority.materialized.empty())AddJoint(stats.materialized_reject);
        if(JointDeclineEvidenceEnabled())
            for(std::size_t i=0;i<draw_winners+1;++i) {
                auto key=base_decline_key();key.reason=JDE::U64(JDE::Reason::Authority);
                key.slot=i;key.requested_begin=bounds[i].begin;key.requested_end=bounds[i].end;
                observe_decline(key,true);
            }
        return false;
    }
    // PreparedExact requires native publication proofs after commit. An older
    // generic producer is valid for the legacy path, but cannot close the native
    // dependency graph. Reject it BEFORE sealing or allocating the snapshot.
    // Match Predecessors/Track provenance checks without allocation or callbacks.
    if(!submissions.native_queue_identity ||
       submissions.native_last_serial==std::numeric_limits<u64>::max() ||
       submissions.count>PicaMetalSubmissionQueue::MaxCapacity ||
       submissions.first>=PicaMetalSubmissionQueue::MaxCapacity) {
        AddJoint(stats.shape_reject);return false;
    }
    for(std::size_t i=0;i<submissions.count;++i) {
        const auto k=(submissions.first+i)&(PicaMetalSubmissionQueue::MaxCapacity-1);
        const auto& p=submissions.native_commands[k];
        if(p.queue!=submissions.native_queue_identity || !p.serial ||
           p.serial>submissions.native_last_serial || !submissions.in_flight[k].command ||
           p.command==(__bridge const void*)metadata.command ||
           p.command!=(__bridge const void*)submissions.in_flight[k].command ||
           p.receipt!=submissions.in_flight[k].validation.get()) {
            AddJoint(stats.shape_reject);return false;
        }
    }
    // Retirement can only remove existing slots on this owner thread.
    // No new generic producer can appear between this guard and Track.
    submissions.Retire(false);
    submissions.Reserve();
    if(submissions.Full())submissions.Fail("Joint display has no reserved draw slot");
    // From this point no unsupported fallback is allowed. All errors retain
    // the original prefix/fault ownership instead of retrying the handler.
    const auto before=submissions.Predecessors();
    const auto sealed=[&] {
        try {return group.SealDisplayPrefix();}
        catch(...) {submissions.RejectWrites();throw;}
    }();
    if(!sealed)submissions.Fail("Could not seal original native Metal draw prefix");
    const auto count=metadata.count;
    static const bool dedup=[] {
        const auto* v=std::getenv("CARA_METAL_DEDUP_DRAW_PUBLICATIONS");
        return v && std::string_view(v)=="1";
    }();
    const auto logical_count=dedup?std::size_t{1}:count;
    if(dedup && count>1)
        NativeMetalCost::Count(NativeMetalCost::DrawWritesElided,(count-1)*
            (unsigned(dirty(first.color))+unsigned(dirty(first.depth_stencil))));
    static const bool reuse_publications=[] {
        const auto* v=std::getenv("CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS");
        return v && std::string_view(v)=="1";
    }();
    const bool small_publication=reuse_publications && logical_count==1;
    std::vector<MetalGuestWrite> legacy_draw_storage;
    std::array<MetalGuestWrite,2> small_draw_storage{};
    std::size_t small_count=0;
    std::span<const MetalGuestWrite> legacy_draw_writes;
    std::array<MetalGuestWrite,3> winners{};
    MetalGuestAuthority::PreparedExact prefix_only;
    bool prefix_prepared=false;
    const auto commit_draw=[&]() -> const PicaMetalDrawTicket& {
        NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Draw);
        auto ticket=group.Commit();
        if(!ticket)submissions.Fail("Joint display draw prefix did not submit");
        const auto& submitted=submissions.Track(*ticket);
        ValidateMetalDrawTicket(submitted);
        NativeMetalCost::Count(NativeMetalCost::Submits,1);
        NativeMetalCost::Count(NativeMetalCost::PublishDraws,submitted.count);
        NativeMetalCost::Count(NativeMetalCost::DrawPublishFromDisplay,1);
        if(submitted.count==NativeMetalCost::DrawGroupLimit())
            NativeMetalCost::Count(NativeMetalCost::DrawGroupsAtCapacity,1);
        return submitted;
    };
    try {
        // Preserve the existing vector allocation, construction order and ALL
        // original Seal/ValidatePublication inputs when dedup policy is OFF.
        if(!small_publication)legacy_draw_storage.reserve(count*2);
        const auto add_write=[&](MetalGuestWrite write) {
            if(small_publication)small_draw_storage[small_count++]=std::move(write);
            else legacy_draw_storage.push_back(std::move(write));
        };
        for(std::size_t i=0;i<logical_count;++i) {
            const auto& publication=metadata.Publications()[i];
            if(auto write=MakeMetalDrawWrite(metadata,publication.color,
                 pending->color.view,pending->color.exporter,0,before,pending->color.rgba8))
                add_write(std::move(*write));
            if(auto write=MakeMetalDrawWrite(metadata,publication.depth_stencil,
                 pending->depth.view,pending->depth.exporter,0,before,pending->depth.rgba8))
                add_write(std::move(*write));
        }
        legacy_draw_writes=small_publication
            ? std::span<const MetalGuestWrite>(small_draw_storage).first(small_count)
            : std::span<const MetalGuestWrite>(legacy_draw_storage);
        for(const auto& write:legacy_draw_writes)
            for(std::size_t i=0;i<draw_winners;++i)
                if(write.begin==bounds[i].begin && write.end==bounds[i].end)winners[i]=write;
        if(!authority.PrepareExact(std::span(winners).first(draw_winners),draw_winners,prefix_only))
            throw std::logic_error("Original draw exact publication changed during preparation");
        prefix_prepared=true;
    } catch(...) {
        const auto error=std::current_exception();
        // Prefix preparation itself failed: never retry the failed allocation.
        // Earlier actual command/Track failures still take precedence.
        commit_draw();
        submissions.RejectWrites();
        std::rethrow_exception(error);
    }
    id<MTLBuffer> output=nil;
    id<MTLComputePipelineState> pipeline=nil;
    id<MTLComputeCommandEncoder> encoder=nil;
    MetalGuestAuthority::PreparedExact combined;
    try {
        static std::mutex lock;
        static id<MTLComputePipelineState> cached;
        {
            const std::lock_guard guard(lock);
            if(!cached || cached.device!=queue.device) {
                cached=nil;
                const auto url=[NSBundle.mainBundle URLForResource:@"cara-pica" withExtension:@"metallib"];
                const auto library=url?[queue.device newLibraryWithURL:url error:nullptr]:nil;
                const auto function=[library newFunctionWithName:@"cara_pica_display_texture_rgba8_to_linear_rgb565"];
                if(function)cached=[queue.device newComputePipelineStateWithFunction:function error:nullptr];
            }
            pipeline=cached;
        }
        if(!pipeline || pipeline.device!=queue.device || pipeline.maxTotalThreadsPerThreadgroup<64)
            throw std::runtime_error("Could not prepare native Metal RGB565 display pipeline");
        output=AllocateBytes(*to);
        if(!output || output.length!=to->Size() || output.device!=queue.device ||
           output.storageMode!=MTLStorageModeShared ||
           output.hazardTrackingMode!=MTLHazardTrackingModeTracked || output.heap ||
           byte_generation==std::numeric_limits<u64>::max())
            throw std::runtime_error("Could not prepare native Metal RGB565 display backing");
        // Exactly the original dense publication, with original draw receipt
        // inherited on the SAME command. Never use the command as predecessor.
        const auto next_generation=byte_generation+1;
        winners[draw_winners]={to->begin,to->end,std::make_shared<MetalSurfaceWriter>(
            output,metadata.command,next_generation,to->begin,to->end,
            [output,bytes=*to](id<MTLCommandQueue>,id<MTLResource>,u64,PAddr begin,PAddr end,
                              std::span<u8> destination) {
                const auto* data=static_cast<const u8*>(output.contents);
                if(!data || !bytes.Contains({begin,end}) || destination.size()!=end-begin)return false;
                std::memcpy(destination.data(),data+(begin-bytes.begin),destination.size());return true;
            },0,before,output,std::nullopt,std::nullopt,metadata.validation)};
        if(!authority.PrepareExact(std::span(winners).first(draw_winners+1),draw_winners,combined) ||
           !authority.ValidateExactBeforeAppend(prefix_only) ||
           !authority.ValidateExactBeforeAppend(combined) || !group.IsCurrentDisplayPrefix(*sealed))
            throw std::logic_error("Joint display private source or publication became stale");
        encoder=[metadata.command computeCommandEncoder];
        if(!encoder)throw std::runtime_error("Could not start joint native Metal RGB565 display");
    } catch(...) {
        const auto error=std::current_exception();
        if(encoder)[encoder endEncoding];
        if(!prefix_prepared)submissions.Fail("Joint display lost original prepared prefix");
        commit_draw();
        submissions.SealNativeWrites(legacy_draw_writes);
        authority.ApplyExactPhase(prefix_only,false,legacy_draw_writes);
        pending.reset();
        submissions.RejectWrites();
        std::rethrow_exception(error);
    }
    // No recoverable fallback or second execution exists after suffix append.
    try {
        const std::array<u32,4> args{regs.input_width,regs.input_height,regs.flags,0};
        [encoder setComputePipelineState:pipeline];
        [encoder setTexture:texture atIndex:0];
        [encoder setBuffer:output offset:0 atIndex:0];
        [encoder setBytes:args.data() length:sizeof(args) atIndex:1];
        [encoder dispatchThreadgroups:MTLSizeMake((args[0]+7)/8,(args[1]+7)/8,1)
                threadsPerThreadgroup:MTLSizeMake(8,8,1)];
        [encoder endEncoding];
        commit_draw();
        submissions.SealNativeWrites(legacy_draw_writes);
        authority.ApplyExactPhase(combined,false,legacy_draw_writes);
        pending.reset();
        submissions.SealNativeWrites(std::span(winners).subspan(draw_winners,1));
        byte_generation+=1;
        authority.ApplyExactPhase(combined,true);
        InvalidateAttachments({to->begin,to->end});
        InvalidateDecodedTextures(queue,to->begin,to->end);
        if(write_notice)write_notice(to->begin,to->end);
        AddJoint(stats.committed);
        AddJoint(stats.logical_draw_records,count);
        AddJoint(stats.legacy_validation_writes,legacy_draw_writes.size());
        AddJoint(stats.output_bytes,to->Size());
        return true;
    } catch(...) {submissions.RejectWrites();throw;}
}

void PicaMetalNativeDrawLane::TransferDisplay(
    MetalTransfer::DisplayTransferRegisters registers, const MetalTransfer::Pipelines& pipelines,
    const PicaMetalTextureDecoder& decoder, const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Display, CopyBoundarySnapshot(this), {});
    NativeMetalCost::Scope cost(NativeMetalCost::Transfer);
    NativeMetalCost::Scope kind(NativeMetalCost::DisplayHost);
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Display);
    if(DrawDisplayGeometryEnabled()) {
        DrawDisplayGeometry::Key key{};
        key[0]=registers.source_address;key[1]=registers.destination_address;
        key[2]=registers.input_width;key[3]=registers.input_height;
        key[4]=registers.output_width;key[5]=registers.output_height;
        key[6]=registers.flags;key[7]=registers.address_override_enabled;
        key[8]=bool(pending);key[9]=group.HasRecordedDraws();
        key[10]=HasTextureCopyBatch(this);key[11]=bool(pending_color_import);
        key[12]=group.Resolution().Factor();
        if(pending) {
            const auto& view=pending->color.view;
            key[13]=view.authoritative_bytes.begin;key[14]=view.authoritative_bytes.end;
            key[15]=view.backing_generation!=0;key[16]=pending->color.rgba8.has_value();
            if(pending->color.rgba8) {
                const auto& layout=*pending->color.rgba8;
                key[17]=layout.begin;key[18]=layout.end;
                key[19]=layout.width;key[20]=layout.height;key[21]=layout.tiled;
            }
            key[22]=pending->depth.view.authoritative_bytes.begin;
            key[23]=pending->depth.view.authoritative_bytes.end;
        }
        ObserveDrawDisplayGeometry(this,key);
    }
    if(TryJointRgb565Display(registers))return;
    static const bool preserve_padding = [] {
        const auto* value = std::getenv("CARA_METAL_PRESERVE_COPY_PADDING");
        return value && std::string_view(value) == "1";
    }();
    static const bool reuse_padding_status = [] {
        const auto* value = std::getenv("CARA_METAL_PADDING_STATUS_REUSE");
        return value && std::string_view(value) == "1";
    }();
    struct PaddingSource {
        MetalTransfer::PreservedPaddingPlan plan;
        id<MTLCommandBuffer> command;
        id<MTLBuffer> pending_buffer, assembled, old_raw;
        NSUInteger old_from;
        MetalGuestWriterRef old_owner;
    };
    const auto prepare_padding = [&]() -> std::optional<PaddingSource> {
        using namespace NativeMetalCost;
        Scope planning(PaddingPlanHost);
        Count(PaddingCandidates,1);
        if ((registers.flags & ~1u) != 2u || registers.address_override_enabled ||
            !registers.input_width || !registers.input_height ||
            ((registers.input_width | registers.input_height) & 7u) ||
            registers.output_width != registers.input_width ||
            registers.output_height != registers.input_height || group.Resolution().Factor() != 1) {
            Count(PaddingPlanReject,1); return std::nullopt;
        }
        const auto source = MetalTransfer::AlignedGuestInterval(registers.source_address,
            u64{registers.input_width}*registers.input_height*4u);
        const auto destination = MetalTransfer::AlignedGuestInterval(registers.destination_address,
            u64{registers.output_width}*registers.output_height*4u);
        if (!source || !destination || source->Overlaps(*destination) ||
            source->begin < Memory::VRAM_PADDR || source->end > Memory::VRAM_PADDR_END) {
            Count(PaddingPlanReject,1); return std::nullopt;
        }
        auto& batch = texture_copy_batch;
        if (!HasTextureCopyBatch(this) || batch.count != 1 || pending || pending_color_import ||
            group.HasRecordedDraws() || !write_notice) {
            Count(PaddingStateReject,1); return std::nullopt;
        }
        const auto plan = MetalTransfer::PlanPreservedPadding(*source,batch.copies[0].destination,
                                                             Memory::PAGE_SIZE);
        if (!plan) { Count(PaddingPlanReject,1); return std::nullopt; }
        if (!plan->original_pages_cover_full_source) {
            Count(PaddingPageReject,1); return std::nullopt;
        }
        const auto command = batch.command;
        const auto buffer = batch.copies[0].buffer;
        const auto row_pipeline = pipelines.copy_rows;
        if (!command || command.commandQueue != queue || !command.retainedReferences ||
            command.status != MTLCommandBufferStatusNotEnqueued || !buffer ||
            buffer.device != queue.device || buffer.heap ||
            buffer.storageMode != MTLStorageModeShared ||
            buffer.hazardTrackingMode != MTLHazardTrackingModeTracked ||
            buffer.length != plan->payload_rows.footprint.Size() ||
            !row_pipeline || row_pipeline.device != queue.device ||
            !row_pipeline.maxTotalThreadsPerThreadgroup || !row_pipeline.threadExecutionWidth) {
            Count(PaddingResourceReject,1); return std::nullopt;
        }
        MetalGuestWriterRef old_owner;
        bool old_ram = false, mixed = false;
        {
            Scope ownership(PaddingOwnershipHost);
            // Preserve every original extent Covers check, including old
            // payload producers. Opt-in sealed graph checks bracket the whole
            // query; unsupported input keeps all original per-extent Status.
            const auto old = authority.NativeSegments(plan->full_source.begin,plan->full_source.end,
                                                      reuse_padding_status);
            Count(PaddingOwnershipSegments,old.size());
            if (old.empty()) {
                old_ram = true; Count(PaddingNoNativeFast,1);
            } else if (old.size() == 1 && old.front().begin == plan->full_source.begin &&
                       old.front().end == plan->full_source.end) {
                old_owner = old.front().writer; Count(PaddingSingleOwnerFast,1);
            } else {
                Count(PaddingFragmentedQueries,1);
                auto it = old.begin();
                for (u32 row=0; row<plan->old_rows.count && !mixed; ++row) {
                    const auto bytes = plan->old_rows.Stripe(row);
                    auto cursor = bytes.begin;
                    while (it != old.end() && it->end <= cursor) ++it;
                    auto scan = it;
                    while (scan != old.end() && scan->begin < bytes.end) {
                        const auto first = std::max(cursor,scan->begin);
                        const auto last = std::min(bytes.end,scan->end);
                        old_ram |= first > cursor;
                        if (old_owner && old_owner != scan->writer) { mixed = true; break; }
                        old_owner = scan->writer;
                        if (old_ram) { mixed = true; break; }
                        cursor = last;
                        if (scan->end > bytes.end) break;
                        ++scan;
                    }
                    old_ram |= cursor < bytes.end;
                    mixed |= old_ram && bool(old_owner);
                    it = scan;
                }
            }
        }
        if (mixed) { Count(PaddingMixedReject,1); return std::nullopt; }
        if (!old_owner && !old_ram) { Count(PaddingOldUnsupported,1); return std::nullopt; }
        id<MTLBuffer> old_raw = nil;
        NSUInteger old_from = 0;
        auto old_kind = PaddingOldRam;
        if (old_owner) {
            const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(old_owner.get());
            const auto bytes = plan->old_rows.footprint;
            if (!writer || writer->Queue() != queue || !writer->RawGuestBuffer() ||
                !writer->Covers(bytes.begin,bytes.end)) {
                Count(PaddingOldUnsupported,1); return std::nullopt;
            }
            const auto status = writer->Status();
            if (status == MetalGuestWriteStatus::Failed)
                submissions.Fail("Preserved padding has a failed original producer");
            if (status != MetalGuestWriteStatus::Complete &&
                !(status == MetalGuestWriteStatus::Pending && submissions.IsTrackedProducer(writer->Command()))) {
                Count(PaddingOldUnsupported,1); return std::nullopt;
            }
            old_raw = writer->RawGuestBuffer();
            if (old_raw == buffer || old_raw.device != queue.device || old_raw.heap ||
                old_raw.hazardTrackingMode != MTLHazardTrackingModeTracked ||
                bytes.begin < writer->RawGuestBegin()) {
                Count(PaddingResourceReject,1); return std::nullopt;
            }
            old_from = bytes.begin-writer->RawGuestBegin();
            if ((old_from & 3u) || old_from > old_raw.length ||
                bytes.Size() > old_raw.length-old_from) {
                Count(PaddingResourceReject,1); return std::nullopt;
            }
            old_kind = status == MetalGuestWriteStatus::Complete ? PaddingOldRawComplete : PaddingOldRawPending;
        } else if (!ram_view) {
            Count(PaddingRamUnavailable,1); return std::nullopt;
        }
        const auto assembled = AllocateBytes(plan->full_source);
        if (!assembled || assembled == buffer || assembled == old_raw ||
            assembled.length != plan->full_source.Size()) {
            Count(PaddingResourceReject,1); return std::nullopt;
        }
        if (!old_raw) {
            Scope snapshot(PaddingRamSnapshotHost);
            auto* data = static_cast<u8*>(assembled.contents);
            if (!data) { Count(PaddingRamUnavailable,1); return std::nullopt; }
            // This typed callback may not reenter the lane or mutate RAM. All
            // OLD rows were proven RAM; never read pending/other native bytes.
            try {
                const auto view = ram_view(plan->old_rows.footprint.begin,plan->old_rows.footprint.Size());
                if (!view.data() || view.size() != plan->old_rows.footprint.Size()) {
                    Count(PaddingRamUnavailable,1); return std::nullopt;
                }
                for (u32 row=0; row<plan->old_rows.count; ++row) {
                    const auto offset = u64{row}*plan->old_rows.stride_bytes;
                    std::memcpy(data+offset,view.data()+offset,plan->old_rows.width_bytes);
                }
            } catch (...) { Count(PaddingRamUnavailable,1); return std::nullopt; }
        }
        Count(old_kind,1); Count(PaddingAdmitted,1);
        return PaddingSource{*plan,command,buffer,assembled,old_raw,old_from,std::move(old_owner)};
    };
    std::optional<PaddingSource> padding;
    if (preserve_padding && HasTextureCopyBatch(this)) {
        submissions.CheckThread();
        padding = prepare_padding();
        if (!padding) NativeMetalCost::Count(NativeMetalCost::PaddingFallback,1);
    }
    if (!padding) PublishPending();
    if (!padding && !NativeMetalCost::OverlapTransfers())
        submissions.Reserve();
    // Raw backing transfers include the inverse of the retile. Prefer a
    // certified texture for the ordinary tiled-to-linear path when available.
    const u32 layout_flags = registers.flags & ~1u;
    const bool linear_to_tiles = layout_flags == 2u;
    const auto rgb8_retile = MetalTransfer::PlanLinearToTiledRgb8(registers);
    const bool rgb565 = layout_flags == 0x2000u;
    // The accelerated display transfer uses the ordinary packed tile layout
    // for the unscaled RGB565 variant with the block_32 register bit set.
    const u32 packed_layout = layout_flags & ~0x10000u;
    const bool packed565_crop = packed_layout == 0x2204u;
    const bool rgb5a1_to_rgb565 = layout_flags == 0x2304u;
    const bool packed16 = layout_flags == 0x4400u || packed_layout == 0x2200u ||
                          packed565_crop || rgb5a1_to_rgb565;
    const bool block32_rgb8 = layout_flags == 0x11000u;
    const bool cropped = layout_flags == 0x2004u || layout_flags == 0x1004u ||
                         packed565_crop || rgb5a1_to_rgb565;
    const bool valid_extent = registers.output_width && registers.output_height &&
        (cropped ? registers.output_width <= registers.input_width &&
                   registers.output_height <= registers.input_height
                 : registers.output_width == registers.input_width &&
                   registers.output_height == registers.input_height);
    std::optional<MetalTransfer::LinearColorTransferPlan> detile_plan;
    const auto scaled_crop = MetalTransfer::PlanScaledColorCrop(registers);
    static const bool fuse_crop = [] {
        const auto* value = std::getenv("CARA_METAL_FUSE_TEXTURE_CROP");
        return value && std::string_view(value) == "1";
    }();
    static const bool linear_bytes_only = [] {
        const auto* value = std::getenv("CARA_METAL_LINEAR_COLOR_BYTES_ONLY");
        return value && std::string_view(value) == "1";
    }();
    // Optional kernels use per-device caches; failed admission retains the
    // existing byte pipeline and its complete mixed-owner/padding behavior.
    const auto optional_kernel = [&](bool crop) -> id<MTLComputePipelineState> {
        static std::mutex lock;
        static id<MTLDevice> device;
        static id<MTLComputePipelineState> crop_pipeline, bytes_pipeline;
        const std::lock_guard guard(lock);
        if (device != queue.device) {
            device = queue.device;
            crop_pipeline = nil;
            bytes_pipeline = nil;
        }
        auto& pipeline = crop ? crop_pipeline : bytes_pipeline;
        if (!pipeline) {
            const auto url = [NSBundle.mainBundle URLForResource:crop ? @"cara-scaled-crop-rgb8" : @"cara-pica"
                                                 withExtension:@"metallib"];
            const auto library = url ? [queue.device newLibraryWithURL:url error:nullptr] : nil;
            const auto function = [library newFunctionWithName:crop ? @"cara_pica_display_texture_scaled_crop"
                                                                 : @"cara_pica_display_to_linear_bytes"];
            if (function)
                pipeline = [queue.device newComputePipelineStateWithFunction:function error:nullptr];
        }
        return pipeline;
    };
    const auto valid_rgba_source = [&](id<MTLTexture> texture, u32 width, u32 height) {
        return texture && texture.device == queue.device && texture.width == width &&
            texture.height == height && texture.textureType == MTLTextureType2D &&
            texture.pixelFormat == MTLPixelFormatRGBA8Unorm && texture.sampleCount == 1 &&
            texture.mipmapLevelCount == 1 && texture.arrayLength == 1 &&
            texture.hazardTrackingMode == MTLHazardTrackingModeTracked &&
            texture.storageMode != MTLStorageModeMemoryless && !texture.framebufferOnly &&
            !texture.heap && !texture.buffer && !texture.parentTexture && !texture.iosurface &&
            (texture.usage & MTLTextureUsageShaderRead);
    };
    if (scaled_crop && !scaled_crop->scale_xy_tiled && scaled_crop->source_bpp == 4u &&
        (NativeMetalCost::Enabled() || fuse_crop)) {
        NativeMetalCost::Count(scaled_crop->destination_bpp == 3u ?
            NativeMetalCost::DisplayCropRgb8Candidates : NativeMetalCost::DisplayCrop565Candidates, 1);
        const auto texture = ResolveRgba8({scaled_crop->source.begin, scaled_crop->source.end,
            registers.input_width, registers.input_height, true});
        const bool owned = valid_rgba_source(texture, registers.input_width, registers.input_height);
        NativeMetalCost::Count(owned ? NativeMetalCost::DisplayCropOwnerHits :
                                      NativeMetalCost::DisplayCropOwnerMisses, 1);
        const auto pipeline = fuse_crop && owned ? optional_kernel(true) : nil;
        if (pipeline && pipeline.maxTotalThreadsPerThreadgroup >= 64) {
            NativeMetalCost::Scope route(NativeMetalCost::RawDetileHost);
            const auto command = [queue commandBuffer];
            const auto output = AllocateBytes(scaled_crop->destination);
            const auto encoder = command && output ? [command computeCommandEncoder] : nil;
            if (!encoder)
                submissions.Fail("Could not encode fused native Metal crop");
            const std::array<u32,4> args{scaled_crop->output_width, scaled_crop->output_height,
                scaled_crop->destination_bpp, registers.flags & 1u};
            [encoder setComputePipelineState:pipeline];
            [encoder setTexture:texture atIndex:0];
            [encoder setBuffer:output offset:0 atIndex:0];
            [encoder setBytes:args.data() length:sizeof(args) atIndex:1];
            [encoder dispatchThreadgroups:MTLSizeMake((args[0]+7u)/8u,(args[1]+7u)/8u,1)
                    threadsPerThreadgroup:MTLSizeMake(8,8,1)];
            [encoder endEncoding];
            NativeMetalCost::Count(NativeMetalCost::DisplayCropFused, 1);
            NativeMetalCost::Count(NativeMetalCost::DisplayCropSourceBytesAvoided, scaled_crop->source.Size());
            if (scaled_crop->destination_bpp == 2u)
                NativeMetalCost::Count(NativeMetalCost::DisplayScaledCropRgb565, 1);
            PublishBytes(command, output, DenseRows(scaled_crop->destination));
            return;
        }
    }
    if (rgb8_retile && NativeMetalCost::Enabled()) {
        NativeMetalCost::Count(NativeMetalCost::DisplayRgb8RetileCandidates, 1);
        const auto texture = ResolveRgba8({rgb8_retile->source.begin, rgb8_retile->source.end,
            registers.input_width, registers.input_height, true});
        if (valid_rgba_source(texture, registers.input_width, registers.input_height))
            NativeMetalCost::Count(NativeMetalCost::DisplayRgb8RetileOwnerHits, 1);
    }
    if (valid_extent && !registers.address_override_enabled &&
        ((registers.input_width | registers.input_height) & 7u) == 0) {
        if (rgb565 || packed16 || block32_rgb8 || cropped) {
            // Validate the real intervals. A temporary RGBA8 plan rejects
            // valid neighboring packed surfaces because it doubles their span.
            const u32 in_bpp = packed16 ? 2u : 4u;
            const u32 out_bpp = packed16 || rgb565 || layout_flags == 0x2004u ? 2u : 3u;
            const auto from = MetalTransfer::AlignedGuestInterval(registers.source_address,
                u64{registers.input_width} * registers.input_height * in_bpp);
            const auto to = MetalTransfer::AlignedGuestInterval(registers.destination_address,
                u64{registers.output_width} * registers.output_height * out_bpp);
            if (from && to && !from->Overlaps(*to))
                detile_plan = MetalTransfer::LinearColorTransferPlan{*from, *to,
                    registers.input_width, registers.input_height, out_bpp, true,
                    bool(registers.flags & 1)};
        } else if (layout_flags == 0u || layout_flags == 0x1000u) {
            detile_plan = MetalTransfer::PlanNativeLinearColorTransfer(registers);
        }
    }
    const bool detile_raw = detile_plan && (rgb565 || packed16 || block32_rgb8 || cropped ||
        !ResolveRgba8({detile_plan->source.begin,
        detile_plan->source.end, detile_plan->width, detile_plan->height, true}));
    const auto publish_display = [&](id<MTLCommandBuffer> command, id<MTLBuffer> output,
        MetalTransfer::GuestInterval dest, id<MTLTexture> image, unsigned width, unsigned height,
        unsigned bpp) {
        PublishBytes(command, output, DenseRows(dest));
        if (image) {
            enhanced_lcd[next_enhanced_lcd] = {dest, width, height, bpp, output, image};
            next_enhanced_lcd = (next_enhanced_lcd + 1) % enhanced_lcd.size();
        }
    };
    if (scaled_crop || rgb8_retile || ((linear_to_tiles || detile_raw) &&
        !registers.address_override_enabled && valid_extent &&
        ((registers.input_width | registers.input_height) & 7u) == 0)) {
        NativeMetalCost::Scope route(linear_to_tiles || rgb8_retile
                                         ? NativeMetalCost::RetileHost
                                         : NativeMetalCost::RawDetileHost);
        using MetalTransfer::AlignedGuestInterval;
        const u32 source_bpp = scaled_crop ? scaled_crop->source_bpp : packed16 ? 2u : 4u;
        const u64 size = u64{registers.input_width} * registers.input_height * source_bpp;
        std::optional<MetalTransfer::GuestInterval> src, dst;
        if (rgb8_retile) {
            src = rgb8_retile->source;
            dst = rgb8_retile->destination;
        } else if (scaled_crop) {
            src = scaled_crop->source;
            dst = scaled_crop->destination;
        } else {
            src = AlignedGuestInterval(registers.source_address, size);
            dst = linear_to_tiles ? AlignedGuestInterval(registers.destination_address, size)
                                 : std::optional{detile_plan->destination};
        }
        if (!src || !dst || src->Overlaps(*dst) || size > MaxBackingBytes)
            submissions.Fail("Invalid linear-to-tiled display transfer ranges");

        static std::mutex pipeline_lock;
        static id<MTLComputePipelineState> cached_retile;
        static id<MTLComputePipelineState> cached_scaled_crop_rgb8;
        static id<MTLComputePipelineState> cached_rgb8_retile;
        const bool scaled_crop_rgb8 = scaled_crop && scaled_crop->destination_bpp == 3u;
        id<MTLComputePipelineState> retile;
        {
            const std::lock_guard guard(pipeline_lock);
            auto& cached = rgb8_retile ? cached_rgb8_retile
                          : scaled_crop_rgb8 ? cached_scaled_crop_rgb8 : cached_retile;
            if (!cached || cached.device != queue.device) {
                cached = nil;
                NSString* resource = scaled_crop_rgb8 || rgb8_retile
                                         ? @"cara-scaled-crop-rgb8" : @"cara-pica";
                NSString* function = rgb8_retile ? @"cara_pica_display_linear_to_tiled_rgb8"
                                    : scaled_crop_rgb8 ? @"cara_pica_display_scaled_crop_rgb8"
                                                       : @"cara_pica_display_raw_rgba_layout";
                const auto url = [NSBundle.mainBundle URLForResource:resource withExtension:@"metallib"];
                const auto library = url ? [queue.device newLibraryWithURL:url error:nullptr] : nil;
                const auto kernel = [library newFunctionWithName:function];
                if (kernel)
                    cached = [queue.device newComputePipelineStateWithFunction:kernel error:nullptr];
            }
            retile = cached;
        }
        const auto command = padding ? padding->command : [queue commandBuffer];
        const auto output = AllocateBytes(*dst);
        if (group.Resolution().Factor() > 1 && layout_flags == 0x2004u &&
            resident_color && resident_color->rgba8) {
            const auto& layout = *resident_color->rgba8;
            const auto texture = resident_color->view.texture;
            // Only a tile-row-aligned view of the current resident owner can
            // use its enhanced subpixels. RAM and mixed surfaces keep their
            // byte-authoritative transfer. The unused tail of the nominal
            // input rectangle need not be inside the render target.
            const u32 tile_row_bytes = layout.width * 8u * 4u;
            if (layout.tiled && layout.width == registers.input_width &&
                texture.width == layout.width && texture.height == layout.height &&
                layout.begin <= src->begin && src->begin < layout.end && tile_row_bytes &&
                layout.end - layout.begin == u64{layout.width} * layout.height * 4u &&
                (src->begin - layout.begin) % tile_row_bytes == 0) {
                const u32 first_row = (src->begin - layout.begin) / tile_row_bytes * 8u;
                const auto image = group.Resolution().SnapshotRgb565Crop(command, texture,
                    registers.output_width, registers.output_height, first_row,
                    bool(registers.flags & 1u), output);
                if (image) {
                    publish_display(command, output, *dst, image, registers.output_width,
                                    registers.output_height, 2);
                    return;
                }
            }
        }
        DisplayInput::Scope display_input(display_inputs);
        std::optional<MetalTransfer::ByteView> source;
        if (padding) {
            NativeMetalCost::Scope gather(NativeMetalCost::PaddingGatherHost);
            submissions.CheckThread();
            const auto& plan = padding->plan;
            const auto& batch = texture_copy_batch;
            const auto rows = batch.copies[0].destination;
            if (!HasTextureCopyBatch(this) || batch.count != 1 || pending || pending_color_import ||
                group.HasRecordedDraws() || batch.command != command ||
                batch.copies[0].buffer != padding->pending_buffer ||
                rows.footprint.begin != plan.payload_rows.footprint.begin ||
                rows.footprint.end != plan.payload_rows.footprint.end ||
                rows.width_bytes != plan.payload_rows.width_bytes ||
                rows.stride_bytes != plan.payload_rows.stride_bytes || rows.count != plan.payload_rows.count ||
                command.status != MTLCommandBufferStatusNotEnqueued ||
                src->begin != plan.full_source.begin || src->end != plan.full_source.end)
                submissions.Fail("Projected padding source changed before encoding");
            if (padding->old_owner) {
                const auto status = padding->old_owner->Status();
                if (status == MetalGuestWriteStatus::Failed)
                    submissions.Fail("Original padding producer failed before gather");
                const auto* writer = static_cast<const MetalSurfaceWriter*>(padding->old_owner.get());
                if (status != MetalGuestWriteStatus::Complete &&
                    !(status == MetalGuestWriteStatus::Pending && submissions.IsTrackedProducer(writer->Command())))
                    submissions.Fail("Original padding producer no longer tracked");
            }
            // Only private resources are read by this same-command dependency.
            // It is never a global uncommitted MetalGuestWriter or predecessor.
            if (padding->old_raw) {
                if (!MetalTransfer::EncodeResolvedByteRows(command,pipelines.copy_rows,
                    padding->old_raw,padding->old_from,padding->assembled,0,
                    plan.old_rows.width_bytes,plan.old_rows.stride_bytes,plan.old_rows.stride_bytes,
                    plan.old_rows.count))
                    submissions.Fail("Could not gather original padding rows");
                NativeMetalCost::Count(NativeMetalCost::PaddingGatherDispatches,1);
            }
            if (!MetalTransfer::EncodeResolvedByteRows(command,pipelines.copy_rows,
                padding->pending_buffer,0,padding->assembled,plan.payload_to,
                plan.payload_rows.width_bytes,plan.payload_rows.stride_bytes,
                plan.payload_rows.stride_bytes,plan.payload_rows.count))
                submissions.Fail("Could not gather pending copy payload rows");
            NativeMetalCost::Count(NativeMetalCost::PaddingGatherDispatches,1);
            source = MetalTransfer::ByteView{padding->assembled,plan.full_source,0};
        } else {
            source = ResolveBytes(command,DenseRows(*src),4,ram,ByteUse::DisplayTransfer,pipelines.copy_rows,&display_input);
        }
        if (!padding && command && !source) {
            // A linear view can reinterpret bytes just written in a tiled
            // render target. Materialize that exact byte range before tiling.
            const auto staging = AllocateBytes(*src);
            auto* data = static_cast<u8*>(staging.contents);
            if (data && authority.ReadIntoScratch(src->begin, {data, src->Size()}, ram))
                source = MetalTransfer::ByteView{staging, *src, 0};
        }
        if (!retile || retile.maxTotalThreadsPerThreadgroup < 64 || !source || !output)
            submissions.Fail("Could not resolve linear-to-tiled Metal transfer");
        const auto encoder = [command computeCommandEncoder];
        if (!encoder)
            submissions.Fail("Could not encode linear-to-tiled Metal transfer");
        u32 mode = 0;
        if (scaled_crop && scaled_crop->scale_xy_tiled)
            mode = source_bpp == 2u ? 7u : 8u;
        else if (scaled_crop)
            mode = source_bpp == 2u ? 6u : 5u;
        else if (packed16)
            mode = rgb5a1_to_rgb565 ? 9u : 1u;
        else if (!linear_to_tiles && !rgb8_retile)
            mode = detile_plan->destination_bpp;
        const u32 output_width = scaled_crop ? scaled_crop->output_width : registers.output_width;
        const u32 output_height = scaled_crop ? scaled_crop->output_height : registers.output_height;
        const std::array<u32, 6> arguments{registers.input_width, registers.input_height,
                                          registers.flags & 1u, mode,
                                          output_width, output_height};
        [encoder setComputePipelineState:retile];
        [encoder setBuffer:source->buffer offset:source->buffer_offset atIndex:0];
        [encoder setBuffer:output offset:0 atIndex:1];
        [encoder setBytes:arguments.data() length:sizeof(arguments) atIndex:2];
        [encoder dispatchThreadgroups:MTLSizeMake((output_width + 7u) / 8,
                                                 (output_height + 7u) / 8, 1)
                threadsPerThreadgroup:MTLSizeMake(8, 8, 1)];
        if (scaled_crop && scaled_crop->destination_bpp == 2u)
            NativeMetalCost::Count(NativeMetalCost::DisplayScaledCropRgb565, 1);
        [encoder endEncoding];
        display_input.Consumed();
        if (padding) {
            // Full source is initialized by OLD preservation plus original NEW
            // payload. Every newly owned page was already marked by copy notices.
            try {
                {
                    NativeMetalCost::Scope reserve(NativeMetalCost::PaddingReserveHost);
                    if (submissions.Full()) NativeMetalCost::Count(NativeMetalCost::PaddingReserveFull,1);
                    submissions.Retire(false); submissions.Reserve();
                }
                if (submissions.Full() || byte_generation > std::numeric_limits<u64>::max()-2)
                    submissions.Fail("Projected padding publication lacks generation/slot");
                const auto before = submissions.Predecessors();
                const auto dense = PrepareBytePublications(command,padding->assembled,
                    DenseRows(padding->plan.full_source),++byte_generation,before);
                const auto display = PrepareBytePublications(command,output,DenseRows(*dst),
                    ++byte_generation,before);
                MetalCommitCensus::Span census(MetalCommitCensus::Route::PreservedPadding, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
                [command commit];
                census.Returned();
                Track(command, {}, {}, census.Id());
                const auto publish = [&](const BytePublications& bytes,MetalTransfer::GuestInterval range) {
                    submissions.SealNativeWrites(bytes.Writes()); authority.Publish(bytes.Writes());
                    InvalidateAttachments({range.begin,range.end});
                    for (const auto& write : bytes.Writes())
                        InvalidateDecodedTextures(queue,write.begin,write.end);
                };
                publish(dense,padding->plan.full_source);
                publish(display,*dst);
                texture_copy_batch = {.owner=this};
                // Original stripe notices already covered all full-source pages.
                // Both publications exist before the original display callback.
                if (write_notice)
                    for (const auto& write : display.Writes()) write_notice(write.begin,write.end);
                NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchCommits,1);
                NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchCopiesCommitted,1);
                NativeMetalCost::Count(NativeMetalCost::PaddingJointCommits,1);
                NativeMetalCost::Count(NativeMetalCost::PaddingDensePublications,1);
                NativeMetalCost::Count(NativeMetalCost::PaddingMapRangesSaved,padding->plan.payload_rows.count-1);
                NativeMetalCost::Count(NativeMetalCost::PaddingTicketsSaved,1);
                NativeMetalCost::Count(NativeMetalCost::PaddingPreservedBytes,padding->plan.old_bytes);
                NativeMetalCost::Count(NativeMetalCost::PaddingPayloadBytes,padding->plan.payload_bytes);
                NativeMetalCost::Count(NativeMetalCost::PaddingNoticeCoveredBytes,padding->plan.full_source.Size());
                NativeMetalCost::Count(NativeMetalCost::PaddingExtraNotices,0);
            } catch (...) { submissions.RejectWrites(); throw; }
        } else {
            PublishBytes(command,output,DenseRows(*dst),display_input.Ticket());
            display_input.PublishSucceeded();
        }
        return;
    }
    if (const auto color = MetalTransfer::PlanNativeLinearColorTransfer(registers)) {
        id<MTLTexture> src = ResolveRgba8({color->source.begin, color->source.end,
                                          color->width, color->height, color->source_tiled});
        const bool scale_x = (registers.flags & 0x03000000u) == 0x01000000u;
        if (src || scale_x) {
            NativeMetalCost::Scope route(NativeMetalCost::NativeColorHost);
            const auto command = [queue commandBuffer];
            const auto make_texture = [&](NSUInteger width) {
                const auto descriptor = [MTLTextureDescriptor
                    texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:width
                    height:color->height mipmapped:NO];
                descriptor.storageMode = MTLStorageModePrivate;
                descriptor.hazardTrackingMode = MTLHazardTrackingModeTracked;
                descriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
                return [queue.device newTextureWithDescriptor:descriptor];
            };
            if (!src) {
                // The blit kernel wants logical RGBA8 texels. Resolve the
                // exact packed source, including native-writer intervals,
                // and detile on the same command before the color blit.
                const auto source = ResolveBytes(command, DenseRows(color->source), 256, ram, ByteUse::General, pipelines.copy_rows);
                src = make_texture(color->width);
                constexpr u32 rgba8_format = 0;
                if (!source ||
                    !decoder.Encode(command, source->buffer, source->buffer_offset, color->source.Size(),
                                    color->width * 8 * 4, src, MTLOriginMake(0, 0, 0),
                                    MTLSizeMake(color->width, color->height, 1), rgba8_format, false))
                    submissions.Fail("Could not import scaled native Metal color source");
            }
            const auto width = color->destination.Size() / color->destination_bpp / color->height;
            const auto publish = [&](id<MTLBuffer> buffer) {
                const auto image = group.Resolution().Factor() > 1 ?
                    group.Resolution().SnapshotLinear(command, src, width, color->height,
                        color->destination_bpp, color->source_tiled != color->flip) : nil;
                publish_display(command, buffer, color->destination, image, width, color->height,
                                color->destination_bpp);
            };
            const auto bytes_pipeline = linear_bytes_only &&
                valid_rgba_source(src, color->width, color->height) ? optional_kernel(false) : nil;
            if (bytes_pipeline && bytes_pipeline.maxTotalThreadsPerThreadgroup >= 64) {
                const auto buffer = AllocateBytes(color->destination);
                const auto encoder = command && buffer ? [command computeCommandEncoder] : nil;
                if (!encoder)
                    submissions.Fail("Could not encode native Metal color bytes");
                const std::array<u32,4> args{color->destination_bpp,
                    unsigned(color->source_tiled != color->flip) | (unsigned(scale_x) << 1u),
                    static_cast<u32>(width), color->height};
                [encoder setComputePipelineState:bytes_pipeline];
                [encoder setTexture:src atIndex:0];
                [encoder setBuffer:buffer offset:0 atIndex:0];
                [encoder setBytes:args.data() length:sizeof(args) atIndex:1];
                [encoder dispatchThreadgroups:MTLSizeMake((width+7u)/8u,(color->height+7u)/8u,1)
                        threadsPerThreadgroup:MTLSizeMake(8,8,1)];
                [encoder endEncoding];
                NativeMetalCost::Count(NativeMetalCost::DisplayLinearBufferOnly, 1);
                NativeMetalCost::Count(NativeMetalCost::DisplayLinearTextureBytesAvoided,
                    u64{width} * color->height * 4u);
                publish(buffer);
                return;
            }
            const auto dst = make_texture(width);
            const auto buffer = AllocateBytes(color->destination);
            if (!dst || !buffer ||
                !MetalTransfer::EncodeLinearColorTransfer(command, pipelines, registers, src, dst,
                                                           buffer))
                submissions.Fail("Could not encode native Metal color conversion");
            publish(buffer);
            return;
        }
    }
    NativeMetalCost::Scope route(NativeMetalCost::GenericDisplayHost);
    const auto plan = MetalTransfer::PlanDisplayTransfer(registers);
    if (!plan) {
        const auto message = fmt::format(
            "Unsupported native Metal display transfer src=0x{:08x} dst=0x{:08x} "
            "input={}x{} output={}x{} flags=0x{:08x} address_override={}",
            registers.source_address, registers.destination_address, registers.input_width,
            registers.input_height, registers.output_width, registers.output_height,
            registers.flags, registers.address_override_enabled);
        submissions.Fail(message.c_str());
    }
    const auto command = [queue commandBuffer];
    const auto buffer = AllocateBytes(plan->copy.destination.footprint);
    const auto source = ResolveBytes(command, plan->copy.source, 4, ram, ByteUse::General, pipelines.copy_rows);
    if (!buffer || !source ||
        !MetalTransfer::EncodeDisplayTransfer(command, pipelines, registers, *source,
                                              {buffer, plan->copy.destination.footprint, 0}))
        submissions.Fail("Could not encode native Metal display transfer");
    PublishBytes(command, buffer, DenseRows(plan->copy.destination.footprint));
}
#else
void PicaMetalNativeDrawLane::Fill(MetalTransfer::FillRegisters,
                                  const MetalTransfer::Pipelines&) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Fill, CopyBoundarySnapshot(this), {});
    submissions.CheckThread();
    submissions.Fail("Native Metal transfer support was not built");
}

void PicaMetalNativeDrawLane::CopyTexture(MetalTransfer::TextureCopyRegisters,
                                         const MetalTransfer::Pipelines&,
                                         const MetalGuestAuthority::GuestReader&) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Copy, CopyBoundarySnapshot(this), {});
    submissions.CheckThread();
    submissions.Fail("Native Metal transfer support was not built");
}

void PicaMetalNativeDrawLane::TransferDisplay(MetalTransfer::DisplayTransferRegisters,
                                             const MetalTransfer::Pipelines&,
                                             const PicaMetalTextureDecoder&,
                                             const MetalGuestAuthority::GuestReader&) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Display, CopyBoundarySnapshot(this), {});
    submissions.CheckThread();
    submissions.Fail("Native Metal transfer support was not built");
}
#endif

id<MTLTexture> PicaMetalNativeDrawLane::DecodeTexture(
    const PicaMetalTextureDecoder& decoder, MetalTransfer::GuestInterval bytes, u32 tile_row_bytes,
    u32 width, u32 height, u32 format, bool disable_alpha,
    const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Decode, CopyBoundarySnapshot(this), {});
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Sample);
    submissions.CheckThread();
    if (HasTextureCopyBatch(this))
        PublishPending();
    if (!width || !height)
        submissions.Fail("Empty native Metal texture");
    if (TextureResidencyEnabled() && (!decoded_residency || decoded_residency->queue != queue)) {
        decoded_residency = std::make_unique<DecodedTextureResidency>();
        decoded_residency->queue = queue;
    }
    auto* resident = TextureResidencyEnabled() ? decoded_residency.get() : nullptr;
    const ResidentTextureKey key{bytes.begin, bytes.end, tile_row_bytes, width, height, format,
                                 disable_alpha};
    const bool tracked = resident && write_notice && bytes.begin >= Memory::VRAM_PADDR &&
                         bytes.end <= Memory::VRAM_PADDR_END && bytes.begin < bytes.end &&
                         bytes.Size() <= MaxResidentSourceBytes &&
                         DecodedTextureResidency::Cost(key) <= MaxResidentTextureBytes;
    if (tracked) {
        if (const auto it = resident->entries.find(key); it != resident->entries.end()) {
            submissions.Retire(false);
            it->second.last_use = ++resident->time;
            ++resident->hits;
            return it->second.texture;
        }
        ++resident->misses;
        // A scalar store can cross into the first watched page from its predecessor.
        // Mark both so the emulator's existing VRAM write barrier sees that store.
        const PAddr page = bytes.begin & ~Memory::PAGE_MASK;
        write_notice(page == Memory::VRAM_PADDR ? page : page - Memory::PAGE_SIZE, bytes.end);
    }
    // The raw-byte equality path can consult RAM first when the pending
    // draw cannot write this address interval. A miss still publishes before
    // encoding new Metal work, preserving the old queue ordering.
    static const bool defer_private_import_lookup=[] {
        const auto* value=std::getenv("CARA_METAL_DEFER_PRIVATE_IMPORT_CACHE_LOOKUP");
        return value && std::string_view(value)=="1";
    }();
    // Exact RAM-only cache hits consume no fresh private color attachment.
    // Misses still take the original PublishPending before new GPU work.
    const bool defer_private_import=defer_private_import_lookup && pending_color_import &&
                                    !pending && !tracked && bytes.begin<bytes.end;
    const bool defer = defer_private_import ||
        (NativeMetalCost::DeferUnrelatedPublication() && !tracked && pending &&
         bytes.begin < bytes.end &&
         !OverlapsAttachment(bytes.begin, bytes.end, pending->color) &&
         !OverlapsAttachment(bytes.begin, bytes.end, pending->depth));
    if (!defer)
        PublishPending();

    struct Sample {
        PAddr address;
        u32 row_bytes, width, height, format;
        bool disable_alpha;
        std::vector<u8> guest_bytes;
        id<MTLTexture> texture;
    };
    struct LargeSample {
        std::vector<u8> guest_bytes;
        id<MTLTexture> texture;
        u64 last_use;
    };
    constexpr std::size_t max_large_entries = 64;
    constexpr u64 large_budget = 64 * 1024 * 1024;
    const auto large_cost = [](const ResidentTextureKey& entry) {
        return DecodedTextureResidency::Cost(entry) + entry.end - entry.begin;
    };
    // The FIFO can retain several obsolete snapshots of the same texture and
    // evict frequently reused levels. Keep one complete snapshot per key.
    struct KeyedSample {
        std::vector<u8> guest_bytes;
        id<MTLTexture> texture;
        std::list<ResidentTextureKey>::iterator recent;
    };
    constexpr std::size_t max_keyed_entries = 512;
    constexpr u64 keyed_budget = 64 * 1024 * 1024;
    struct SampleCache {
        id<MTLCommandQueue> queue;
        std::array<std::optional<Sample>, 128> samples{};
        std::size_t next = 0;
        std::vector<u8> scratch;
        std::map<ResidentTextureKey, LargeSample> large_samples;
        u64 large_bytes = 0;
        u64 large_time = 0;
        std::list<ResidentTextureKey> recent;
        std::map<ResidentTextureKey, KeyedSample> keyed;
        u64 keyed_bytes = 0;
    };
    thread_local std::unique_ptr<SampleCache> cache;
    if (!cache || cache->queue != queue) {
        cache = std::make_unique<SampleCache>();
        cache->queue = queue;
    }
    auto& samples = cache->samples;
    auto& next_sample = cache->next;
    auto& scratch = cache->scratch;

    // Only cache immutable decoded inputs whose complete source is guest RAM.
    // A pending GPU lease must still go through the ordered ownership resolver.
    const bool small = bytes.begin < bytes.end && bytes.Size() <= 256 * 1024 &&
                       u64{width} * height <= 256 * 256;
    static const bool allow_large = [] {
        const auto* value = std::getenv("CARA_METAL_CACHE_LARGE_TEXTURE_SNAPSHOTS");
        return value && std::string_view(value) == "1";
    }();
    const bool large = !small && allow_large && bytes.begin < bytes.end &&
                       bytes.Size() <= MaxResidentSourceBytes && width <= 1024 && height <= 1024;
    static const bool allow_keyed = [] {
        const auto* value = std::getenv("CARA_METAL_CACHE_KEYED_TEXTURE_SNAPSHOTS");
        return value && std::string_view(value) == "1";
    }();
    const bool keyed = small && allow_keyed;
    bool snapshot = false;
    std::span<const u8> comparison;
    bool borrowed = false;
    static const bool borrow_compare = [] {
        const auto* value = std::getenv("CARA_METAL_BORROW_RAM_SNAPSHOT_COMPARE");
        return value && std::string_view(value) == "1";
    }();
    if (!tracked && (small || large) && ram) {
        if (authority.NativeSegments(bytes.begin, bytes.end).empty()) {
            if (borrow_compare && ram_view) {
                try {
                    const auto view = ram_view(bytes.begin, bytes.Size());
                    if (view.data() && view.size() == bytes.Size()) {
                        comparison = view;
                        snapshot = borrowed = true;
                    }
                } catch (...) {
                    // An unavailable view does not weaken the original reader.
                }
            }
            if (!snapshot) {
                scratch.resize(bytes.Size());
                snapshot = ram(bytes.begin, scratch);
                if (snapshot)
                    comparison = scratch;
            }
            if (snapshot)
                NativeMetalCost::Count(NativeMetalCost::SnapshotComparedBytes, comparison.size());
        } else {
            NativeMetalCost::Count(NativeMetalCost::SnapshotNativeOwners, 1);
        }
    } else if (!tracked && !small) {
        NativeMetalCost::Count(NativeMetalCost::SnapshotOutsideLimits, 1);
    }

    const auto same_snapshot = [&](const std::vector<u8>& owned) {
        return owned.size() == comparison.size() &&
               std::memcmp(owned.data(), comparison.data(), comparison.size()) == 0;
    };

    const auto reuse = [&](id<MTLTexture> texture) {
        NativeMetalCost::Count(NativeMetalCost::SnapshotHits, 1);
        if (defer) {
            if (!RetireCachedInputsAtRecord())
                submissions.Retire(false);
            NativeMetalCost::Count(NativeMetalCost::SnapshotReadNoPublish, 1);
        } else if (NativeMetalCost::ReduceCopyQueueWork()) {
            // PublishPending already checked the queue and this reuse needs no slot.
            NativeMetalCost::Count(NativeMetalCost::SnapshotReserveAvoided, 1);
        } else {
            submissions.Reserve();
        }
        return texture;
    };
    if (snapshot && large) {
        const auto entry = cache->large_samples.find(key);
        if (entry != cache->large_samples.end() && same_snapshot(entry->second.guest_bytes)) {
            entry->second.last_use = ++cache->large_time;
            NativeMetalCost::Count(NativeMetalCost::LargeSnapshotHits, 1);
            return reuse(entry->second.texture);
        }
        NativeMetalCost::Count(NativeMetalCost::LargeSnapshotMisses, 1);
    } else if (snapshot && keyed) {
        const auto entry = cache->keyed.find(key);
        if (entry == cache->keyed.end()) {
            NativeMetalCost::Count(NativeMetalCost::KeyedSnapshotKeyMisses, 1);
        } else if (same_snapshot(entry->second.guest_bytes)) {
            cache->recent.splice(cache->recent.end(), cache->recent, entry->second.recent);
            NativeMetalCost::Count(NativeMetalCost::KeyedSnapshotHits, 1);
            return reuse(entry->second.texture);
        } else {
            NativeMetalCost::Count(NativeMetalCost::KeyedSnapshotBytesChanged, 1);
        }
    } else if (snapshot) {
        for (const auto& sample : samples) {
            if (sample && sample->address == bytes.begin && sample->row_bytes == tile_row_bytes &&
                sample->width == width && sample->height == height && sample->format == format &&
                sample->disable_alpha == disable_alpha && same_snapshot(sample->guest_bytes))
                return reuse(sample->texture);
        }
    }

    if (borrowed) {
        // Own a miss before PublishPending, allocation, read callbacks or any
        // deferred GPU work. Cached snapshots never borrow the RAM view.
        scratch.assign(comparison.begin(), comparison.end());
        comparison = {};
    }

    if (defer)
        PublishPending();
    submissions.Reserve();
    const auto command = [queue commandBuffer];
    MetalGuestAuthority::GuestReader read = ram;
    if (snapshot) {
        read = [&](PAddr address, std::span<u8> target) {
            if (address != bytes.begin || target.size() != scratch.size())
                return false;
            std::memcpy(target.data(), scratch.data(), scratch.size());
            return true;
        };
    }
    // Resolve a depth-owned sample on the same queue and keep its validity
    // tied to the texture decode. Until the receipt retires, a failed export
    // cannot become visible to presentation or a guest read.
    static const bool queue_depth_texture_export = [] {
        const auto* value = std::getenv("CARA_METAL_QUEUE_DEPTH_TEXTURE_EXPORT");
        return !value || std::string_view(value) == "1";
    }();
    JoinedDepthCheck joined;
    std::optional<MetalTransfer::ByteView> source;
    {
        const ScopedJoinedDepthCheck scope(queue_depth_texture_export &&
                                          AsyncCheckedDepthImport() && JoinCheckedDepthImport()
                                              ? &joined : nullptr);
        source = ResolveBytes(command, DenseRows(bytes), 256, read);
    }
    if (!source)
        submissions.Fail("Could not resolve native Metal texture bytes");
    const auto descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:width height:height
        mipmapped:NO];
    descriptor.storageMode = MTLStorageModePrivate;
    descriptor.hazardTrackingMode = MTLHazardTrackingModeTracked;
    descriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
    const auto texture = [queue.device newTextureWithDescriptor:descriptor];
    if (!decoder.Encode(command, source->buffer, source->buffer_offset, bytes.Size(), tile_row_bytes,
                        texture, MTLOriginMake(0, 0, 0), MTLSizeMake(width, height, 1), format,
                        disable_alpha))
        submissions.Fail("Could not decode native Metal texture");
    std::shared_ptr<const PicaMetalValidationReceipt> validation;
    if (joined.producer) {
        validation = std::make_shared<PicaMetalValidationReceipt>(PicaMetalValidationReceipt::NativeFactoryValidation{},command,
            joined.errors, std::move(joined.pending_source), std::move(joined.more_sources));
    }
    MetalCommitCensus::Span census(MetalCommitCensus::Route::TextureDecode, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
    [command commit];
    census.Returned();
    Track(command, std::move(validation), {}, census.Id());
    if (tracked) {
        resident->Insert(key, texture);
        ++resident->vram_decodes;
    } else if (resident) {
        ++resident->other_decodes;
    }
    if (snapshot && large) {
        const u64 cost = large_cost(key);
        if (cache->large_samples.erase(key))
            cache->large_bytes -= cost;
        while (cache->large_samples.size() >= max_large_entries ||
               cost > large_budget - cache->large_bytes) {
            const auto victim = std::min_element(cache->large_samples.begin(),
                cache->large_samples.end(),
                [](const auto& a, const auto& b) { return a.second.last_use < b.second.last_use; });
            cache->large_bytes -= large_cost(victim->first);
            cache->large_samples.erase(victim);
        }
        cache->large_samples.emplace(key, LargeSample{scratch, texture, ++cache->large_time});
        cache->large_bytes += cost;
    } else if (snapshot && keyed) {
        const auto previous = cache->keyed.find(key);
        if (previous != cache->keyed.end()) {
            auto& sample = previous->second;
            sample.guest_bytes = scratch;
            sample.texture = texture;
            cache->recent.splice(cache->recent.end(), cache->recent, sample.recent);
        } else {
            const u64 cost = large_cost(key);
            while (cache->keyed.size() >= max_keyed_entries ||
                   cost > keyed_budget - cache->keyed_bytes) {
                const auto& oldest = cache->recent.front();
                cache->keyed_bytes -= large_cost(oldest);
                cache->keyed.erase(oldest);
                cache->recent.pop_front();
                NativeMetalCost::Count(NativeMetalCost::KeyedSnapshotEvictions, 1);
            }
            cache->recent.push_back(key);
            cache->keyed.emplace(key, KeyedSample{scratch, texture, std::prev(cache->recent.end())});
            cache->keyed_bytes += cost;
        }
    } else if (snapshot) {
        samples[next_sample].emplace(Sample{bytes.begin, tile_row_bytes, width, height, format,
                                           disable_alpha, scratch, texture});
        next_sample = (next_sample + 1) % samples.size();
    }
    return texture;
}

MetalLCD::Receipt PicaMetalNativeDrawLane::Present(
    CAMetalLayer* layer, const Layout::FramebufferLayout& layout, const MetalLCD::Pipelines& pipelines,
    MetalLCD::Filter filter, MetalLCD::EdgeMode edge, const MetalGuestAuthority::GuestReader& ram,
    bool capture, unsigned upscale, bool present_drawable) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Present, CopyBoundarySnapshot(this), {});
    NativeMetalCost::Scope cost(NativeMetalCost::Present);
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Present);
    PublishPending();
    submissions.Reserve();
    if ((present_drawable || capture) && AsyncCheckedDepthImport()) {
        // Queued GPU consumers may overlap unchecked imports, but neither a
        // drawable nor a captured image may expose a failed shader-side check.
        // Wait only for validation commands, not unrelated later GPU work.
        const auto predecessors = submissions.Predecessors();
        if (predecessors && !ValidatePresentationReceipts(*predecessors))
            submissions.Fail("Native Metal presentation depends on failed validation");
        submissions.Retire(false);
    }
    auto result = MetalLCD::PresentNative(queue, layer, layout, pipelines, filter, edge,
        [&](id<MTLCommandBuffer> command, const MetalLCD::Scanout& scanout) -> id<MTLTexture> {
            if (group.Resolution().Factor() > 1) {
                for (const auto& image : enhanced_lcd) {
                    const auto bytes = scanout.rows.footprint;
                    if (!image.image || image.bytes.begin != bytes.begin || image.bytes.end != bytes.end ||
                        image.width != scanout.width || image.height != scanout.height ||
                        scanout.rows.stride_bytes != image.width*image.bpp ||
                        scanout.format != (image.bpp == 2 ? MetalLCD::Format::RGB565 :
                                          image.bpp == 3 ? MetalLCD::Format::RGB8 : MetalLCD::Format::RGBA8))
                        continue;
                    const auto owners = authority.NativeSegments(bytes.begin, bytes.end);
                    if (owners.size() != 1 || owners[0].begin != bytes.begin || owners[0].end != bytes.end)
                        continue;
                    const auto* writer = dynamic_cast<const MetalSurfaceWriter*>(owners[0].writer.get());
                    if (writer && writer->RawGuestBuffer() == image.writer && writer->RawGuestBegin() == bytes.begin) {
                        group.Resolution().CountPresentation();
                        return image.image;
                    }
                }
            }
            const auto source = ResolveBytes(command, scanout.rows, 1, ram);
            if (!source) {
                LOG_ERROR(Render_OpenGL, "Metal LCD guest bytes unavailable first=0x{:08x} last=0x{:08x}",
                          scanout.rows.footprint.begin, scanout.rows.footprint.end);
                return nil;
            }
            const auto texture = MetalLCD::EncodeLinearScanout(command, pipelines, scanout, *source);
            if (!texture)
                LOG_ERROR(Render_OpenGL, "Metal LCD linear scanout encoding rejected");
            return texture;
        }, capture, &previous_lcd, upscale, &lossless_lcd, present_drawable);
    if (result.status == MetalLCD::Status::Unsupported)
        submissions.Fail("Could not resolve native Metal LCD presentation");
    if (result.status == MetalLCD::Status::Submitted ||
        result.status == MetalLCD::Status::Coalesced)
        Track(result.commands, {}, {}, result.command_census_id);
    return result;
}

void PicaMetalNativeDrawLane::InvalidateAttachments(PicaGuestRange bytes,
                                                         const PicaMetalSurfaceView* same_view) {
    const auto invalidate = [&](std::optional<PicaMetalNativeAttachment>& attachment) {
        if (!attachment || (same_view && SameBacking(attachment->view, *same_view)))
            return;
        const auto backing = attachment->view.authoritative_bytes;
        if (bytes.begin < bytes.end && bytes.begin < backing.end && backing.begin < bytes.end) {
            group.Resolution().InvalidateBacking(attachment->view.texture);
            attachment.reset();
        }
    };
    invalidate(resident_color);
    invalidate(resident_depth);
}

PicaMetalNativeAttachment PicaMetalNativeDrawLane::AcquireTiledColor(
    MetalTransfer::GuestInterval bytes, u32 width, u32 height, MTLPixelFormat metal_format,
    const PicaMetalTextureDecoder& decoder, id<MTLComputePipelineState> tiled_export,
    id<MTLComputePipelineState> detile_packed_color,
    const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Color, CopyBoundarySnapshot(this), {});
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Sample);
    submissions.CheckThread();
    if (HasTextureCopyBatch(this))
        PublishPending();
    const bool retire_at_record = RetireCachedInputsAtRecord();
    if (!retire_at_record)
        submissions.Retire(false);
    if (NativeMetalCost::QueueColorExports() && (!color_export || color_export->queue != queue))
        color_export = std::make_unique<ColorExportContext>(ColorExportContext{queue, tiled_export});
    const bool rgba8 = metal_format == MTLPixelFormatRGBA8Unorm;
    const bool packed_color = metal_format == MTLPixelFormatB5G6R5Unorm ||
                              metal_format == MTLPixelFormatABGR4Unorm ||
                              metal_format == MTLPixelFormatA1BGR5Unorm;
    if (packed_color && NativeMetalCost::QueuePackedDisplayExports())
        packed_color_export = tiled_export;
    const unsigned pixel_bytes = packed_color ? 2 : 4;
    const MetalRgba8Layout layout{bytes.begin, bytes.end, width, height, true};
    if ((!rgba8 && !packed_color) || !width || !height ||
        ((width | height) & 7u) || bytes.begin >= bytes.end ||
        bytes.Size() > MaxBackingBytes || bytes.Size() % pixel_bytes ||
        bytes.Size() / pixel_bytes % width || bytes.Size() / pixel_bytes / width != height ||
        attachment_generation == std::numeric_limits<u64>::max())
        submissions.Fail("Unsupported native Metal color surface");

    if (resident_color) {
        const auto& view = resident_color->view;
        if (view.texture.pixelFormat == metal_format && view.texture.width == width &&
            view.texture.height == height && view.authoritative_bytes.begin == bytes.begin &&
            view.authoritative_bytes.end == bytes.end)
            return *resident_color;
    }

    // Cache hits only hand back the existing lease. Record still retires
    // before encoding, and PublishPending retires before new imports.
    PublishPending();
    static const bool color_lease_no_reserve = [] {
        const auto* value = std::getenv("CARA_METAL_COLOR_LEASE_NO_RESERVE");
        return value && std::string_view(value) == "1";
    }();
    if (!color_lease_no_reserve)
        submissions.Reserve();
    u64 generation = 0;
    id<MTLTexture> texture = rgba8 ? ResolveRgba8(layout, &generation) : nil;
    if (!texture || !(texture.usage & MTLTextureUsageRenderTarget)) {
        // Exact authority recovery above only acquires existing immutable
        // metadata. Reserve a submission slot when an actual import command
        // is needed; all existing owner/status checks and publication stay.
        if (color_lease_no_reserve)
            submissions.Reserve();
        const auto command = [queue commandBuffer];
        auto source = ResolveBytes(command, DenseRows(bytes), 256, ram);
        if (!source)
            submissions.Fail("Could not resolve native Metal color surface bytes");
        const auto descriptor = [MTLTextureDescriptor
            texture2DDescriptorWithPixelFormat:metal_format width:width height:height mipmapped:NO];
        descriptor.storageMode = MTLStorageModePrivate;
        descriptor.hazardTrackingMode = MTLHazardTrackingModeTracked;
        descriptor.usage = MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget;
        if (rgba8)
            descriptor.usage |= MTLTextureUsageShaderWrite;
        texture = [queue.device newTextureWithDescriptor:descriptor];
        constexpr u32 Rgba8 = 0;
        const bool imported = packed_color
            ? EncodePicaPackedColorImport(command, detile_packed_color, source->buffer,
                                          source->buffer_offset, bytes.Size(), texture)
            : decoder.Encode(command, source->buffer, source->buffer_offset, bytes.Size(),
                             width * 8 * 4, texture, MTLOriginMake(0, 0, 0),
                             MTLSizeMake(width, height, 1), Rgba8, false);
        if (!imported)
            submissions.Fail("Could not import native Metal color surface");
        static const bool fuse_color_import=[] {
            const auto* value=std::getenv("CARA_METAL_FUSE_COLOR_IMPORT_DRAW");
            return value && std::string_view(value)=="1";
        }();
        if(fuse_color_import && group.Resolution().Factor()==1) {
            if(pending_color_import || pending || group.HasRecordedDraws() ||
               !command || command.commandQueue!=queue || !command.retainedReferences ||
               command.status!=MTLCommandBufferStatusNotEnqueued)
                submissions.Fail("Invalid deferred color import command");
            pending_color_import=command;
        } else {
            MetalCommitCensus::Span census(MetalCommitCensus::Route::StandaloneColor, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
            [command commit];
            census.Returned();
            Track(command, {}, {}, census.Id());
        }
        generation = ++attachment_generation;
    }

    const PicaGuestRange range{bytes.begin, bytes.end};
    auto export_format = PicaExportFormat::Rgba8;
    if (metal_format == MTLPixelFormatB5G6R5Unorm)
        export_format = PicaExportFormat::Rgb565;
    else if (metal_format == MTLPixelFormatABGR4Unorm)
        export_format = PicaExportFormat::Rgba4;
    else if (metal_format == MTLPixelFormatA1BGR5Unorm)
        export_format = PicaExportFormat::Rgb5A1;
    auto export_bytes = MakePicaTiledVisibilityExporter(
        texture, generation, range, export_format, tiled_export, nil);
    if (!export_bytes)
        submissions.Fail("Could not certify native Metal color export");
    resident_color = PicaMetalNativeAttachment{{texture, range, generation}, std::move(export_bytes),
                                              rgba8 ? std::optional{layout} : std::nullopt};
    return *resident_color;
}

// The common render pipeline has a combined depth/stencil attachment format even
// for guest framebuffers with no depth address. This target never owns guest RAM.
PicaMetalNativeAttachment PicaMetalNativeDrawLane::AcquireUnbackedDepthStencil(u32 width, u32 height) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::UnbackedDepth, CopyBoundarySnapshot(this), {});
    submissions.CheckThread();
    const auto previous = unbacked_depth.view.texture;
    if (previous && previous.width == width && previous.height == height)
        return unbacked_depth;
    if (!width || !height || attachment_generation == std::numeric_limits<u64>::max())
        submissions.Fail("Invalid unbacked Metal depth dimensions or generation");
    const auto descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8 width:width
        height:height mipmapped:NO];
    descriptor.storageMode = MTLStorageModePrivate;
    descriptor.hazardTrackingMode = MTLHazardTrackingModeTracked;
    descriptor.usage = MTLTextureUsageRenderTarget;
    if (group.Resolution().Factor() > 1)
        descriptor.usage |= MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView;
    const auto texture = [queue.device newTextureWithDescriptor:descriptor];
    if (!texture)
        submissions.Fail("Could not allocate unbacked Metal depth attachment");
    unbacked_depth.view = {texture, {}, ++attachment_generation};
    return unbacked_depth;
}

PicaMetalNativeAttachment PicaMetalNativeDrawLane::AcquireTiledDepthStencil(
    MetalTransfer::GuestInterval bytes, u32 width, u32 height,
    const PicaMetalDepthImportPipelines& pipelines, id<MTLComputePipelineState> tiled_export,
    id<MTLComputePipelineState> depth_pack, const MetalGuestAuthority::GuestReader& ram,
    bool has_stencil) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Depth, CopyBoundarySnapshot(this), {});
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Sample);
    submissions.CheckThread();
    if (HasTextureCopyBatch(this))
        PublishPending();
    if (!RetireCachedInputsAtRecord())
        submissions.Retire(false);
    const u32 pixel_bytes = has_stencil ? 4u : 3u;
    if (!width || !height || ((width | height) & 7u) || bytes.begin >= bytes.end ||
        bytes.Size() > MaxBackingBytes || u64{width} * height * pixel_bytes != bytes.Size() ||
        attachment_generation == std::numeric_limits<u64>::max())
        submissions.Fail("Unsupported native Metal depth surface");

    if (resident_depth) {
        const auto& view = resident_depth->view;
        if (view.authoritative_bytes.begin == bytes.begin &&
            view.authoritative_bytes.end == bytes.end &&
            view.texture.width == width && view.texture.height == height)
            return *resident_depth;
    }

    const bool allow_fuse = group.Resolution().Factor() == 1 && has_stencil && NativeMetalCost::FuseDepthClear();
    static const bool keep_import_for_clear=[] {
        const auto* value=std::getenv("CARA_METAL_KEEP_IMPORT_FOR_PROVEN_DEPTH_CLEAR");
        return value && std::string_view(value)=="1";
    }();
    // Original ownership/status/history proof only; no GPU work or guest write.
    const auto early_clear=keep_import_for_clear && pending_color_import && !pending &&
                          !HasTextureCopyBatch(this) && allow_fuse
        ? FullDepthFill(queue,authority,bytes,submissions) : std::nullopt;
    if(!early_clear)
        PublishPending();
    else
        NativeMetalCost::Count(NativeMetalCost::ColorImportProvenClear,1);
    if (!allow_fuse)
        submissions.Reserve();
    const auto clear_word = early_clear ? early_clear :
        (has_stencil ? FullDepthFill(queue, authority, bytes, submissions) : std::nullopt);
    const bool deferred_clear = allow_fuse && clear_word.has_value();
    if (allow_fuse && !deferred_clear)
        submissions.Reserve();
    const auto command = deferred_clear ? nil : [queue commandBuffer];
    std::optional<MetalTransfer::ByteView> source;
    JoinedDepthCheck joined;
    if (!clear_word) {
        const ScopedJoinedDepthCheck checked(JoinCheckedDepthImport() ? &joined : nullptr);
        source = ResolveBytes(command, DenseRows(bytes), 4, ram);
        if (joined.producer && !source)
            submissions.Fail("Could not resolve complete queued depth import");
        if (command && !source) {
            // Cross-format aliases still take the exact existing import.
            const auto scratch = AllocateBytes(bytes);
            auto* data = static_cast<u8*>(scratch.contents);
            if (data && authority.ReadIntoScratch(bytes.begin, {data, bytes.Size()}, ram))
                source = MetalTransfer::ByteView{scratch, bytes, 0};
        }
    }
    const auto descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8 width:width
        height:height mipmapped:NO];
    descriptor.storageMode = MTLStorageModePrivate;
    descriptor.hazardTrackingMode = MTLHazardTrackingModeTracked;
    descriptor.usage = MTLTextureUsageRenderTarget;
    if (group.Resolution().Factor() > 1)
        descriptor.usage |= MTLTextureUsageShaderRead | MTLTextureUsagePixelFormatView;
    const auto texture = [queue.device newTextureWithDescriptor:descriptor];
    if ((!deferred_clear && !command) || !texture || (!clear_word && !source))
        submissions.Fail("Could not allocate native Metal depth import");

    const auto generation = ++attachment_generation;
    const PicaGuestRange range{bytes.begin, bytes.end};
    auto exporter = MakePicaTiledVisibilityExporter(
        texture, generation, range,
        has_stencil ? PicaExportFormat::Depth24Stencil8 : PicaExportFormat::Depth24,
        tiled_export, depth_pack);
    if (!exporter)
        submissions.Fail("Could not certify native Metal depth/stencil export");

    const DepthExportProof proof{range, texture, generation, tiled_export, depth_pack};
    if (deferred_clear) {
        // The raw guest writer remains authoritative. Prepare the exact
        // attachment on the first real draw, before a texture writer exists.
        exporter = DeferredDepthExport{std::move(exporter), std::make_shared<bool>(false),
                                       *clear_word, proof};
        NativeMetalCost::Count(NativeMetalCost::DepthClearHits, 1);
    } else if (clear_word) {
        // The raw guest writer stays authoritative until the first draw.
        // The clear prepares the exact attachment, on the same ordered queue.
        const auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.depthAttachment.texture = texture;
        pass.depthAttachment.loadAction = MTLLoadActionClear;
        pass.depthAttachment.storeAction = MTLStoreActionStore;
        pass.depthAttachment.clearDepth = (*clear_word & 0x00ffffffu) ? 1.0 : 0.0;
        pass.stencilAttachment.texture = texture;
        pass.stencilAttachment.loadAction = MTLLoadActionClear;
        pass.stencilAttachment.storeAction = MTLStoreActionStore;
        pass.stencilAttachment.clearStencil = *clear_word >> 24;
        const auto encoder = [command renderCommandEncoderWithDescriptor:pass];
        if (!encoder)
            submissions.Fail("Could not encode exact native Metal depth clear");
        [encoder endEncoding];
        MetalCommitCensus::Span census(MetalCommitCensus::Route::ClearDepth, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
        [command commit];
        census.Returned();
        Track(command, {}, {}, census.Id());
        NativeMetalCost::Count(NativeMetalCost::DepthClearHits, 1);
    } else {
        const auto errors = [queue.device newBufferWithLength:sizeof(u32)
                                                     options:MTLResourceStorageModeShared];
        if (!errors)
            submissions.Fail("Could not allocate native Metal depth-validation buffer");
        *static_cast<u32*>(errors.contents) = 0;
        if (!EncodeDepthImport(command, pipelines, source->buffer, source->buffer_offset, texture,
                               errors, nullptr, has_stencil))
            submissions.Fail("Could not encode native Metal depth import");
        // Preserve both GPU checks and, for the queued path, the original
        // producer's transitive validity across retirement and guest reads.
        std::shared_ptr<const PicaMetalValidationReceipt> validation;
        if (AsyncCheckedDepthImport()) {
            if (joined.producer) {
                validation = std::make_shared<PicaMetalValidationReceipt>(PicaMetalValidationReceipt::NativeFactoryValidation{},command,
                    std::array<id<MTLBuffer>, 2>{errors, joined.errors},
                    std::move(joined.pending_source), std::move(joined.more_sources));
            } else {
                validation = std::make_shared<PicaMetalValidationReceipt>(PicaMetalValidationReceipt::NativeFactoryValidation{},command, errors);
            }
            NativeMetalCost::Count(NativeMetalCost::AsyncDepthImports, 1);
        }
        MetalCommitCensus::Span census(MetalCommitCensus::Route::CheckedDepth, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
        [command commit];
        census.Returned();
        Track(command, validation, {}, census.Id());
        if (!validation) {
            [command waitUntilCompleted];
            submissions.Retire(false);
            if (command.status != MTLCommandBufferStatusCompleted || command.error ||
                *static_cast<const u32*>(errors.contents) != 0)
                submissions.Fail("Native Metal depth import failed validation");
            if (joined.producer) {
                const auto* writer = static_cast<const MetalSurfaceWriter*>(joined.producer.get());
                if (!writer->ValidateProducerCompletion() ||
                    *static_cast<const u32*>(joined.errors.contents) != 0)
                    submissions.Fail("Queued depth import source failed validation");
            }
        }

    }

    if (!deferred_clear && JoinCheckedDepthImport())
        exporter = CheckedDepthExporter{std::move(exporter), proof};
    resident_depth = PicaMetalNativeAttachment{{texture, range, generation}, std::move(exporter),
                                              std::nullopt};
    return *resident_depth;
}

void PicaMetalNativeDrawLane::PublishPending() {
    MetalCommitCensus::Boundary::Publication boundary_publication(CopyBoundarySnapshot(this));
    if(pending_color_import) {
        // Every intervening real visibility boundary retains original standalone submission.
        submissions.CheckThread();
        if(pending || group.HasRecordedDraws())
            submissions.Fail("Color initialization and recorded draw both pending");
        const auto command=pending_color_import;
        if(!command || command.commandQueue!=queue || !command.retainedReferences ||
           command.status!=MTLCommandBufferStatusNotEnqueued)
            submissions.Fail("Invalid pending color initialization");
        NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Sample);
        submissions.Reserve();
        try {
            MetalCommitCensus::Span census(MetalCommitCensus::Route::PendingColor, 0, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
            [command commit];
            census.Returned();
            Track(command, {}, {}, census.Id());
            pending_color_import=nil;
        } catch(...) {submissions.RejectWrites();throw;}
    }
    NativeMetalCost::Scope cost(NativeMetalCost::Publish);
    submissions.CheckThread();
    submissions.Retire(false);
    if (HasTextureCopyBatch(this)) {
        if (pending)
            submissions.Fail("Native Metal draw group and texture copy batch both pending");
        NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Copy);
        NativeMetalCost::Scope publish(NativeMetalCost::CopyPublish);
        NativeMetalCost::Scope cost(NativeMetalCost::PublishBytesHost);
        {
            NativeMetalCost::Scope reserve(NativeMetalCost::LateTransferReserve);
            submissions.Reserve();
        }
        auto& batch = texture_copy_batch;
        if (byte_generation > std::numeric_limits<u64>::max() - batch.count)
            submissions.Fail("Native Metal byte backing generation exhausted");
        try {
            if (submissions.Full())
                submissions.Fail("Native Metal copy batch lacks a reserved submission slot");
            const auto predecessors = submissions.Predecessors();
            std::array<BytePublications, 2> published;
            for (std::size_t i = 0; i < batch.count; ++i) {
                const auto& copy = batch.copies[i];
                published[i] = PrepareBytePublications(batch.command, copy.buffer, copy.destination,
                                                       ++byte_generation, predecessors);
            }
            MetalApiObserve::Span copy_commit_span(MetalApiObserve::Site::CopyBatchCommit);
            MetalCommitCensus::Span census(MetalCommitCensus::Route::CopyBatch, batch.count, static_cast<std::uint64_t>(NativeMetalCost::queue_request));
            [batch.command commit];
            census.Returned();
            copy_commit_span.Stop(false);
            Track(batch.command, {}, {}, census.Id());
            for (std::size_t i = 0; i < batch.count; ++i) {
                const auto bytes = batch.copies[i].destination.footprint;
                const auto writes = published[i].Writes();
                submissions.SealNativeWrites(writes);
                authority.Publish(writes);
                InvalidateAttachments({bytes.begin, bytes.end});
                for (const auto& write : writes)
                    InvalidateDecodedTextures(queue, write.begin, write.end);
            }
        } catch (...) {
            submissions.RejectWrites();
            throw;
        }
        NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchCommits, 1);
        NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchCopiesCommitted, batch.count);
        NativeMetalCost::Count(NativeMetalCost::TextureCopyBatchCommandBuffersSaved, batch.count - 1);
        batch = {.owner = this};
        return;
    }
    if (!pending)
        return;

    const auto trigger = NativeMetalCost::queue_request;
    NativeMetalCost::ScopeQueueWork work(NativeMetalCost::QueueWork::Draw);
    submissions.Reserve();
    if (submissions.Full())
        submissions.Fail("Native Metal draw group lacks a reserved submission slot");
    auto predecessors = submissions.Predecessors();
    auto ticket = group.Commit();
    if (!ticket)
        submissions.Fail("Native Metal draw group did not submit");
    auto& submitted = submissions.Track(*ticket);
    NativeMetalCost::Count(NativeMetalCost::Submits, 1);
    NativeMetalCost::Count(NativeMetalCost::PublishDraws, submitted.count);
    constexpr std::array trigger_counts{
        NativeMetalCost::DrawPublishOther, NativeMetalCost::DrawPublishFromDraw,
        NativeMetalCost::DrawPublishFromCopy, NativeMetalCost::DrawPublishFromFill,
        NativeMetalCost::DrawPublishFromDisplay, NativeMetalCost::DrawPublishFromSample,
        NativeMetalCost::DrawPublishFromPresent, NativeMetalCost::DrawPublishFromDrain,
    };
    NativeMetalCost::Count(trigger_counts[static_cast<std::size_t>(trigger)], 1);
    if (submitted.count == NativeMetalCost::DrawGroupLimit())
        NativeMetalCost::Count(NativeMetalCost::DrawGroupsAtCapacity, 1);
    try {
        NativeMetalCost::Scope ownership(NativeMetalCost::DrawPublishAuthority);
        ValidateMetalDrawTicket(submitted);
        const auto make_write = [&](const PicaMetalWriter& writer,
                                    const PicaMetalNativeAttachment& attachment) {
            return MakeMetalDrawWrite(submitted, writer, attachment.view, attachment.exporter,
                                      0, predecessors, attachment.rgba8);
        };
        static const bool dedup = [] {
            const auto* value = std::getenv("CARA_METAL_DEDUP_DRAW_PUBLICATIONS");
            return value && std::string_view(value) == "1";
        }();
        const auto same_write = [](const PicaMetalWriter& a, const PicaMetalWriter& b) {
            return a.backing_generation == b.backing_generation &&
                   a.bytes.begin == b.bytes.begin && a.bytes.end == b.bytes.end;
        };
        const auto publications = submitted.Publications();
        const auto& first = publications.front();
        auto count = submitted.count;
        // Publications are visible only after this command's completed output.
        // Identical records for each of its disjoint attachments have the same
        // bytes, generation, resource, export callback and predecessor chain.
        if (dedup && count > 1 &&
            std::all_of(publications.begin() + 1,
                        publications.begin() + count, [&](const auto& draw) {
                return same_write(first.color, draw.color) &&
                       same_write(first.depth_stencil, draw.depth_stencil);
            })) {
            const auto dirty = [](const PicaMetalWriter& write) {
                return write.bytes.begin != 0 || write.bytes.end != 0;
            };
            const auto eliminated = (count - 1) *
                (unsigned(dirty(first.color)) + unsigned(dirty(first.depth_stencil)));
            NativeMetalCost::Count(NativeMetalCost::DrawWritesElided, eliminated);
            count = 1;
        }
        static const bool reuse_publications = [] {
            const char* value = std::getenv("CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS");
            return value && std::string_view(value) == "1";
        }();
        if (reuse_publications && count == 1) {
            std::array<MetalGuestWrite, 2> writes;
            std::size_t size = 0;
            if (auto color = make_write(first.color, pending->color))
                writes[size++] = std::move(*color);
            if (auto depth = make_write(first.depth_stencil, pending->depth))
                writes[size++] = std::move(*depth);
            submissions.SealNativeWrites(std::span{writes}.first(size));
            authority.Publish(std::span{writes}.first(size));
        } else {
            std::vector<MetalGuestWrite> writes;
            writes.reserve(submitted.count * 2);
            for (std::size_t i = 0; i < count; ++i) {
                const auto& draw = publications[i];
                if (auto color = make_write(draw.color, pending->color))
                    writes.push_back(std::move(*color));
                if (auto depth = make_write(draw.depth_stencil, pending->depth))
                    writes.push_back(std::move(*depth));
            }
            submissions.SealNativeWrites(writes);
            authority.Publish(writes);
        }
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
    pending.reset();
}

bool PicaMetalNativeDrawLane::ReadGuest(PAddr begin, std::span<u8> scratch,
                                      const MetalGuestAuthority::GuestReader& ram) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Read, CopyBoundarySnapshot(this), MetalCommitCensus::Boundary::Range::Sized(begin,scratch.size()));
    NativeMetalCost::Scope cost(NativeMetalCost::VertexRead);
    // Pending GPU writes only need publishing before an overlapping read.
    // Match the ownership guard already used by RecordPica.
    if(pending_color_import && !pending && !HasTextureCopyBatch(this)) {
        // CPU vertex reads cannot consume an unsubmitted private attachment.
        submissions.CheckThread();
        submissions.Retire(false);
    } else if (HasTextureCopyBatch(this) || !NativeMetalCost::AvoidRedundantSetup() || !pending ||
               scratch.size() > std::numeric_limits<PAddr>::max() - begin) {
        PublishPending();
    } else {
        const auto end = begin + scratch.size();
        const auto aliases = [&](const PicaMetalNativeAttachment& attachment) {
            const auto range = attachment.view.authoritative_bytes;
            return begin < range.end && range.begin < end;
        };
        if (aliases(pending->color) || aliases(pending->depth))
            PublishPending();
        else
            submissions.Retire(false);
    }
    try {
        if (authority.ReadIntoScratch(begin, scratch, ram)) {
            MetalCommitCensus::Boundary::ReadOutcome(MetalCommitCensus::Boundary::Kind::ReadTrue);
            return true;
        }
    } catch (...) {
        MetalCommitCensus::Boundary::ReadOutcome(MetalCommitCensus::Boundary::Kind::ReadThrow);
        submissions.RejectWrites();
        throw;
    }
    MetalCommitCensus::Boundary::ReadOutcome(MetalCommitCensus::Boundary::Kind::ReadFalse);
    submissions.RejectWrites();
    return false;
}

void PicaMetalNativeDrawLane::InvalidateGuest(PAddr begin, PAddr end) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Invalidate, CopyBoundarySnapshot(this), MetalCommitCensus::Boundary::Range::Physical(begin,end));
    if (!HasTextureCopyBatch(this) && NativeMetalCost::DeferUnrelatedPublication() &&
        pending && begin <= end &&
        !OverlapsAttachment(begin, end, pending->color) &&
        !OverlapsAttachment(begin, end, pending->depth)) {
        submissions.CheckThread();
        submissions.Retire(false);
        NativeMetalCost::Count(NativeMetalCost::InvalidationNoPublish, 1);
    } else {
        PublishPending();
    }
    try {
        authority.Invalidate(begin, end);
        InvalidateAttachments({begin, end});
        InvalidateDecodedTextures(queue, begin, end);
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
}

bool PicaMetalNativeDrawLane::CanReleaseFcramWatchPage(PAddr page) {
    submissions.CheckThread();
    if (page < Memory::FCRAM_PADDR || page >= Memory::FCRAM_N3DS_PADDR_END ||
        (page & Memory::PAGE_MASK) || HasTextureCopyBatch(this))
        return false;
    const auto free = [&](PAddr first) {
        const auto last = first + Memory::PAGE_SIZE;
        if ((resident_color && OverlapsAttachment(first, last, *resident_color)) ||
            (resident_depth && OverlapsAttachment(first, last, *resident_depth)) ||
            (pending && (OverlapsAttachment(first, last, pending->color) ||
                         OverlapsAttachment(first, last, pending->depth))))
            return false;
        // Also validates any surviving producer's ownership and fault status.
        return authority.NativeSegments(first, last).empty();
    };
    if (!free(page))
        return false;
    const auto next = page + Memory::PAGE_SIZE;
    return next == Memory::FCRAM_N3DS_PADDR_END || free(next);
}

bool PicaMetalNativeDrawLane::ExportFlushBytes(const MetalGuestWrite& piece,
                                                    std::span<u8> output) {
    const auto exact = [&] {
        return piece.writer->ExportGuestBytes(piece.begin, piece.end, output);
    };
    if (!NativeMetalCost::CoalesceFlushReadbacks() || output.size() > 64)
        return exact();
    const auto* native = dynamic_cast<const MetalSurfaceWriter*>(piece.writer.get());
    // Shared buffer producers already export with a memcpy after completion.
    if (!native || native->RawGuestBuffer())
        return exact();

    auto& cache = flush_readback;
    if (cache.writer == piece.writer && cache.begin <= piece.begin && cache.end >= piece.end) {
        std::memcpy(output.data(), cache.bytes.data() + piece.begin - cache.begin, output.size());
        NativeMetalCost::Count(NativeMetalCost::FlushReadbackHit, 1);
        return true;
    }

    const auto owner = authority.OwningExtent(piece);
    const auto block = piece.begin & ~(FlushReadback::BlockBytes - 1u);
    const auto begin = std::max(owner.begin, block);
    const auto end = static_cast<PAddr>(
        std::min<u64>(owner.end, u64(block) + FlushReadback::BlockBytes));
    if (end < piece.end || end - begin <= output.size())
        return exact();

    // Publish no neighboring bytes to guest RAM. Reuse is limited to this
    // producer object and to bytes still validated by the authority on read.
    cache.writer.reset();
    const auto bytes = std::span(cache.bytes).first(end - begin);
    if (!piece.writer->ExportGuestBytes(begin, end, bytes))
        return exact();
    cache.writer = piece.writer;
    cache.begin = begin;
    cache.end = end;
    std::memcpy(output.data(), bytes.data() + piece.begin - begin, output.size());
    NativeMetalCost::Count(NativeMetalCost::FlushReadbackFill, 1);
    NativeMetalCost::Count(NativeMetalCost::FlushReadbackBytes, bytes.size());
    return true;
}

void PicaMetalNativeDrawLane::FlushGuest(
    PAddr begin, PAddr end, const std::function<bool(PAddr, std::span<const u8>)>& write) {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Flush, CopyBoundarySnapshot(this), MetalCommitCensus::Boundary::Range::Physical(begin,end));
    using namespace NativeMetalCost;
    Scope cost(Flush);
    const bool profile = Enabled();
    const auto start = profile ? Scope::Clock::now() : Scope::Clock::time_point{};
    u64 native_bytes = 0;
    u64 export_bytes = 0;
    u64 exports = 0;
    {
        Scope publish(FlushPublish);
        if (!HasTextureCopyBatch(this) && DeferUnrelatedPublication() &&
            pending && begin <= end &&
            !OverlapsAttachment(begin, end, pending->color) &&
            !OverlapsAttachment(begin, end, pending->depth)) {
            submissions.CheckThread();
            submissions.Retire(false);
            Count(FlushNoPublish, 1);
        } else {
            PublishPending();
        }
    }
    try {
        const auto native = [&] {
            Scope lookup(FlushFindOwners);
            return authority.NativeSegments(begin, end);
        }();
        const bool reuse = ReuseMaterializedGuestFlush();
        const auto copy = [&](const MetalGuestWrite& piece) {
            std::vector<u8> scratch(piece.end - piece.begin);
            {
                Scope export_guest(FlushExportGuest);
                if (!ExportFlushBytes(piece, scratch))
                    submissions.Fail("Could not export native Metal guest memory");
            }
            {
                Scope write_ram(FlushWriteRam);
                if (!write(piece.begin, scratch))
                    submissions.Fail("Could not write native Metal guest memory");
            }
            if (reuse)
                authority.MarkMaterialized(piece.begin, piece.end);
            export_bytes += scratch.size();
            ++exports;
        };
        for (const auto& piece : native) {
            native_bytes += piece.end - piece.begin;
            if (reuse) {
                for (const auto& missing : authority.UnmaterializedSegments(piece))
                    copy(missing);
            } else {
                copy(piece);
            }
        }
        if (profile) {
            Count(FlushNativeBytes, native_bytes);
            Count(FlushExportBytes, export_bytes);
            Count(FlushRamReuseBytes, native_bytes - export_bytes);
            const auto wall_ms = std::chrono::duration<double, std::milli>(
                Scope::Clock::now() - start).count();
            if (wall_ms >= 20)
                LOG_INFO(Render_OpenGL,
                         "Slow Metal guest flush [0x{:08x},0x{:08x}) ms={} native_regions={} "
                         "native_bytes={} exports={} exported_bytes={}",
                         begin, end, wall_ms, native.size(), native_bytes, exports, export_bytes);
        }
    } catch (...) {
        submissions.RejectWrites();
        throw;
    }
}

void PicaMetalNativeDrawLane::Drain() {
    MetalCommitCensus::Boundary::Operation boundary_operation(MetalCommitCensus::Boundary::Op::Drain, CopyBoundarySnapshot(this), {});
    PublishPending();
    submissions.Drain();
}

void ConnectNativePicaDispatch(VideoCore::RasterizerInterface& rasterizer,
                               std::shared_ptr<PicaMetalNativeDrawLane> lane,
                               PrepareNativePicaDraw prepare,
                               MetalGuestAuthority::GuestReader ram) {
    if (!lane || !prepare || !ram)
        throw std::invalid_argument("Native PICA dispatch requires render, binding and RAM owners");
    rasterizer.InstallNativePicaDraw(
        [lane = std::move(lane), prepare = std::move(prepare), ram = std::move(ram)](bool indexed) {
            const auto& state = Pica::g_state;
            const auto bindings = prepare(*lane, state, indexed);
            if (!bindings)
                throw std::runtime_error("Could not prepare native PICA draw bindings");
            if (bindings->draw.vertex_mode == PicaMetalVertexMode::Packed) {
                lane->RecordPica(state, indexed, bindings->selected_inputs, bindings->draw,
                                 bindings->views, bindings->color, bindings->depth, ram);
            } else {
                lane->Record(bindings->draw, bindings->views, bindings->color, bindings->depth);
            }
            return true;
        });
}

} // namespace Cara
