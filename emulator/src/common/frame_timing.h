// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace Common::FrameTiming {

struct PhaseCPUSamples {
    double wall_seconds = 0;
    double cpu_seconds = 0;
    std::uint64_t samples = 0;
    std::uint64_t clock_failures = 0;
};

enum class TextureAcquisitionPhase { Acquire, Selection, Validation, Reinterpretation, Allocation,
                                     Load, Upload, Mipmap, Count };
struct TextureAcquisitionSamples {
    std::uint64_t calls = 0;
    PhaseCPUSamples timing;
};

// Opt-in diagnostics on the emulation thread. No clocks are read during normal play.
struct Counters {
    bool enabled = false;
    // Private count collection can retain every work counter without phase clocks.
    // Frame pacing and separately reported ROI clocks are not phase diagnostics.
    bool clocked = true;
    // Requests, not unique frames: repeated command lists/draws/swaps count again.
    std::uint64_t pica_batch_irqs = 0;
    std::uint64_t repeat_candidates = 0;
    std::uint64_t repeat_issued = 0;
    std::uint64_t pica_command_lists = 0;
    std::uint64_t pica_shader_stream_packets = 0;
    std::uint64_t pica_shader_stream_words = 0;
    std::uint64_t pica_draw_requests = 0;
    std::uint64_t pica_post_irq_submissions = 0;
    std::uint64_t pica_post_irq_writes = 0;
    std::uint64_t pica_post_irq_draw_requests = 0;
    std::uint64_t pica_post_irq_jumps = 0;
    std::uint64_t pica_first_irq_remaining_words = 0;
    std::uint64_t experimental_ppf_scheduled = 0;
    std::uint64_t experimental_ppf_delivered = 0;
    std::uint64_t experimental_ppf_modeled_ns = 0;
    std::uint64_t experimental_ppf_queued_ticks = 0;
    std::uint64_t experimental_p3d_scheduled = 0;
    std::uint64_t experimental_p3d_delivered = 0;
    std::uint64_t experimental_p3d_retired = 0;
    std::uint64_t experimental_p3d_modeled_ns = 0;
    std::uint64_t experimental_p3d_queued_ticks = 0;
    std::uint64_t top_buffer_swaps = 0;
    // Top swaps with nonzero, distinct physical left/right addresses. This does
    // not establish that both views were rendered or presented.
    std::uint64_t stereo_top_buffer_swaps = 0;
    std::uint64_t texture_lookup_checks = 0;
    std::uint64_t texture_lookup_hits = 0;
    std::uint64_t texture_lookup_misses = 0;
    std::uint64_t texture_lookup_stores = 0;
    std::uint64_t texture_lookup_ambiguous_rejects = 0;
    std::uint64_t texture_lookup_epoch_rejects = 0;
    std::uint64_t texture_lookup_verified_hits = 0;
    std::uint64_t texture_lookup_verify_mismatches = 0;

    double draw_framebuffer_acquire_seconds = 0;
    std::uint64_t draw_framebuffer_acquire_calls = 0;
    double draw_texture_acquire_seconds = 0;
    std::uint64_t draw_texture_acquire_calls = 0;
    double draw_shader_setup_seconds = 0;
    std::uint64_t draw_shader_setup_calls = 0;
    double draw_dirty_invalidate_seconds = 0;
    std::uint64_t draw_dirty_invalidate_calls = 0;
    double render_reinterpret_check_seconds = 0;
    std::uint64_t render_reinterpret_check_calls = 0;
    std::uint64_t render_reinterpret_invocations = 0;
    std::uint64_t render_reinterpret_find_calls = 0;
    std::uint64_t render_reinterpret_avoided_calls = 0;
    std::uint64_t render_reinterpret_repeat_opportunities = 0;
    std::uint64_t contiguous_transfer_loads = 0;
    std::uint64_t contiguous_transfer_stores = 0;
    std::uint64_t contiguous_transfer_bytes = 0;

    double framebuffer_attachment_seconds = 0;
    PhaseCPUSamples framebuffer_attachment_cpu_samples;
    std::array<std::uint64_t, 4> framebuffer_attachment_calls{}; // color, depth+stencil, depth, stencil
    PhaseCPUSamples draw_submit_cpu_samples;
    PhaseCPUSamples vertex_orphan_cpu_samples;
    PhaseCPUSamples stream_map_cpu_samples;
    PhaseCPUSamples stream_unmap_cpu_samples;
    PhaseCPUSamples uniform_upload_cpu_samples;
    PhaseCPUSamples vertex_subimage_cpu_samples;
    PhaseCPUSamples surface_download_cpu_samples;
    PhaseCPUSamples surface_read_pixels_cpu_samples;
    std::array<TextureAcquisitionSamples, static_cast<std::size_t>(TextureAcquisitionPhase::Count)>
        texture_acquisition_samples{};
    std::uint64_t surface_subrect_candidates = 0;
    std::uint64_t surface_subrect_early_rejects = 0;
    std::uint64_t texture_exact_candidates = 0;
    std::uint64_t texture_exact_wrong_layout = 0;
    std::uint64_t texture_exact_early_rejects = 0;
    std::uint64_t texture_exact_validity_lookups = 0;
    double shader_seconds = 0;
    double guest_cpu_seconds = 0;
    double draw_seconds = 0;
    double vertex_prepare_seconds = 0;
    double vertex_upload_seconds = 0;
    std::uint64_t vertex_index_cache_hits = 0;
    std::uint64_t vertex_index_cache_misses = 0;
    std::uint64_t vertex_index_cache_bytes = 0;
    std::uint64_t vertex_index_compare_span_bytes = 0;
    std::uint64_t packed_vertices_guest_copy_bytes = 0;
    std::uint64_t packed_vertices_constant_copy_bytes = 0;
    std::uint64_t packed_vertices_resize_zero_bytes = 0;
    std::uint64_t packed_vertices_clear_bytes = 0;
    std::uint64_t packed_vertices_leased_bytes = 0;
    std::uint64_t vertex_shared_upload_bytes = 0;
    double texture_feedback_copy_seconds = 0;
    std::uint64_t texture_feedback_copies = 0;
    std::uint64_t texture_feedback_copy_bytes = 0;
    std::uint64_t lit_pair_probe_draws = 0;
    std::uint64_t lit_pair_probe_unavailable_draws = 0;
    std::uint64_t lit_pair_probe_vertices = 0;
    std::uint64_t lit_pair_probe_unique_pairs = 0;
    std::uint64_t lit_pair_probe_baseline_vs_runs = 0;
    std::uint64_t lit_pair_probe_lru16_misses = 0;
    std::uint64_t lit_pair_probe_lru32_misses = 0;
    std::uint64_t lit_pair_probe_lru16_vs_runs = 0;
    std::uint64_t lit_pair_probe_lru32_vs_runs = 0;
    std::uint64_t lit_pair_probe_pair_table_bytes = 0;
    std::uint64_t lit_pair_probe_selected_draws = 0;
    std::uint64_t lit_pair_probe_selected_baseline_vs_runs = 0;
    std::uint64_t lit_pair_probe_selected_lru32_vs_runs = 0;

    double vertex_reuse_check_seconds = 0;
    std::uint64_t vertex_upload_reused_bytes = 0;
    std::uint64_t vertex_upload_reused_textures = 0;
    double vertex_orphan_upload_seconds = 0;
    double vertex_storage_allocate_seconds = 0;
    double vertex_subimage_upload_seconds = 0;
    std::uint64_t vertex_upload_bytes = 0;
    std::uint64_t vertex_index_upload_bytes = 0;
    std::uint64_t gpu_input_records = 0;
    std::uint64_t gpu_indexed_input_draws = 0;
    std::uint64_t gpu_packed_input_draws = 0;
    std::uint64_t packed_validation_failures = 0;
    std::uint64_t packed_verified_draws = 0;
    std::uint64_t vertex_orphan_upload_bytes = 0;
    std::uint64_t vertex_gl_image_calls = 0;
    std::uint64_t vertex_gl_subimage_calls = 0;
    std::uint64_t vertex_upload_bank_budget_bytes = 0;
    std::uint64_t vertex_reuse_expanded = 0;
    std::uint64_t vertex_reuse_unique = 0;
    std::uint64_t vertex_reuse_attribute_bytes = 0;
    std::uint64_t vertex_reuse_unique_attribute_bytes = 0;
    std::uint64_t vertex_reuse_invalid_draws = 0;
    double stream_map_seconds = 0;
    double stream_unmap_seconds = 0;
    std::uint64_t stream_map_calls = 0;
    std::uint64_t stream_unmap_calls = 0;
    std::uint64_t stream_mapped_bytes = 0;
    double uniform_upload_seconds = 0;
    double draw_lut_upload_seconds = 0;
    double lighting_fog_lut_seconds = 0;
    double procedural_lut_seconds = 0;
    double lut_texture_setup_seconds = 0;
    double lut_texture_transfer_seconds = 0;
    double lut_texture_restore_seconds = 0;
    std::uint64_t lut_texture_uploads = 0;
    std::uint64_t lut_texture_bytes = 0;
    std::uint64_t lighting_lut_pbo_uploads = 0;
    std::uint64_t lighting_lut_pbo_fallbacks = 0;
    double state_apply_seconds = 0;
    double draw_submit_seconds = 0;
    double surface_remap_seconds = 0;
    std::uint64_t surface_remap_calls = 0;
    std::uint64_t surface_remap_bytes = 0;
    double surface_pack_seconds = 0;
    double surface_download_seconds = 0;
    double surface_read_pixels_seconds = 0;
    std::uint64_t surface_read_pixels_calls = 0;
    double shader_compile_seconds = 0;
    double gpu_wait_seconds = 0;
    // Owner-only optional boundary probe; presenter threads never write here.
    double mailbox_total_seconds = 0, mailbox_lock_seconds = 0, mailbox_cv_seconds = 0;
    double mailbox_compose_seconds = 0, mailbox_fence_seconds = 0;
    double mailbox_flush_seconds = 0, mailbox_publish_seconds = 0;
    std::uint64_t mailbox_calls = 0, mailbox_cv_calls = 0, mailbox_cv_timeouts = 0;
    std::uint64_t mailbox_wait_present_sum = 0, mailbox_clock_failures = 0;

    std::uint64_t surface_download_calls = 0;
    std::uint64_t surface_download_bytes = 0;
    std::uint64_t cpu_surface_invalidations = 0;
    std::uint64_t shader_compile_calls = 0;
    std::uint64_t lit_draws = 0;
    std::uint64_t fog_draws = 0;
    std::uint64_t lit_fog_draws = 0;
    std::uint64_t lighting_lut_bytes = 0;
    std::uint64_t fog_lut_bytes = 0;
    std::array<std::uint64_t, 3> lut_upload_kinds{};
    std::array<double, 3> lut_upload_wall_seconds{};
    std::uint64_t active_light_sum = 0;
    std::uint64_t guest_ticks = 0;
    std::array<std::uint32_t, 4> last_guest_pc{};
    std::array<std::uint64_t, 4> guest_core_ticks{};
    std::uint64_t vertex_upload_fallbacks = 0;
    std::uint64_t vertex_storage_allocations = 0;
    std::uint64_t vertex_pool_peak_bytes = 0;
    double readback_seconds = 0;
    double present_seconds = 0;
    std::uint64_t shader_calls = 0;
    std::uint64_t gpu_feedback_vertex_draws = 0;
    std::uint64_t gpu_feedback_source_vertices = 0;
    std::uint64_t gpu_lit_pair_draws = 0;
    std::uint64_t gpu_lit_pair_vertices = 0;
    std::uint64_t gpu_lit_pair_ids = 0;
    struct LitIndexSelection {
        std::uint64_t packed_input_required = 0;
        std::uint64_t shadow_route = 0;
        std::uint64_t feedback_route = 0;
        std::uint64_t pair_data_unavailable = 0;
        std::uint64_t reuse_below_threshold = 0;
        std::uint64_t selected = 0;
        std::uint64_t program_pending = 0;
        std::array<std::uint64_t, 4> topology{};
    } lit_index_selection;
    std::uint64_t gpu_indexed_shader_fallbacks = 0;
    std::uint64_t gpu_native_element_draws = 0;
    std::uint64_t gpu_native_elements_saved = 0;
    std::uint64_t runtime_tev_selections = 0;
    std::uint64_t deferred_lighting_fog_lut_syncs = 0;
    std::uint64_t persistent_uniform_writes = 0;
    std::uint64_t persistent_uniform_waits = 0;
    std::uint64_t masked_color_draws = 0, masked_color_noop = 0;
    std::uint64_t masked_color_alpha_always = 0, masked_color_alpha_never = 0;
    std::uint64_t masked_color_noop_alpha_always = 0, masked_color_lit = 0;
    std::uint64_t masked_color_existing = 0, masked_color_cube_alias = 0;
    std::uint64_t masked_color_lut_alias = 0, masked_color_nonzero_images = 0;
    std::array<std::uint64_t, 3> masked_color_sampler_alias{};
    std::uint64_t readonly_color_attempts = 0, readonly_color_retained = 0;
    std::uint64_t readonly_color_feedback_rejects = 0, readonly_color_alias_rejects = 0;
    std::uint64_t depth_only_fbo_eligible = 0;
    std::uint64_t depth_only_fbo_acquires = 0, depth_only_fbo_attachments = 0;
    std::uint64_t depth_only_fbo_hits = 0, depth_only_fbo_failures = 0;
    std::uint64_t color_fill_fbo_acquires = 0;
    std::uint64_t color_fill_fbo_attachments = 0;
    std::uint64_t color_fill_fbo_hits = 0;
    std::uint64_t draw_fbo_hits = 0;
    std::uint64_t draw_fbo_builds = 0;
    std::uint64_t gpu_direct_vertex_draws = 0;
    std::uint64_t gpu_direct_vertices = 0;
    std::uint64_t gpu_direct_unique_inputs = 0;
    // GPU input staging attempts after topology validation; a later shader
    // rejection may still send the draw through the existing CPU fallback.
    std::uint64_t vertex_input_stage_draws = 0;
    std::uint64_t vertex_configured_input_registers = 0;
    std::uint64_t vertex_selected_input_registers = 0;
    std::uint64_t vertex_pruned_input_draws = 0;
    std::uint64_t gpu_vertex_draws = 0;
    std::uint64_t gpu_vertices = 0;
    std::uint64_t cpu_vertex_draws = 0;
};
inline thread_local Counters counters;
// Keep the collection policy across a frame window/load reset.
inline void ResetWindowCounters(Counters& value) {
    const bool enabled = value.enabled, clocked = value.clocked;
    value = {};
    value.enabled = enabled;
    value.clocked = clocked;
}
// Centralized phase-only clocks. Test hooks exercise the actual scope branches;
// production builds always call the original clocks when clocked is true.
inline std::chrono::steady_clock::time_point ReadPhaseWallClock() {
    if (!counters.clocked) return {};
#ifdef CARA_FRAME_TIMING_TEST_CLOCKS
    return TestPhaseWallClock();
#else
    return std::chrono::steady_clock::now();
#endif
}
inline double ReadPhaseCPUClock() {
    if (!counters.clocked) return -1;
#ifdef CARA_FRAME_TIMING_TEST_CLOCKS
    return TestPhaseCPUClock();
#else
#if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec value{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) == 0)
        return double(value.tv_sec) + double(value.tv_nsec) * 1e-9;
#endif
    return -1;
#endif
}


// Called at the original post-upload bookkeeping point, after the original
// trace/count admission. Keeping this mixed block together makes clock-free
// collection retain exactly the lighting/fog byte and upload-kind updates.
inline void RecordLightingFogUpload(std::uint64_t lighting_bytes, std::uint64_t fog_bytes,
                                   std::chrono::steady_clock::time_point started,
                                   bool clock_upload) {
    const auto kind = lighting_bytes && fog_bytes ? 2 : fog_bytes ? 1 : 0;
    ++counters.lut_upload_kinds[kind];
    counters.lighting_lut_bytes += lighting_bytes;
    counters.fog_lut_bytes += fog_bytes;
    if (clock_upload && counters.clocked)
        counters.lut_upload_wall_seconds[kind] +=
            std::chrono::duration<double>(ReadPhaseWallClock() - started).count();
}

inline bool TextureAcquisitionProfileEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("CARA_TEXTURE_ACQUISITION_PROFILE");
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
}
inline thread_local unsigned texture_acquisition_depth = 0;
inline bool TextureAcquisitionTracingActive() {
    return counters.enabled && texture_acquisition_depth != 0;
}
class TextureAcquisitionContext {
public:
    TextureAcquisitionContext() : active(counters.enabled && TextureAcquisitionProfileEnabled()) {
        if (active) ++texture_acquisition_depth;
    }
    ~TextureAcquisitionContext() { if (active) --texture_acquisition_depth; }
    TextureAcquisitionContext(const TextureAcquisitionContext&) = delete;
    TextureAcquisitionContext& operator=(const TextureAcquisitionContext&) = delete;
private:
    bool active;
};

// Calls are exact; wall/thread CPU totals contain only selected calls. Nested
// phases overlap, and must not be summed or extrapolated to whole-run totals.
// Unlike Scope, unsampled calls do not read either clock.
class TextureAcquisitionScope {
public:
    explicit TextureAcquisitionScope(TextureAcquisitionPhase phase) {
        if (!TextureAcquisitionTracingActive()) return;
        const auto index = static_cast<std::size_t>(phase);
        auto& value = counters.texture_acquisition_samples[index];
        ++value.calls;
        if (!counters.clocked) return;
        static thread_local std::array<std::uint64_t,
            static_cast<std::size_t>(TextureAcquisitionPhase::Count)> sequence{};
        const auto mixed = std::uint32_t(++sequence[index]) * 0x9E3779B9u;
        if ((mixed >> 26) != 0) return;
        sample = &value.timing;
        started = ReadPhaseWallClock();
        cpu_started = ReadCPU();
        if (cpu_started < 0) {
            ++sample->clock_failures;
            sample = nullptr;
        }
    }
    ~TextureAcquisitionScope() {
        if (!sample) return;
        const double ended = ReadCPU();
        const double wall = std::chrono::duration<double>(
            ReadPhaseWallClock() - started).count();
        if (ended < cpu_started) { ++sample->clock_failures; return; }
        sample->wall_seconds += wall;
        sample->cpu_seconds += ended - cpu_started;
        ++sample->samples;
    }
    TextureAcquisitionScope(const TextureAcquisitionScope&) = delete;
    TextureAcquisitionScope& operator=(const TextureAcquisitionScope&) = delete;
private:
    static double ReadCPU() {
        return ReadPhaseCPUClock();
    }
    PhaseCPUSamples* sample = nullptr;
    double cpu_started = 0;
    std::chrono::steady_clock::time_point started;
};

inline bool RenderBookkeepingProfileEnabled() {
    static const bool enabled = [] {
        const char* value = std::getenv("CARA_RENDER_BOOKKEEPING_PROFILE");
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
}

enum class Phase { SurfaceRemap, SurfacePack, UniformUpload, LUTUpload, StreamMap, StreamUnmap, StateApply, Shader, Readback, Present, GuestCPU, Draw, VertexPrepare, VertexUpload, VertexReuseCheck, VertexOrphanUpload, VertexStorageAllocate, VertexSubImageUpload, DrawSubmit, SurfaceDownload, SurfaceReadPixels, ShaderCompile, GPUWait, DrawFramebufferAcquire, DrawTextureAcquire, TextureFeedbackCopy, DrawShaderSetup, DrawDirtyInvalidate, ReinterpretCheck, LightingFogLUT, ProceduralLUT,
                   LUTTextureSetup, LUTTextureTransfer, LUTTextureRestore, FramebufferAttachment };
class Scope {
public:
    explicit Scope(Phase phase_, bool enabled = true)
        : phase(phase_), active(counters.enabled && enabled), clocked(active && counters.clocked) {
        if (!active || !clocked) return;
        started = ReadPhaseWallClock();
        int sample_phase = -1;
        if (phase == Phase::DrawSubmit) sample_phase = 0;
        else if (phase == Phase::VertexOrphanUpload) sample_phase = 1;
        else if (phase == Phase::StreamMap) sample_phase = 2;
        else if (phase == Phase::StreamUnmap) sample_phase = 3;
        else if (phase == Phase::UniformUpload) sample_phase = 4;
        else if (phase == Phase::VertexSubImageUpload) sample_phase = 5;
        else if (phase == Phase::SurfaceDownload) sample_phase = 6;
        else if (phase == Phase::SurfaceReadPixels) sample_phase = 7;
        else if (phase == Phase::FramebufferAttachment) sample_phase = 8;
        if (sample_phase < 0 || !CPUSamplingEnabled()) return;
        static thread_local std::array<std::uint64_t, 9> sample_sequence{};
        // Use high bits of a multiplicative hash, avoiding a fixed draw-slot
        // pattern when a frame repeatedly submits a multiple of 64 draws.
        const auto mixed = std::uint32_t(++sample_sequence[sample_phase]) * 0x9E3779B9u;
        if ((mixed >> 26) != 0) return;
        cpu_sample = sample_phase == 8 ? &counters.framebuffer_attachment_cpu_samples
                   : sample_phase == 0 ? &counters.draw_submit_cpu_samples
                   : sample_phase == 1 ? &counters.vertex_orphan_cpu_samples
                                       : sample_phase == 2 ? &counters.stream_map_cpu_samples
                   : sample_phase == 3 ? &counters.stream_unmap_cpu_samples
                   : sample_phase == 4 ? &counters.uniform_upload_cpu_samples
                                       : sample_phase == 5 ? &counters.vertex_subimage_cpu_samples
                   : sample_phase == 6 ? &counters.surface_download_cpu_samples
                                       : &counters.surface_read_pixels_cpu_samples;
        cpu_started = ReadThreadCPUTime();
        if (cpu_started < 0) {
            ++cpu_sample->clock_failures;
            cpu_sample = nullptr;
        }
    }
    ~Scope() {
        if (!active) return;
        const double cpu_ended = cpu_sample ? ReadThreadCPUTime() : -1;
        const double seconds = clocked ? std::chrono::duration<double>(ReadPhaseWallClock() - started).count() : 0;
        if (cpu_sample) {
            if (cpu_ended >= cpu_started) {
                cpu_sample->wall_seconds += seconds;
                cpu_sample->cpu_seconds += cpu_ended - cpu_started;
                ++cpu_sample->samples;
            } else ++cpu_sample->clock_failures;
        }
        if (phase == Phase::FramebufferAttachment) {
            counters.framebuffer_attachment_seconds += seconds;
        } else if (phase == Phase::SurfaceRemap) {
            counters.surface_remap_seconds += seconds;
        } else if (phase == Phase::SurfacePack) {
            counters.surface_pack_seconds += seconds;
        } else if (phase == Phase::UniformUpload) {
            counters.uniform_upload_seconds += seconds;
        } else if (phase == Phase::LUTUpload) {
            counters.draw_lut_upload_seconds += seconds;
        } else if (phase == Phase::LightingFogLUT) {
            counters.lighting_fog_lut_seconds += seconds;
        } else if (phase == Phase::ProceduralLUT) {
            counters.procedural_lut_seconds += seconds;
        } else if (phase == Phase::LUTTextureSetup) {
            counters.lut_texture_setup_seconds += seconds;
        } else if (phase == Phase::LUTTextureTransfer) {
            counters.lut_texture_transfer_seconds += seconds;
            ++counters.lut_texture_uploads;
        } else if (phase == Phase::LUTTextureRestore) {
            counters.lut_texture_restore_seconds += seconds;
        } else if (phase == Phase::StreamMap) {
            counters.stream_map_seconds += seconds;
            ++counters.stream_map_calls;
        } else if (phase == Phase::StreamUnmap) {
            counters.stream_unmap_seconds += seconds;
            ++counters.stream_unmap_calls;
        } else if (phase == Phase::StateApply) {
            counters.state_apply_seconds += seconds;
        } else if (phase == Phase::Shader) {
            counters.shader_seconds += seconds;
            ++counters.shader_calls;
        } else if (phase == Phase::Readback) {
            counters.readback_seconds += seconds;
        } else if (phase == Phase::GuestCPU) {
            counters.guest_cpu_seconds += seconds;
        } else if (phase == Phase::Draw) {
            counters.draw_seconds += seconds;
        } else if (phase == Phase::VertexPrepare) {
            counters.vertex_prepare_seconds += seconds;
        } else if (phase == Phase::VertexReuseCheck) {
            counters.vertex_reuse_check_seconds += seconds;
        } else if (phase == Phase::VertexUpload) {
            counters.vertex_upload_seconds += seconds;
        } else if (phase == Phase::VertexOrphanUpload) {
            counters.vertex_orphan_upload_seconds += seconds;
        } else if (phase == Phase::VertexStorageAllocate) {
            counters.vertex_storage_allocate_seconds += seconds;
        } else if (phase == Phase::VertexSubImageUpload) {
            counters.vertex_subimage_upload_seconds += seconds;
        } else if (phase == Phase::DrawSubmit) {
            counters.draw_submit_seconds += seconds;
        } else if (phase == Phase::SurfaceDownload) {
            counters.surface_download_seconds += seconds;
        } else if (phase == Phase::SurfaceReadPixels) {
            counters.surface_read_pixels_seconds += seconds;
            ++counters.surface_read_pixels_calls;
        } else if (phase == Phase::ShaderCompile) {
            counters.shader_compile_seconds += seconds;
            ++counters.shader_compile_calls;
        } else if (phase == Phase::DrawFramebufferAcquire) {
            counters.draw_framebuffer_acquire_seconds += seconds;
            ++counters.draw_framebuffer_acquire_calls;
        } else if (phase == Phase::DrawTextureAcquire) {
            counters.draw_texture_acquire_seconds += seconds;
            ++counters.draw_texture_acquire_calls;
        } else if (phase == Phase::TextureFeedbackCopy) {
            counters.texture_feedback_copy_seconds += seconds;
        } else if (phase == Phase::DrawShaderSetup) {
            counters.draw_shader_setup_seconds += seconds;
            ++counters.draw_shader_setup_calls;
        } else if (phase == Phase::DrawDirtyInvalidate) {
            counters.draw_dirty_invalidate_seconds += seconds;
            ++counters.draw_dirty_invalidate_calls;
        } else if (phase == Phase::ReinterpretCheck) {
            counters.render_reinterpret_check_seconds += seconds;
            ++counters.render_reinterpret_check_calls;
        } else if (phase == Phase::GPUWait) {
            counters.gpu_wait_seconds += seconds;
        } else {
            counters.present_seconds += seconds;
        }
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
private:
    static bool CPUSamplingEnabled() {
        static const bool enabled = [] {
            const char* value = std::getenv("CARA_PHASE_CPU_TIMING");
            return value && std::strcmp(value, "1") == 0;
        }();
        return enabled;
    }
    static double ReadThreadCPUTime() {
        return ReadPhaseCPUClock();
    }
    // Approximately one in 64 calls, reported as samples rather than a phase
    // total: deterministic selection and clock overhead can still bias results.
    PhaseCPUSamples* cpu_sample = nullptr;
    double cpu_started = 0;
    Phase phase;
    bool active;
    bool clocked;
    std::chrono::steady_clock::time_point started;
};
} // namespace Common::FrameTiming
