// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_opengl/gl_shader_manager.h"
#include <cstring>
#include "pica_metal_draw_group.h"
#include "pica_metal_frame_cost.hh"
#include "pica_metal_surface_writer.h"
#include "common/logging/log.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <string_view>
#include <cstdio>
#include <pthread.h>
#include "common/host_render_queue.h"
#include "common/cpu_category_timing.h"
#include "pica_metal_depth_clear_encoding.hh"
#include "pica_metal_encoder_frame.h"
#include "video_core/video_core.h"

namespace Cara {
bool EncodeGroupedMetalDraw(id<MTLCommandBuffer> command, PicaMetalUploadArena& arena,
                           const TexturedMetalDraw& draw);
bool CloseGroupedMetalDraw(id<MTLCommandBuffer> command);
void AbortGroupedMetalDraw(id<MTLCommandBuffer> command) noexcept;

namespace {

bool Valid(PicaGuestRange range) {
    return range.begin < range.end && range.end <= (std::uint64_t{1} << 32);
}

bool Covers(PicaGuestRange outer, PicaGuestRange inner) {
    return (inner.begin == 0 && inner.end == 0) ||
           (Valid(inner) && outer.begin <= inner.begin && inner.end <= outer.end);
}

bool Overlaps(PicaGuestRange a, PicaGuestRange b) {
    return a.begin < b.end && b.begin < a.end;
}

bool CompatibleReadRanges(PicaGuestRange a, PicaGuestRange b) {
    return !Overlaps(a, b) || (a.begin == b.begin && a.end == b.end);
}

bool SameBacking(const PicaMetalSurfaceView& a, const PicaMetalSurfaceView& b) {
    return a.texture == b.texture && a.backing_generation == b.backing_generation;
}

bool CompatibleTexture(id<MTLDevice> device, const PicaMetalSurfaceView& view,
                       id<MTLTexture> used, MTLTextureUsage usage) {
    return view.texture && view.texture == used && used.device == device &&
           used.hazardTrackingMode == MTLHazardTrackingModeTracked &&
           (used.usage & usage) == usage && view.backing_generation;
}

bool CompatibleView(id<MTLDevice> device, const PicaMetalSurfaceView& view,
                    id<MTLTexture> used, MTLTextureUsage usage) {
    return CompatibleTexture(device, view, used, usage) && Valid(view.authoritative_bytes);
}

} // namespace

PicaMetalCompletion PicaMetalValidationReceipt::Poll() const {
    // Metal Completed/Error are final states. Once every shader-side check
    // passes, neither the command nor its immutable validation can change.
    // https://developer.apple.com/documentation/metal/mtlcommandbuffer/status
    const auto terminal = checked.load(std::memory_order_acquire);
    if (terminal != PicaMetalCompletion::Pending)
        return terminal;
    if (!command || command.status < MTLCommandBufferStatusCommitted ||
        command.status == MTLCommandBufferStatusError || command.error) {
        LOG_ERROR(Render_OpenGL, "Metal depth validation command failed (status {}): {}",
                  unsigned(command.status), command.error.localizedDescription.UTF8String ?: "no Metal error");
        checked.store(PicaMetalCompletion::Failed, std::memory_order_release);
        return PicaMetalCompletion::Failed;
    }
    if (command.status != MTLCommandBufferStatusCompleted)
        return PicaMetalCompletion::Pending;
    // Several descendant snapshots can inspect this same receipt concurrently.
    // Serialize only its first completed inspection and one-time ARC releases.
    // No GPU wait is performed while holding this mutex.
    std::lock_guard lock(inspection);
    const auto inspected = checked.load(std::memory_order_relaxed);
    if (inspected != PicaMetalCompletion::Pending)
        return inspected;
    const auto check_source = [&](const auto& writer) {
        const auto status = writer ? writer->Status() : MetalGuestWriteStatus::Complete;
        if (status == MetalGuestWriteStatus::Failed) {
            NativeMetalCost::Count(NativeMetalCost::AsyncDepthChecksFailed, 1);
            checked.store(PicaMetalCompletion::Failed, std::memory_order_release);
            return PicaMetalCompletion::Failed;
        }
        return status == MetalGuestWriteStatus::Pending ? PicaMetalCompletion::Pending
                                                       : PicaMetalCompletion::Complete;
    };
    const auto source_state = check_source(source);
    if (source_state != PicaMetalCompletion::Complete)
        return source_state;
    for (const auto& writer : more_sources) {
        const auto writer_state = check_source(writer);
        if (writer_state != PicaMetalCompletion::Complete)
            return writer_state;
    }
    {
        for (std::size_t i = 0; i < error_count; ++i) {
            const auto& buffer = errors[i];
            const bool valid_buffer = buffer && buffer.device == command.device &&
                buffer.length >= sizeof(u32) && buffer.storageMode == MTLStorageModeShared &&
                buffer.contents;
            const auto error = valid_buffer ? *static_cast<const u32*>(buffer.contents) : 0;
            if (!valid_buffer || error) {
                LOG_ERROR(Render_OpenGL,
                          "Metal depth validation failed at check {}/{} (buffer={}, bits=0x{:08x})",
                          i + 1, error_count, valid_buffer, error);
                NativeMetalCost::Count(NativeMetalCost::AsyncDepthChecksFailed, 1);
                checked.store(PicaMetalCompletion::Failed, std::memory_order_release);
                return PicaMetalCompletion::Failed;
            }
        }
        NativeMetalCost::Count(NativeMetalCost::AsyncDepthChecksPassed, 1);
        errors = {}; // Completed checks no longer retain their staging allocations.
        source.reset();
        more_sources.clear();
        checked.store(PicaMetalCompletion::Complete, std::memory_order_release);
    }
    return PicaMetalCompletion::Complete;
}

PicaMetalCompletion PicaMetalValidationReceipt::Wait() const {
    auto status = Poll();
    if (status != PicaMetalCompletion::Pending)
        return status;
    [command waitUntilCompleted];
    status = Poll();
    if (status != PicaMetalCompletion::Pending)
        return status;
    // The GPU dependency precedes this command. Its host completion or
    // validation receipt may still need resolving at a guest-read boundary.
    std::shared_ptr<const MetalSurfaceWriter> pending_source;
    Sources other_sources;
    {
        std::lock_guard lock(inspection);
        pending_source = source;
        other_sources = more_sources;
    }
    if ((pending_source && !pending_source->ValidateProducerCompletion()) ||
        std::ranges::any_of(other_sources, [](const auto& writer) {
            return !writer->ValidateProducerCompletion();
        })) {
        checked.store(PicaMetalCompletion::Failed, std::memory_order_release);
        return PicaMetalCompletion::Failed;
    }
    return Poll();
}

PicaMetalCompletion PicaMetalDrawTicket::Poll() const {
    if (!command) {
        return PicaMetalCompletion::Failed;
    }
    const auto status = command.status;
    if (status < MTLCommandBufferStatusCommitted || status == MTLCommandBufferStatusError || command.error) {
        return PicaMetalCompletion::Failed;
    }
    if (validation) {
        if (validation->Command() != command)
            return PicaMetalCompletion::Failed;
        const auto checked = validation->Poll();
        if (checked != PicaMetalCompletion::Complete)
            return checked;
    }
    return status == MTLCommandBufferStatusCompleted ? PicaMetalCompletion::Complete
                                                    : PicaMetalCompletion::Pending;
}

PicaMetalCompletion PicaMetalDrawTicket::WaitUntilGuestRead() const {
    if (Poll() == PicaMetalCompletion::Pending) {
        if (validation)
            return validation->Wait();
        [command waitUntilCompleted];
    }
    return Poll();
}

PicaMetalDrawGroup::PicaMetalDrawGroup(id<MTLCommandQueue> owner_queue, NSUInteger upload_page_bytes,
                                     id<MTLLibrary> library, unsigned scale)
    : queue(owner_queue), upload(owner_queue.device, upload_page_bytes), resolution(library, scale) {
    const auto* option=std::getenv("CARA_METAL_ENCODER_WORKER");
    worker_mode=option && std::string_view(option)=="1" && scale==1;
    if (worker_mode) {
        const auto* batching=std::getenv("CARA_METAL_ENCODER_BATCHED");
        batched_worker=batching && std::string_view(batching)=="1";
        // Existing diagnostics use producer-thread-local counters. Refuse this
        // combination rather than silently dropping the worker's CPU/work.
        if (NativeMetalCost::Enabled() || Common::CPUCategoryTiming::DiagnosticEnabled())
            throw std::runtime_error("Metal encoder worker requires common ledger/process CPU, not owner-only detailed counters");
        encoder_worker=std::make_unique<Common::HostRenderQueue>(128,32*1024*1024,
            [this] {
                pthread_setname_np("Cara Metal encoder");
                metal_encoder_requires_frame=true;
                timespec t{};if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t))
                    throw std::runtime_error("Metal worker CPU clock unavailable");
                worker_cpu_start=std::uint64_t(t.tv_sec)*1000000000ULL+t.tv_nsec;
            },[this] { @autoreleasepool {
                AbortGroupedMetalDraw(worker_command);
                upload.Cancel();
                if(worker_command.status>=MTLCommandBufferStatusCommitted &&
                   worker_command.status<MTLCommandBufferStatusCompleted)
                    [worker_command waitUntilCompleted];
                worker_command=nil;
                worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
                ResetNativeMetalUploadCachesForThread();
                metal_encoder_frame.reset();metal_encoder_requires_frame=false;
                timespec t{};if(!clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t))
                    worker_cpu_end=std::uint64_t(t.tv_sec)*1000000000ULL+t.tv_nsec;
            }});
        std::fputs("CARA_METAL_ENCODER_WORKER active=1\n",stderr);
    }
}

void PicaMetalDrawGroup::FlushEncodingBatch() {
    if(encoding_batch.Empty()) return;
    const auto command=pending.command;
    const auto bytes=encoding_batch.Bytes();
    const auto packet=encoding_batch.Take();
    encoder_worker->Submit([this,command,packet] { @autoreleasepool {
        for(const auto& draw:*packet) {
            ScopedMetalEncoderFrame frame(draw.Get().encoder_frame);
            if(!EncodeValidatedGroupedMetalDraw(command,upload,draw))
                throw std::runtime_error("Metal batched worker draw encoding failed");
            ++encoded_draws;
        }
        worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
    }},bytes+8*sizeof(TexturedMetalDraw)+128);
}

std::uint64_t PicaMetalDrawGroup::TakeUploadWaitNs() {
    return worker_mode ? worker_upload_wait_ns.exchange(0,std::memory_order_acq_rel)
                       : upload.TakeWaitNs();
}

void PicaMetalDrawGroup::StopEncodingWorker() noexcept {
    if (!encoder_worker) return;
    try { encoder_worker->Stop(); } catch (...) { faulted=true; }
    const auto stats=encoder_worker->GetStats();
    if(const auto* d=std::getenv("CARA_NATIVE_DIAGNOSTICS");d && std::string_view(d)=="1")
        std::fprintf(stderr,"CARA_METAL_ENCODER_WORKER_SUMMARY async=%llu sync=%llu encoded=%llu jobs=%llu completed=%llu cancelled=%llu errors=%llu blocked=%llu high_jobs=%zu high_bytes=%zu live_jobs=%zu worker_cpu_ns=%llu\n",
            (unsigned long long)async_draws,(unsigned long long)synchronous_draws,
            (unsigned long long)encoded_draws,(unsigned long long)stats.submissions,
            (unsigned long long)stats.completions,(unsigned long long)stats.cancelled,
            (unsigned long long)stats.errors,(unsigned long long)stats.blocked_submissions,
            stats.high_water_jobs,stats.high_water_bytes,stats.live_jobs,
            (unsigned long long)(worker_cpu_end>=worker_cpu_start?worker_cpu_end-worker_cpu_start:0));
    encoder_worker.reset();
}

PicaMetalDrawGroup::~PicaMetalDrawGroup() { Abort(); }

void PicaMetalDrawGroup::Abort() noexcept {
    if (std::this_thread::get_id() != owner)
        std::terminate(); // Metal encoding and its thread-local packets have one owner.
    faulted = true;
    if (worker_mode) {
        encoding_batch.Clear();
        StopEncodingWorker();
    }
    else {
        AbortGroupedMetalDraw(pending.command);
        upload.Cancel();
    }
    // A failed commit may already have submitted the prefix. Do not release its
    // local backing before completion, and never publish its rejected writes.
    if (pending.command.status >= MTLCommandBufferStatusCommitted &&
        pending.command.status < MTLCommandBufferStatusCompleted)
        [pending.command waitUntilCompleted];
    pending = {};
    color = {};
    depth_stencil = {};
}

PicaMetalDrawGroup::Result PicaMetalDrawGroup::Append(const TexturedMetalDraw& draw,
                                                     const PicaMetalDrawViews& views,
                                                     TexturedMetalDraw* transferable) {
    if(transferable && transferable!=&draw)
        throw std::logic_error("Metal transfer does not own the validated draw");
    if (!queue || faulted || (!worker_mode && upload.Failed())) {
        return Result::Fault;
    }
    const auto boundary = HasRecordedDraws() ? Result::BoundaryRequired : Result::Unsupported;
    const auto decline = [&](const char* stage) {
        if (boundary == Result::Unsupported)
            LOG_ERROR(Render_OpenGL, "Native Metal draw group {} mode={} vertices={} color=[{:x},{:x}) "
                      "depth=[{:x},{:x}) primary=[{:x},{:x}) secondary=[{:x},{:x})",
                      stage, unsigned(draw.vertex_mode), draw.vertex_count, views.color.authoritative_bytes.begin,
                      views.color.authoritative_bytes.end, views.depth_stencil.authoritative_bytes.begin,
                      views.depth_stencil.authoritative_bytes.end, views.sampled.authoritative_bytes.begin,
                      views.sampled.authoritative_bytes.end,
                      views.secondary_sampled ? views.secondary_sampled->authoritative_bytes.begin : 0,
                      views.secondary_sampled ? views.secondary_sampled->authoritative_bytes.end : 0);
        return boundary;
    };
    if (draw.primary_material_cube != views.primary_cube_faces.has_value())
        return decline("primary cube presence");
    if (views.primary_color_snapshot &&
        (views.primary_cube_faces || !draw.texture0 || draw.texture0 == draw.color ||
         (draw.texture0.usage & MTLTextureUsageRenderTarget) ||
         !Overlaps(views.sampled.authoritative_bytes, views.color.authoritative_bytes)))
        return decline("primary color snapshot");
    const auto compatible_depth_read = [&](const PicaMetalSurfaceView& sampled, unsigned slot) {
        const bool alias = Overlaps(sampled.authoritative_bytes, views.depth_stencil.authoritative_bytes);
        if (!(views.depth_snapshot_slots & (1u << slot)))
            return !alias;
        return alias && sampled.texture && sampled.texture != draw.depth_stencil &&
               !(sampled.texture.usage & MTLTextureUsageRenderTarget);
    };
    const auto compatible_cube_reads = [&](PicaGuestRange range) {
        return !views.primary_cube_faces ||
               std::all_of(views.primary_cube_faces->begin(), views.primary_cube_faces->end(),
                           [&](PicaGuestRange face) { return CompatibleReadRanges(range, face); });
    };
    if (draw.secondary_material.has_value() != views.secondary_sampled.has_value())
        return decline("secondary presence");
    if (const auto& s=views.secondary_sampled) {
        const auto& range=s->authoritative_bytes;
        // Decoded 2D inputs are immutable snapshots. Their guest ranges may
        // overlap, for example when one material reads more mip levels.
        if (!CompatibleView(queue.device,*s,draw.secondary_material->texture,MTLTextureUsageShaderRead) ||
            Overlaps(range,views.color.authoritative_bytes) ||
            !compatible_depth_read(*s, 1) ||
            !compatible_cube_reads(range))
            return decline("secondary view or alias");
    }
    if (draw.tertiary_material.has_value() != views.tertiary_sampled.has_value())
        return decline("tertiary presence");
    if (const auto& third = views.tertiary_sampled) {
        const auto range = third->authoritative_bytes;
        if (!views.secondary_sampled ||
            !CompatibleView(queue.device, *third, draw.tertiary_material->texture, MTLTextureUsageShaderRead) ||
            Overlaps(range, views.color.authoritative_bytes) ||
            !compatible_depth_read(*third, 2) ||
            !compatible_cube_reads(range))
            return decline("tertiary view or alias");
    }
    if (views.primary_cube_faces) {
        const auto& primary = views.sampled;
        if (!CompatibleTexture(queue.device, primary, draw.texture0, MTLTextureUsageShaderRead) ||
            primary.authoritative_bytes.begin || primary.authoritative_bytes.end ||
            !std::all_of(views.primary_cube_faces->begin(), views.primary_cube_faces->end(),
                [&](PicaGuestRange range) {
                    return Valid(range) && !Overlaps(range, views.color.authoritative_bytes) &&
                           !Overlaps(range, views.depth_stencil.authoritative_bytes);
                }))
            return decline("primary cube views or aliases");
    } else if (draw.texture0) {
        if (!CompatibleView(queue.device, views.sampled, draw.texture0, MTLTextureUsageShaderRead) ||
            (!views.primary_color_snapshot &&
             Overlaps(views.sampled.authoritative_bytes, views.color.authoritative_bytes)) ||
            !compatible_depth_read(views.sampled, 0))
            return decline("primary view or alias");
    } else if (views.sampled.texture || views.sampled.backing_generation ||
               views.sampled.authoritative_bytes.begin || views.sampled.authoritative_bytes.end) {
        return decline("unexpected primary view");
    }
    if (draw.lighting_lut && (draw.lighting_lut.device != queue.device ||
        !(draw.lighting_lut.usage & MTLTextureUsageShaderRead) ||
        draw.lighting_lut.hazardTrackingMode != MTLHazardTrackingModeTracked))
        return decline("lighting view");
    const auto depth_range = views.depth_stencil.authoritative_bytes;
    const bool depth_coverage = draw.unbacked_depth
        ? depth_range.begin == 0 && depth_range.end == 0
        : Valid(depth_range);
    if (!CompatibleView(queue.device, views.color, draw.color, MTLTextureUsageRenderTarget) ||
        !depth_coverage || !CompatibleTexture(queue.device, views.depth_stencil, draw.depth_stencil,
                                              MTLTextureUsageRenderTarget) ||
        !Covers(views.color.authoritative_bytes, views.color_dirty) ||
        !Covers(views.depth_stencil.authoritative_bytes, views.depth_stencil_dirty) ||
        Overlaps(views.color.authoritative_bytes, views.depth_stencil.authoritative_bytes)) {
        return decline("attachment coverage or alias");
    }
    if (worker_mode && !ValidateNativeMetalDrawSnapshot(draw)) return decline("worker draw snapshot");
    if (HasRecordedDraws()) {
        if (pending.count == NativeMetalCost::DrawGroupLimit()) {
            NativeMetalCost::Count(NativeMetalCost::DrawBoundaryCapacity, 1);
            return Result::BoundaryRequired;
        }
        if (!SameBacking(color, views.color) || !SameBacking(depth_stencil, views.depth_stencil)) {
            NativeMetalCost::Count(NativeMetalCost::DrawBoundaryBacking, 1);
            return Result::BoundaryRequired;
        }
    } else {
        const auto limit = NativeMetalCost::DrawGroupLimit();
        if (limit > pending.publications.size())
            pending.extended_publications =
                std::make_shared<std::vector<PicaMetalDrawPublication>>(limit);
        pending.command = [queue commandBuffer];
        if (worker_mode) {
            const auto command=pending.command;
            encoder_worker->Submit([this,command] { @autoreleasepool {
                worker_command=command;
                if(!upload.Begin(command)) throw std::runtime_error("Metal worker upload admission failed");
                worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
            }});
        } else if (!upload.Begin(pending.command)) {
            pending.command = nil;
            LOG_ERROR(Render_OpenGL, "Native Metal upload arena failed admission (fault={})",
                      upload.Failed());
            return upload.Failed() ? Result::Fault : Result::Unsupported;
        }
        color = views.color;
        depth_stencil = views.depth_stencil;
    }
    if (!HasRecordedDraws())
        scaled_group = resolution.Factor() > 1 && resolution.Begin(
            pending.command, draw.color, draw.depth_stencil, !draw.unbacked_depth);
    const auto encode = [&] {
        if (!scaled_group)
            return EncodeGroupedMetalDraw(pending.command, upload, draw);
        auto scaled = draw;
        const unsigned factor = resolution.Factor();
        scaled.color = resolution.Target().color;
        scaled.depth_stencil = resolution.Target().depth;
        scaled.viewport.originX *= factor; scaled.viewport.originY *= factor;
        scaled.viewport.width *= factor; scaled.viewport.height *= factor;
        scaled.scissor.x *= factor; scaled.scissor.y *= factor;
        scaled.scissor.width *= factor; scaled.scissor.height *= factor;
        OpenGL::UniformData common{};
        if (draw.common_uniform.size_bytes() != sizeof(common))
            return false;
        std::memcpy(&common, draw.common_uniform.data(), sizeof(common));
        common.scissor_x1 *= factor; common.scissor_y1 *= factor;
        common.scissor_x2 *= factor; common.scissor_y2 *= factor;
        scaled.common_uniform = std::as_bytes(std::span(&common, 1));
        return EncodeGroupedMetalDraw(pending.command, upload, scaled);
    };
    bool encoded=false;
    if (worker_mode) {
        // Metadata admission stays on the authority lane. A bad snapshot cannot
        // be accepted and then silently discarded by the encoding worker.
        const auto command=pending.command;
        // Capture on the producer, before any asynchronous handoff.
        const auto producer_frame=VideoCore::GetCurrentFrame();
        const auto* clear=active_depth_clear;
        constexpr std::size_t queue_bytes=32*1024*1024;
        if (draw.input_owner && draw.input_owner_bytes<=queue_bytes-sizeof(TexturedMetalDraw)-128 && !clear &&
            (!batched_worker || encoding_batch.FitsEmpty(draw.input_owner_bytes+sizeof(TexturedMetalDraw)+128))) {
            const auto charge=draw.input_owner_bytes+sizeof(TexturedMetalDraw)+128;
            if(batched_worker) {
                if(!encoding_batch.Fits(charge)) FlushEncodingBatch();
                if(transferable)
                    encoding_batch.Append(ValidatedOwnedMetalDraw(std::move(*transferable),producer_frame),charge);
                else
                    encoding_batch.Append(ValidatedOwnedMetalDraw(draw,producer_frame),charge);
                if(encoding_batch.Full()) FlushEncodingBatch();
            } else {
            auto packet=std::make_shared<TexturedMetalDraw>(draw);
            packet->encoder_frame=producer_frame;
            encoder_worker->Submit([this,command,packet] { @autoreleasepool {
                ScopedMetalEncoderFrame frame(packet->encoder_frame);
                if(!EncodeGroupedMetalDraw(command,upload,*packet))
                    throw std::runtime_error("Metal worker draw encoding failed");
                ++encoded_draws;
                worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
            }},draw.input_owner_bytes+sizeof(TexturedMetalDraw)+128);
            }
            ++async_draws;
            encoded=true;
        } else {
            // Borrowed spans and first-draw depth clears retain a synchronous
            // visibility boundary, but Metal encoding still has one worker owner.
            FlushEncodingBatch();
            encoded=encoder_worker->Call([this,command,&draw,clear,producer_frame] { @autoreleasepool {
                ScopedMetalEncoderFrame frame(producer_frame);
                ScopedPicaDepthClearEncoding scope(const_cast<PicaDepthClearEncoding*>(clear));
                const bool ok=EncodeGroupedMetalDraw(command,upload,draw);
                if(ok) ++encoded_draws;
                worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
                return ok;
            }});
            ++synchronous_draws;
        }
    } else encoded=encode();
    if (!encoded) {
        // The shared encoder returns false before encoding any draw. Its
        // consumed upload ranges may be dropped with an empty command; bytes
        // leased to an already recorded prefix must survive through commit.
        if (!HasRecordedDraws()) {
            resolution.Invalidate();
            if(worker_mode) encoder_worker->Call([this] { @autoreleasepool {
                AbortGroupedMetalDraw(worker_command);upload.Cancel();worker_command=nil;
            }});
            else { AbortGroupedMetalDraw(pending.command);upload.Cancel(); }
            pending.command = nil;
            color = {};
            depth_stencil = {};
        }
        return decline("draw encoder");
    }
    pending.Publications()[pending.count++] = {
        {views.color.backing_generation, views.color_dirty},
        {views.depth_stencil.backing_generation, views.depth_stencil_dirty},
    };
    return Result::Recorded;
}

std::optional<PicaMetalDrawTicket> PicaMetalDrawGroup::Commit() {
    if (!HasRecordedDraws()) {
        return std::nullopt;
    }
    if(worker_mode) FlushEncodingBatch();
    const bool submit_ok=worker_mode ? encoder_worker->Call([this] { @autoreleasepool {
        const bool ok=CloseGroupedMetalDraw(worker_command) && upload.Submit();
        worker_upload_wait_ns.fetch_add(upload.TakeWaitNs(),std::memory_order_relaxed);
        if(ok) worker_command=nil;
        return ok;
    }}) : CloseGroupedMetalDraw(pending.command) &&
        (!scaled_group || resolution.Resolve(pending.command)) && upload.Submit();
    if(worker_mode) encoder_worker->Drain();
    if (!submit_ok) {
        // The pre-encoded prefix has no valid writer ticket and may not be
        // silently discarded or marked guest-visible.
        faulted = true;
        return std::nullopt;
    }
    const PicaMetalDrawTicket committed = pending;
    pending = {};
    color = {};
    depth_stencil = {};
    return committed;
}

} // namespace Cara
