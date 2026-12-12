#ifdef CARA_ANDROID_GLES_ATLAS
#include "video_core/renderer_opengl/gl_owner_chain_trace.h"
#include "video_core/renderer_opengl/gl_real_vertex_capture.h"
#include "common/scope_exit.h"
#endif
#include "video_core/renderer_opengl/gl_stable_subrect_tie.h"
#include <fstream>
#include <unistd.h>
#include "video_core/renderer_opengl/gl_remap_layout_trace.h"
#include "cara/texture_copy_trace.h"
#include "video_core/renderer_opengl/gl_rasterizer_cache.h"
#include "video_core/renderer_opengl/gl_state_apply_cpu.h"
#include "video_core/renderer_opengl/gl_shader_unused_quaternion.h"
#include "video_core/renderer_opengl/gl_backlog_profile.h"
#include "video_core/renderer_opengl/gl_remap_origin_profile.h"
// Modified for Cara on 2026-11-12; see NOTICE for attribution.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <condition_variable>
#include <exception>
#include <stdexcept>
#include <limits>
#include <mutex>
#include <optional>
#include <string>

#include <android/log.h>
#include <android/native_window_jni.h>
#ifdef CARA_ANDROID_GLES_ATLAS
#include <sys/system_properties.h>
#include "atlas_uniform_policy.h"
#endif

#include "cara/adaptive_clock.h"
#include "cara/display_scaling.h"
#include "cara/p3d_completion.h"
#include "cara/play_profile.h"
#include "common/common_paths.h"
#include "common/file_util.h"
#ifdef CARA_ANDROID_GLES_ATLAS
#include "video_core/renderer_opengl/gl_attachment_trace.h"
#endif
#include "common/frame_timing.h"
#include "common/frame_work_counts.h"
#include "common/cpu_category_timing.h"
#include "core/cheats/cheats.h"
#include "core/core.h"
#include "core/frontend/applets/default_applets.h"
#include "core/frontend/mic.h"
#include "core/hle/service/am/am.h"
#include "core/hle/service/cfg/cfg.h"
#include "core/hle/service/hid/hid.h"
#include "core/hle/service/nfc/nfc.h"
#include "core/hle/service/ptm/ptm.h"
#include "core/loader/smdh.h"
#include "core/savestate.h"
#include "core/settings.h"
#ifdef CARA_GL_CONTEXT_DISPATCH
#include "video_core/renderer_opengl/gl_command_queue.h"
#endif
#include "video_core/renderer_opengl/gl_ios_compat.h"
#include "video_core/video_core.h"
#include "video_core/renderer_opengl/on_screen_display.h"

#include "camera/ndk_camera.h"
#include "camera/still_image_camera.h"
#include "config/main_settings.h"
#include "egl_android.h"
#include "input_manager.h"
#include "jni_common.h"
#include "keyboard.h"
#include "mem_region.h"
#include "mic.h"
#include "multiplayer.h"
#include "png_handler.h"
#include "saf_handler.h"

static ANativeWindow* s_surface = nullptr;
// Java retains the external surface independently of game lifetime.
static ANativeWindow* s_external_surface=nullptr;
static int s_external_mode=0;

static std::atomic<bool> s_update_hid;
static std::atomic<bool> s_stop_running;
static std::atomic<bool> s_is_running;
static std::mutex s_running_mutex;
static std::condition_variable s_running_cv;
constexpr jsize RunningSettingsCount = 20;
using RunningSettings = std::array<jint, RunningSettingsCount>;
static std::optional<RunningSettings> s_pending_settings;

enum class StateOperation : jint { List = 0, Save = 1, Load = 2 };
struct StateRequest {
    jint id;
    StateOperation operation;
    u32 slot;
};
// The settings lock also serializes requests against the lifetime of the game.
static std::optional<StateRequest> s_state_request;
static bool s_state_session = false;
static std::mutex s_present_mutex;

static void CompleteStateRequest(const StateRequest& request, const std::string& error,
                                 const std::array<jlong, Core::SaveStateSlotCount>* slots = nullptr) {
    JNIEnv* env = JniHelper::GetEnvForThread();
    jlongArray times = nullptr;
    if (slots) {
        times = env->NewLongArray(Core::SaveStateSlotCount);
        if (!times)
            return;
        env->SetLongArrayRegion(times, 0, Core::SaveStateSlotCount, slots->data());
    }
    JniHelper::CallStaticMethod<void>("org/cara/emu/NativeLibrary", "onSaveStateResult",
                                    request.id, static_cast<jint>(request.operation), request.slot,
                                    error, times);
    if (times)
        env->DeleteLocalRef(times);
}

static Cara::PlayMode ReadPlayMode() {
    return Config::Get(Config::ACCURACY_MODE) ? Cara::PlayMode::Accuracy : Cara::PlayMode::Performance;
}

#ifdef CARA_ANDROID_GLES_ATLAS
static bool DefaultAtlasPersistentUniforms() {
    const auto property = [](const char* key) {
        char value[PROP_VALUE_MAX]{};
        __system_property_get(key, value);
        return std::string(value);
    };
    const auto gl_string = [](GLenum key) {
        const auto* value = glGetString(key);
        return value ? std::string(reinterpret_cast<const char*>(value)) : std::string{};
    };
    if (eglGetCurrentContext() == EGL_NO_CONTEXT)
        return false;
    const Config::ConfigInfo<bool> ordered_worker{{"Debug", "ordered_gles_worker"}, false};
    const auto model = property("ro.product.model");
    const auto product = property("ro.product.name");
    const auto device = property("ro.product.device");
    const auto vendor = gl_string(GL_VENDOR);
    const auto renderer = gl_string(GL_RENDERER);
    const bool buffer_storage =
        GLAD_GL_EXT_buffer_storage && glBufferStorageEXT && glMapBufferRange && glFenceSync &&
        glClientWaitSync && glDeleteSync;
    const bool performance = ReadPlayMode() == Cara::PlayMode::Performance;
    const bool worker = Config::Get(ordered_worker);
    const bool automatic = Cara::AndroidAtlas::DefaultPersistentUniforms(
        performance, worker, model, product, device, vendor, renderer, buffer_storage);
    __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                        "atlas_ubo_default_probe model=%s product=%s device=%s vendor=%s renderer=%s "
                        "buffer_storage=%d performance=%d worker=%d automatic=%d",
                        model.c_str(), product.c_str(), device.c_str(), vendor.c_str(),
                        renderer.c_str(), buffer_storage, performance, worker, automatic);
    return automatic;
}
#endif

static Cara::PlayPolicy ReadPlayPolicy() {
    return Cara::MakePlayPolicy(ReadPlayMode(), Config::Get(Config::FRAME_LIMIT),
                                false, -1, Config::Get(Config::FIXED_GUEST_CLOCK),
                                Config::Get(Config::GUEST_CLOCK_PERCENT),
                                Config::Get(Config::USE_FRAME_LIMIT));
}

static std::unique_ptr<EGLAndroid> s_render_window;
static std::shared_ptr<AndroidKeyboard> s_keyboard;

struct GameInfo {
    u64 id;
    u64 timestamp;
    std::string strid;
    std::string name;
    std::vector<u16> icon;
    std::vector<Loader::SMDH::GameRegion> regions;
    bool executable;
};
static std::map<std::string, GameInfo> s_app_dict;

static void ApplyRunningSettings(const RunningSettings& settings) {
    int i = 0;

    // FMV Hack
    Settings::SetFMVHack(settings[i++] > 0);

    // Skip Slow Draw
    Settings::values.skip_slow_draw = settings[i++] > 0;
    Config::Set(Config::SKIP_SLOW_DRAW, Settings::values.skip_slow_draw);

    // Skip CPU Write
    Settings::values.skip_cpu_write = settings[i++] > 0;
    Config::Set(Config::SKIP_CPU_WRITE, Settings::values.skip_cpu_write);

    // Skip Texture Copy
    Settings::values.skip_texture_copy = settings[i++] > 0;
    Config::Set(Config::SKIP_TEXTURE_COPY, Settings::values.skip_texture_copy);

    // Use Linear Filter
    Settings::values.force_texture_filter = std::clamp(settings[i++], 0, 2);
    Config::Set(Config::FORCE_TEXTURE_FILTER, Settings::values.force_texture_filter);

    // Use HW GS
    Settings::values.hw_gs_mode = static_cast<u8>(std::clamp(settings[i++], 0, 2));
    Config::Set(Config::HW_GS_MODE, Settings::values.hw_gs_mode);

    // Shadow Rendering
    Settings::values.shadow_rendering = settings[i++] > 0;
    Config::Set(Config::SHADOW_RENDERING, Settings::values.shadow_rendering);

    // Async Shader Compile
    Settings::values.async_shader_compile = settings[i++] > 0;
    Config::Set(Config::ASYNC_SHADER_COMPILE, Settings::values.async_shader_compile);

    // Scale Factor
    Settings::values.resolution_factor = std::clamp(settings[i++], 0, 3) + 1;
    Config::Set(Config::RESOLUTION_FACTOR, Settings::values.resolution_factor);

    // Change Layout
    Settings::values.layout_option = static_cast<Settings::LayoutOption>(settings[i++]);
    if (NativeLibrary::IsPortrait()) {
        Config::Set(Config::LAYOUT_OPTION, Settings::values.layout_option);
    } else {
        Config::Set(Config::LANDSCAPE_LAYOUT_OPTION, Settings::values.layout_option);
    }

    // Accurate Mul
    Settings::values.shaders_accurate_mul = static_cast<Settings::AccurateMul>(settings[i++]);
    Config::Set(Config::SHADERS_ACCURATE_MUL, Settings::values.shaders_accurate_mul);

    // Custom Layout
    Settings::values.custom_layout = settings[i++] > 0;
    if (NativeLibrary::IsPortrait())
        Config::Set(Config::PORTRAIT_CUSTOM_LAYOUT, Settings::values.custom_layout);
    else
        Config::Set(Config::LANDSCAPE_CUSTOM_LAYOUT, Settings::values.custom_layout);

    // Frame Limit
    Config::Set(Config::FRAME_LIMIT, std::clamp(settings[i++], 50, 200));
    Config::Set(Config::ACCURACY_MODE, settings[i++] != 0);
    Settings::values.gles_async_programmable_shaders = ReadPlayMode() == Cara::PlayMode::Performance;
    Config::Set(Config::USE_FRAME_LIMIT, settings[i++] != 0);
    Config::Set(Config::ADAPTIVE_FRAME_SKIP, settings[i++] != 0);
    Config::Set(Config::FIXED_GUEST_CLOCK, settings[i++] != 0);
    Config::Set(Config::GUEST_CLOCK_PERCENT, static_cast<u16>(std::clamp(settings[i++], 25, 200)));

    const bool show_fps = settings[i++] != 0;
    Config::Set(Config::SHOW_FPS, show_fps);
    OSD::SetShowFPS(show_fps);

    const int output_scale_index = std::clamp(settings[i++], 0, 2);
    Settings::values.lossless_output_scale = static_cast<u8>(output_scale_index * 2);
    Config::Set(Config::LOSSLESS_OUTPUT_SCALE, Settings::values.lossless_output_scale);
    VideoCore::SettingUpdate();

}

void BootGame(const std::string& path) {
    NativeLibrary::UpdateProgress("BootGame", 0, 1);

    bool window_ready;
    {
        std::lock_guard lock{s_present_mutex};
        s_render_window = std::make_unique<EGLAndroid>(Settings::values.use_present_thread);
        window_ready = s_render_window->Initialize(s_surface);
        if(window_ready && s_external_surface && s_external_mode)
            s_render_window->UpdateExternalDisplay(s_external_surface,s_external_mode);
        if (!window_ready)
            s_render_window.reset();
    }
    if (!window_ready) {
        LOG_ERROR(Frontend, "Could not initialize Android OpenGL ES");
        NativeLibrary::ShowMessageDialog(0, "Could not initialize OpenGL ES on this device.");
        return;
    }

    // Isolate shared renderer and command-processor optimizations on device.
    const auto select_probe = [](const char* key, const char* variable) {
        const Config::ConfigInfo<bool> option{{"Debug", key}, false};
        setenv(variable, Config::Get(option) ? "1" : "0", 1);
    };
    select_probe("pica_shader_stream_batch", "CARA_PICA_SHADER_STREAM_BATCH");
    select_probe("pica_completion_policy_reference", "CARA_PICA_COMPLETION_POLICY_REFERENCE");
    select_probe("lut_effective_change", "CARA_LUT_EFFECTIVE_CHANGE");
    select_probe("packed_staging_reuse", "CARA_PACKED_STAGING_REUSE");
    select_probe("mailbox_fence_packet", "CARA_MAILBOX_FENCE_PACKET");
    select_probe("mailbox_async_publish", "CARA_MAILBOX_ASYNC_PUBLISH");
    select_probe("lighting_lut_snapshots", "CARA_LIGHTING_LUT_SNAPSHOTS");
    select_probe("lighting_lut_generations", "CARA_LIGHTING_LUT_GENERATIONS");
    select_probe("lighting_lut_residency", "CARA_LIGHTING_LUT_RESIDENCY");
    select_probe("lighting_lut_pbo", "CARA_LIGHTING_LUT_PBO");
    select_probe("shared_vertex_upload", "CARA_SHARED_VERTEX_UPLOAD");
    select_probe("adreno_replace_vertex_images", "CARA_ADRENO_REPLACE_VERTEX_IMAGES");
    select_probe("trace_gles_gpu_timing", "CARA_TRACE_GLES_GPU_TIMING");
    select_probe("trace_gles_gpu_timestamps", "CARA_TRACE_GLES_GPU_TIMESTAMPS");
    select_probe("trace_gles_gpu_commands", "CARA_TRACE_GLES_GPU_COMMANDS");
    select_probe("trace_gles_gpu_lists", "CARA_TRACE_GLES_GPU_LISTS");
    select_probe("trace_gles_swap_timing", "CARA_TRACE_GLES_SWAP_TIMING");
    select_probe("remap_origin_profile", "CARA_REMAP_ORIGIN_PROFILE");
    select_probe("remap_layout_trace", "CARA_REMAP_LAYOUT_TRACE");
    select_probe("surface_stable_subrect_ties", "CARA_SURFACE_STABLE_SUBRECT_TIES");
    select_probe("remap_texel_pair", "CARA_REMAP_TEXEL_PAIR");
    select_probe("checked_remap_packet", "CARA_CHECKED_REMAP_PACKET");
    select_probe("texture_lookup_reuse", "CARA_TEXTURE_LOOKUP_REUSE");
    select_probe("texture_lookup_verify", "CARA_TEXTURE_LOOKUP_VERIFY");
    select_probe("texture_exact_prefilter", "CARA_TEXTURE_EXACT_PREFILTER");
    select_probe("surface_subrect_prefilter", "CARA_SURFACE_SUBRECT_PREFILTER");
    select_probe("trace_gles_debug", "CARA_GLES_DEBUG");
    select_probe("state_apply_cpu_profile", "CARA_STATE_APPLY_CPU_PROFILE");
    select_probe("color_fill_framebuffer", "CARA_GLES_COLOR_FILL_FRAMEBUFFER");
    select_probe("depth_only_framebuffer", "CARA_GLES_DEPTH_ONLY_FRAMEBUFFER");
    select_probe("retain_readonly_color", "CARA_GLES_RETAIN_READONLY_COLOR");
    select_probe("retain_color_no_images", "CARA_GLES_RETAIN_COLOR_NO_IMAGES");
    select_probe("noop_color_dce", "CARA_GLES_NOOP_COLOR_DCE");
    select_probe("trace_framebuffer_transitions", "CARA_GLES_ATTACHMENT_TRACE");
    select_probe("trace_gles_boundary_waits", "CARA_TRACE_GLES_BOUNDARY_WAITS");
    select_probe("idle_window_poll", "CARA_GLES_IDLE_WINDOW_POLL");
    select_probe("gles_copy_image_rgb8", "CARA_GLES_COPY_IMAGE_RGB8");
    select_probe("atlas_separable_programs", "CARA_MALI_SEPARABLE_PROGRAMS");
    select_probe("adreno_separable_programs", "CARA_ADRENO_SEPARABLE_PROGRAMS");
    select_probe("atlas_prune_unused_quaternion", "CARA_GLES_PRUNE_UNUSED_QUATERNION");
#ifdef CARA_ANDROID_GLES_ATLAS
    char uq_model[PROP_VALUE_MAX]{}, uq_product[PROP_VALUE_MAX]{};
    __system_property_get("ro.product.model", uq_model);
    __system_property_get("ro.product.name", uq_product);
    const Config::ConfigInfo<bool> unused_quaternion{{"Debug", "android_unused_quaternion_v1"},
        OpenGL::UnusedQuaternion::RequestedByDefault(uq_model)};
    setenv("CARA_ANDROID_UNUSED_QUATERNION_V1", OpenGL::UnusedQuaternion::ResolveRequest(
        ReadPlayMode() == Cara::PlayMode::Performance, Config::Get(unused_quaternion)) ? "1" : "0", 1);
    setenv("CARA_UNUSED_QUATERNION_DEVICE_MODEL", uq_model, 1);
    setenv("CARA_UNUSED_QUATERNION_DEVICE_PRODUCT", uq_product, 1);
    const Config::ConfigInfo<std::string> diagnostic_lcd_frames{{"Debug", "diagnostic_lcd_frames"}, ""};
    const auto lcd_frames = Config::Get(diagnostic_lcd_frames);
    const auto lcd_directory = FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "proof-captures";
    if (!lcd_frames.empty() && !FileUtil::CreateFullPath(lcd_directory + "/"))
        throw std::runtime_error("Unable to create explicit diagnostic LCD capture directory");
    setenv("CARA_DIAGNOSTIC_LCD_FRAMES", lcd_frames.c_str(), 1);
    setenv("CARA_DIAGNOSTIC_LCD_DIRECTORY", lcd_frames.empty() ? "" : lcd_directory.c_str(), 1);

#endif

    select_probe("atlas_quaternion_slice", "CARA_GPU_QUATERNION_SLICE");
    Settings::values.gles_async_programmable_shaders = ReadPlayMode() == Cara::PlayMode::Performance;
    select_probe("atlas_extended_program_cache", "CARA_MALI_EXTENDED_PROGRAM_CACHE");
    const Config::ConfigInfo<bool> render_phase_trace{{"Debug", "trace_render_phases"}, false};
    const bool trace_render_phases = Config::Get(render_phase_trace);
    const char* render_phase_value = trace_render_phases ? "1" : "0";
    setenv("CARA_RENDER_BOOKKEEPING_PROFILE", render_phase_value, 1);
    setenv("CARA_TEXTURE_ACQUISITION_PROFILE", render_phase_value, 1);
    setenv("CARA_PHASE_CPU_TIMING", render_phase_value, 1);
    // This residency path was tested on Mali with both GLES backends.
    const Config::ConfigInfo<bool> surface_remap{{"Debug", "gpu_surface_remap"}, true};
    setenv("CARA_GPU_SURFACE_REMAP", Config::Get(surface_remap) ? "1" : "0", 1);
#ifdef CARA_ANDROID_GLES_ATLAS
    const Config::ConfigInfo<bool> native_luts{{"Debug", "native_lut_buffers"}, false};
    setenv("CARA_ANDROID_NATIVE_LUTS", Config::Get(native_luts) ? "1" : "0", 1);
    // EGL sets the shipping geometry reuse defaults. Separate debug overrides
    // let a matched trace isolate each shared atlas path.
    const Config::ConfigInfo<bool> resident_uploads{{"Debug", "resident_vertex_uploads"}, true};
    const Config::ConfigInfo<bool> prepared_indices{{"Debug", "prepared_vertex_indices"}, true};
    const Config::ConfigInfo<bool> index_identity{{"Debug", "vertex_index_identity_reuse"}, false};
    const Config::ConfigInfo<bool> clear_padding_only{{"Debug", "packed_vertex_padding_only"}, false};
    const Config::ConfigInfo<bool> indexed_draws{{"Debug", "atlas_indexed_draws"}, false};
    const Config::ConfigInfo<bool> async_indexed{{"Debug", "atlas_async_indexed_shaders"}, true};
    const Config::ConfigInfo<bool> native_elements{{"Debug", "atlas_native_elements"}, false};
    const Config::ConfigInfo<bool> retain_bindings{{"Debug", "atlas_retain_vertex_bindings"}, false};
    const Config::ConfigInfo<bool> retain_pica_textures{{"Debug", "atlas_retain_pica_textures"}, false};
    setenv("CARA_GLES_RETAIN_PICA_TEXTURES", Config::Get(retain_pica_textures) ? "1" : "0", 1);
    const Config::ConfigInfo<bool> runtime_tev{{"Debug", "atlas_runtime_tev"}, false};
    const Config::ConfigInfo<bool> reuse_vs_uniforms{{"Debug", "atlas_reuse_vs_uniforms"}, false};
    const Config::ConfigInfo<bool> defer_unused_luts{{"Debug", "atlas_defer_unused_luts"}, false};
    const Config::ConfigLocation persistent_uniforms_key{"Debug", "atlas_persistent_uniforms"};
    // An explicit false remains an opt-out on the tested device. The existing
    // renderer independently gates allocation, mapping and fenced page reuse.
    const bool persistent_uniforms_present = Config::GetLayer().Exists(persistent_uniforms_key);
    const bool validated_hardware = DefaultAtlasPersistentUniforms();
    const bool persistent_uniforms_auto = !persistent_uniforms_present && validated_hardware;
    const bool persistent_uniforms = Cara::AndroidAtlas::ResolvePersistentUniformsPreference(
        Config::GetLayer().Get<bool>(persistent_uniforms_key), persistent_uniforms_present, persistent_uniforms_auto);
    // Only the measured direct RG Slide path opts in automatically. Keep each
    // explicit override; downstream automatic defaults require the tested
    // predecessor policy, rather than extending results to an untested mixture.
    const Config::ConfigLocation layout_key{"Debug", "packed_layout_uniform_reuse"};
    const Config::ConfigLocation state_key{"Debug", "atlas_reuse_raster_state"};
    const Config::ConfigLocation fetch_key{"Debug", "gpu_packed_fetch_reuse"};
    const auto reuse = Cara::AndroidAtlas::ResolveValidatedReuse(
        validated_hardware, persistent_uniforms,
        Config::GetLayer().Get<bool>(layout_key), Config::GetLayer().Exists(layout_key),
        Config::GetLayer().Get<bool>(state_key), Config::GetLayer().Exists(state_key),
        Config::GetLayer().Get<bool>(fetch_key), Config::GetLayer().Exists(fetch_key));
    const bool reuse_layout = reuse.layout;
    const bool reuse_raster_state = reuse.state;
    const bool packed_fetch_reuse = reuse.packed_fetch;
    setenv("CARA_GPU_PACKED_FETCH_REUSE", packed_fetch_reuse ? "1" : "0", 1);
    __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
        "atlas_validated_reuse hardware=%d ubo=%d layout=%d state=%d packed_fetch=%d",
        validated_hardware, persistent_uniforms, reuse_layout, reuse_raster_state, packed_fetch_reuse);
    const Config::ConfigInfo<bool> draw_fbos{{"Debug", "atlas_draw_framebuffer_cache"}, false};
    const Config::ConfigInfo<bool> lit_lists{{"Debug", "atlas_lit_indexed_lists"}, false};
    const Config::ConfigInfo<bool> async_stage_reuse{{"Debug", "atlas_async_stage_reuse"}, false};
    const Config::ConfigInfo<bool> backlog_trace{{"Debug", "trace_ordered_gles_backlog"}, false};
    setenv("CARA_TRACE_GLES_BACKLOG", Config::Get(backlog_trace) ? "1" : "0", 1);
    const Config::ConfigInfo<bool> batch_trace{{"Debug", "trace_draw_batches"}, false};
    setenv("CARA_TRACE_DRAW_BATCHES", Config::Get(batch_trace) ? "1" : "0", 1);
    const Config::ConfigInfo<bool> repeat_instances{{"Debug", "probe_repeat_instances"}, false};
    setenv("CARA_REPEAT_INSTANCES", Config::Get(repeat_instances) ? "1" : "0", 1);
    const bool retain_uploads = Config::Get(resident_uploads);
    setenv("CARA_VERTEX_UPLOAD_REUSE", retain_uploads ? "1" : "0", 1);
    setenv("CARA_VERTEX_UPLOAD_ORDER_REUSE", retain_uploads ? "1" : "0", 1);
    setenv("CARA_VERTEX_INDEX_CACHE", Config::Get(prepared_indices) ? "1" : "0", 1);
    setenv("CARA_VERTEX_INDEX_IDENTITY_REUSE", Config::Get(index_identity) ? "1" : "0", 1);
    setenv("CARA_PACKED_PADDING_ONLY_ZERO", Config::Get(clear_padding_only) ? "1" : "0", 1);
    const char* indexed_draws_value = Config::Get(indexed_draws) ? "1" : "0";
    setenv("CARA_GPU_VERTEX_REUSE", indexed_draws_value, 1);
    setenv("CARA_GPU_LIT_PAIR_REUSE", indexed_draws_value, 1);
    setenv("CARA_GPU_NATIVE_ELEMENTS",
           Config::Get(indexed_draws) && Config::Get(native_elements) ? "1" : "0", 1);
    setenv("CARA_GPU_RETAIN_INPUT_BINDINGS", Config::Get(retain_bindings) ? "1" : "0", 1);
    setenv("CARA_GLES_RUNTIME_TEV", Config::Get(runtime_tev) ? "1" : "0", 1);
    setenv("CARA_VS_UNIFORM_REUSE", Config::Get(reuse_vs_uniforms) ? "1" : "0", 1);
    setenv("CARA_GL_STATE_REUSE", reuse_raster_state ? "1" : "0", 1);
    setenv("CARA_GLES_DEFER_UNUSED_LUTS", Config::Get(defer_unused_luts) ? "1" : "0", 1);
    setenv("CARA_GLES_PERSISTENT_UNIFORMS", persistent_uniforms ? "1" : "0", 1);
    __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                        "atlas_persistent_uniforms requested=%d automatic=%d configured=%d",
                        persistent_uniforms, persistent_uniforms_auto, persistent_uniforms_present);
    setenv("CARA_GLES_DRAW_FRAMEBUFFER_CACHE", Config::Get(draw_fbos) ? "1" : "0", 1);
    setenv("CARA_GPU_LIT_LISTS", Config::Get(lit_lists) ? "1" : "0", 1);
    setenv("CARA_ANDROID_SHADER_STAGE_REUSE", Config::Get(async_stage_reuse) ? "1" : "0", 1);
    setenv("CARA_ANDROID_ASYNC_INDEXED_SHADERS",
           Config::Get(indexed_draws) && Config::Get(async_indexed) ? "1" : "0", 1);
    setenv("CARA_PACKED_LAYOUT_UNIFORM_REUSE", reuse_layout ? "1" : "0", 1);
    LOG_INFO(Frontend, "Android GLES atlas active, packed fetch reuse={}",
             packed_fetch_reuse);
#endif
    LOG_INFO(Frontend, "Android CPU engine: {}",
             Settings::values.use_cpu_jit ? "Dynarmic" : "FastInterp");
    const Config::ConfigInfo<bool> shader_census{{"Debug", "trace_gl_shader_census"}, false};
    setenv("CARA_GL_SHADER_CENSUS", Config::Get(shader_census) ? "1" : "0", 1);
    const Config::ConfigInfo<bool> frames_only_key{{"Debug", "profile_frames_only"}, false};
    const bool frames_only = Config::Get(frames_only_key);
    const Config::ConfigInfo<bool> counts_only_key{{"Debug", "profile_work_counts_only"}, false};
    const bool counts_only = Config::Get(counts_only_key);
    // Diagnostic env policies are immutable function statics in the renderer.
    // A counts-only replay therefore requires a fresh process, as the private
    // matched harness already does. Never reuse a previously cached policy.
    static std::atomic<bool> boot_policy_seen{false};
    const bool first_boot_policy = !boot_policy_seen.exchange(true, std::memory_order_relaxed);
#ifdef CARA_ANDROID_GLES_ATLAS
    const Config::ConfigInfo<bool> owner_chain_key{{"Debug","trace_gles_owner_chain"},false};
    const bool owner_chain_wanted=Config::Get(owner_chain_key);
    const Config::ConfigInfo<bool> transfer_cost_key{{"Debug","trace_gles_transfer_cost"},false};
    const bool transfer_cost_wanted=Config::Get(transfer_cost_key);
    const Config::ConfigInfo<bool> large_draw_key{{"Debug","trace_gles_large_lit_draws"},false};
    const bool large_draw_wanted=Config::Get(large_draw_key);
    const Config::ConfigInfo<bool> real_vertex_key{{"Debug","capture_gles_real_vertices"},false};
    const bool real_vertex_wanted=Config::Get(real_vertex_key);
    if(real_vertex_wanted && !large_draw_wanted)throw std::runtime_error("Real vertex capture requires large lit owner profile");
    if(large_draw_wanted && (!owner_chain_wanted || transfer_cost_wanted))throw std::runtime_error("Large lit profile requires owner-chain without transfer costs");
    if(transfer_cost_wanted && !owner_chain_wanted)throw std::runtime_error("Transfer costs require owner-chain");
    if(owner_chain_wanted) {
        const Config::ConfigInfo<bool> ordered{{"Debug","ordered_gles_worker"},false};
        const Config::ConfigInfo<bool> layouts{{"Debug","remap_layout_trace"},false};
        const Config::ConfigInfo<bool> origins{{"Debug","remap_origin_profile"},false};
        const Config::ConfigInfo<u32> slot{{"Debug","profile_replay_slot"},0};
        if(!first_boot_policy || frames_only || counts_only || Config::Get(ordered) ||
           !trace_render_phases || !Config::Get(layouts) || !Config::Get(origins) || Config::Get(slot)!=1)
            throw std::runtime_error("Owner-chain requires fresh direct Fine replay slot1 with layout/origin metadata");
    }
    bool owner_chain_finished=false;
    const auto finish_owner_chain=[&](bool normal) {
        if(!owner_chain_wanted || owner_chain_finished)return;
        owner_chain_finished=true;
        OpenGL::RealVertexCapture::Seal(getpid(),gettid(),normal);
        const bool sealed=OpenGL::OwnerChainTrace::Seal(getpid(),gettid(),normal);
        bool exported=false;
        try {
            const auto path=FileUtil::GetUserPath(FileUtil::UserPath::LogDir)+"gles-owner-chain.jsonl";
            exported=OpenGL::OwnerChainTrace::Export(path.c_str(),getpid(),gettid());
            if(real_vertex_wanted) {
                const auto payload_path=FileUtil::GetUserPath(FileUtil::UserPath::LogDir)+"gles-real-vertices.bin";
                const bool payload_exported=OpenGL::RealVertexCapture::Export(payload_path.c_str(),getpid(),gettid());
                __android_log_print(payload_exported?ANDROID_LOG_INFO:ANDROID_LOG_ERROR,"CaraPerf",
                    "real_vertex_export enabled=1 ok=%d pid=%d tid=%d",int(payload_exported),int(getpid()),int(gettid()));
            }
        } catch(...) { /* Diagnostic output failure must not alter guest teardown. */ }
        __android_log_print(sealed && exported?ANDROID_LOG_INFO:ANDROID_LOG_ERROR,"CaraPerf",
            "owner_chain_export sealed=%d ok=%d pid=%d tid=%d",int(sealed),int(exported),int(getpid()),int(gettid()));
    };
    // Every unwind after arming publishes incomplete POD before teardown; never
    // inspect a shader/cache/Surface from an exporter or a dead owner thread.
    SCOPE_EXIT({finish_owner_chain(false);});
#endif

    if (counts_only) {
        if (!first_boot_policy)
            throw std::runtime_error("Counts-only requires a fresh emulator process");
        const Config::ConfigInfo<bool> ordered{{"Debug", "ordered_gles_worker"}, false};
        if (!frames_only || trace_render_phases || Config::Get(ordered))
            throw std::runtime_error("Counts-only requires frames-only/direct GLES with phase tracing off");
        // Other diagnostics own independent clocks (some force GPU completion).
        // Reject combinations rather than silently changing their behavior.
        for (const char* key : {
            "CARA_GLES_ATTACHMENT_TRACE", "CARA_DRAW_COST_PROFILE", "CARA_GL_SHADER_CENSUS",
            "CARA_STATE_APPLY_CPU_PROFILE", "CARA_TRACE_GLES_BOUNDARY_WAITS",
            "CARA_TEXTURE_COPY_TRACE",
            "CARA_TRACE_GLES_GPU_TIMING", "CARA_TRACE_GLES_GPU_TIMESTAMPS",
            "CARA_TRACE_GLES_GPU_COMMANDS", "CARA_TRACE_GLES_GPU_LISTS",
            "CARA_TRACE_GLES_SWAP_TIMING", "CARA_READBACK_WAIT_TRACE",
            "CARA_SURFACE_FLUSH_TRACE", "CARA_SURFACE_UPLOAD_TRACE",
            "CARA_SURFACE_VALIDATION_COPY_TRACE", "CARA_PICA_COMMAND_PROFILE",
            "CARA_LUT_EFFECTIVE_CHANGE_PROFILE", "CARA_PICA_POST_IRQ_PROFILE"}) {
            const char* value = std::getenv(key);
            if (value && std::strcmp(value, "1") == 0)
                throw std::runtime_error(std::string("Counts-only conflicts with ")+key);
        }
        for (const char* key : {"CARA_VERTEX_FALLBACK_TRACE", "CARA_VERTEX_REUSE_TRACE"})
            if (std::getenv(key)) throw std::runtime_error(std::string("Counts-only conflicts with ")+key);
        const Config::ConfigInfo<bool> trace_wall{{"Debug", "trace_renderer_timing"}, false};
        const Config::ConfigInfo<bool> trace_cpu_counts{{"Debug", "trace_cpu_categories"}, false};
        const Config::ConfigInfo<bool> copy_census{{"Debug", "gles_copy_image_census"}, false};
        if (Config::Get(trace_wall) || Config::Get(trace_cpu_counts) || Config::Get(copy_census))
            throw std::runtime_error("Counts-only cannot be combined with renderer/category timing");
        // This gate preserves integer bookkeeping, not its timing clocks.
        setenv("CARA_RENDER_BOOKKEEPING_PROFILE", "1", 1);
        setenv("CARA_TEXTURE_ACQUISITION_PROFILE", "1", 1);
        setenv("CARA_PHASE_CPU_TIMING", "0", 1);
    }
    const char* attachment_trace = std::getenv("CARA_GLES_ATTACHMENT_TRACE");
    if (frames_only && attachment_trace && std::strcmp(attachment_trace, "1") == 0)
        throw std::runtime_error("Framebuffer attribution cannot run during quiet timing");
    if (frames_only) setenv("CARA_STATE_APPLY_CPU_PROFILE", "0", 1);
    const Config::ConfigInfo<bool> trace_timing{{"Debug", "trace_renderer_timing"}, false};
    const Config::ConfigInfo<bool> trace_cpu{{"Debug", "trace_cpu_categories"}, false};
    setenv("CARA_CPU_CATEGORY_TIMING", !frames_only && Config::Get(trace_cpu) ? "1" : "0", 1);
    auto& phases = Common::FrameTiming::counters;
    phases = {};
    phases.enabled = counts_only || (!frames_only && Config::Get(trace_timing));
    phases.clocked = !counts_only;
    const bool cpu_categories = phases.enabled && phases.clocked && Common::CPUCategoryTiming::DiagnosticEnabled();
    if (OpenGL::StateApplyCPU::Enabled() && (!cpu_categories || !trace_render_phases))
        throw std::runtime_error("StateApply CPU diagnostic requires both phase and category counters");
    OpenGL::StateApplyCPU::BeginSession();

    const auto gpu_policy = Cara::GetGPUCompletionPolicy(ReadPlayMode() == Cara::PlayMode::Performance);
    Cara::gpu_completion_policy = gpu_policy;
    if (phases.enabled) {
#ifdef CARA_ANDROID_GLES_ATLAS
        constexpr const char* renderer = "atlas";
#else
        constexpr const char* renderer = "gles32";
#endif
        const auto mode = ReadPlayMode() == Cara::PlayMode::Accuracy ? "accuracy" : "performance";
        __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                            "session mode=%s cpu=%s renderer=%s native_luts=%d resolution=%d "
                            "p3d=%d ppf=%d soft_knee=%d",
                            mode, Settings::values.use_cpu_jit ? "Dynarmic" : "FastInterp",
                            renderer, OpenGL::UseNativeLUTBuffers(),
                            Settings::values.resolution_factor, gpu_policy.render,
                            gpu_policy.transfer, gpu_policy.soften_render);
    }

    Core::System& system{Core::System::GetInstance()};

    // system config
    // std::shared_ptr<Service::CFG::Module> cfg = Service::CFG::GetModule(system);
    // cfg->SetSystemLanguage(Service::CFG::SystemLanguage::LANGUAGE_EN);
    // cfg->SetSoundOutputMode(Service::CFG::SoundOutputMode::SOUND_SURROUND);
    // cfg->SetCountryCode(49); // USA
    // cfg->UpdateConfigNANDSavegame();

#ifdef CARA_GL_CONTEXT_DISPATCH
    const Config::ConfigInfo<bool> ordered_worker{{"Debug", "ordered_gles_worker"}, false};
    if (Config::Get(ordered_worker)) {
        setenv("CARA_GL_QUEUE_NATIVE_MAP_UPLOAD", "1", 1);
        if (const char* debug = std::getenv("CARA_GLES_DEBUG"); debug && std::strcmp(debug, "1") == 0) {
            __android_log_print(ANDROID_LOG_WARN, "CaraPerf", "ordered_gles disabled while debug callback is active");
        } else {
            const bool active = s_render_window->StartSubmissionWorker();
            __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                "ordered_gles active=%d swap_owner=%s", active,
                                Settings::values.use_present_thread ? "mailbox" : "render-worker");
            if (!active && !s_render_window->HasCoreContext()) {
                NativeLibrary::ShowMessageDialog(0, "The OpenGL ES context was lost during startup.");
                std::lock_guard lock{s_present_mutex};
                s_render_window.reset();
                return;
            }
        }
    }
#endif
    Core::System::ResultStatus result = system.Load(*s_render_window, path);
    if (result != Core::System::ResultStatus::Success) {
        switch (result) {
        case Core::System::ResultStatus::ErrorGetLoader:
            LOG_CRITICAL(Frontend, "Failed to obtain loader for {}!", path);
            NativeLibrary::ShowMessageDialog(
                0, "Invalid ROM Format, Your ROM format is not supported.");
            break;

        case Core::System::ResultStatus::ErrorSystemMode:
            LOG_CRITICAL(Frontend, "Failed to load ROM!");
            NativeLibrary::ShowMessageDialog(0, "ROM Corrupted, Your ROM is corrupted.");
            break;

        case Core::System::ResultStatus::ErrorLoader_ErrorMissingSeed:
            NativeLibrary::ShowMessageDialog(0, "This game needs a matching title seed. Add its seed to Cara's system data, or use a complete decrypted dump.");
            break;
        case Core::System::ResultStatus::ErrorLoader_ErrorEncrypted:
            NativeLibrary::ShowMessageDialog(0, "Cara could not decrypt this game. A required key or title seed is missing, or the encrypted dump is invalid.");
            break;

        case Core::System::ResultStatus::ErrorLoader_ErrorInvalidFormat:
            NativeLibrary::ShowMessageDialog(
                0, "Invalid ROM Format, Your ROM format is not supported.");
            break;

        case Core::System::ResultStatus::ErrorVideoCore:
            LOG_CRITICAL(
                Frontend,
                "Video Core Error, Ensure that you have the latest graphics drivers for your GPU.");
            break;

        case Core::System::ResultStatus::ErrorVideoCore_ErrorGenericDrivers:
            LOG_CRITICAL(Frontend,
                         "Video Core Error, You are running default Windows drivers for your GPU.");
            break;

        case Core::System::ResultStatus::ErrorVideoCore_ErrorBelowGL33:
            LOG_CRITICAL(Frontend, "Video Core Error, Opengl below GL33");
            break;

        default:
            NativeLibrary::ShowMessageDialog(0,
                                             "Error while loading ROM! An unknown error occured.");
            break;
        }
        std::lock_guard lock{s_present_mutex};
        s_render_window.reset();
        return;
    }

    auto hid = system.ServiceManager()
                   .GetService<Service::HID::Module::Interface>("hid:USER")
                   ->GetModule();
    NativeLibrary::UpdateProgress("BootGame", 1, 1);

    s_update_hid = false;
    s_stop_running = false;
    {
        std::lock_guard lock{s_running_mutex};
        s_state_session = true;
    }
    s_is_running = true;
    system.perf_stats->SetBoundedFramePacing(true);
    Cara::AdaptiveClock adaptive_clock;

    // Private, explicit bounded replay. Uses the ordinary checked state loader.
    const Config::ConfigInfo<u32> replay_slot_key{{"Debug", "profile_replay_slot"}, 0};
    const Config::ConfigInfo<u32> replay_stop_key{{"Debug", "profile_replay_stop"}, 0};
    const u32 replay_slot = Config::Get(replay_slot_key);
    const u32 replay_stop = Config::Get(replay_stop_key);
    if ((replay_slot && replay_slot > Core::SaveStateSlotCount) || replay_stop > 12000 ||
        (replay_slot && replay_stop < 721))
        throw std::runtime_error("Invalid private profiling replay bounds");
    bool replay_loaded = false;
    u64 roi_cpu_start{}, roi_cpu_end{}, roi_wall_start{};
    bool roi_cpu_valid = true;
    bool roi_started = false;
    unsigned roi_clock_reads = 0;

    __android_log_print(ANDROID_LOG_INFO, "CaraPerf", "stable_subrect_ties enabled=%d",
                        int(OpenGL::StableSubrectTiesEnabled()));
    auto sampled_frame = VideoCore::GetCurrentFrame();
    bool discard_next_sample = true;
    struct TailCounters {
        u64 draws = 0, cpu_vertex_draws = 0, gpu_cpu_ns = 0, guest_cpu_ns = 0;
        double compile = 0, prepare = 0, submit = 0, lut = 0, wait = 0;
        double draw = 0, upload = 0, state = 0, attachment = 0;
        double mailbox = 0, lock = 0, cv = 0, compose = 0, fence = 0, flush = 0, publish = 0;
        u64 mailbox_calls = 0, cv_calls = 0, timeouts = 0, queued = 0, failures = 0;
    };
    const auto read_tail = [&] {
        const auto cpu = cpu_categories ? Common::CPUCategoryTiming::Snapshot()
                                        : Common::CPUCategoryTiming::Counters{};
        return TailCounters{phases.pica_draw_requests, phases.cpu_vertex_draws, cpu.cpu_ns[3],
                            cpu.cpu_ns[1], phases.shader_compile_seconds,
                            phases.vertex_prepare_seconds, phases.draw_submit_seconds,
                            phases.draw_lut_upload_seconds, phases.gpu_wait_seconds,
                            phases.draw_seconds, phases.vertex_upload_seconds, phases.state_apply_seconds,
                            phases.framebuffer_attachment_seconds, phases.mailbox_total_seconds,
                            phases.mailbox_lock_seconds, phases.mailbox_cv_seconds, phases.mailbox_compose_seconds,
                            phases.mailbox_fence_seconds, phases.mailbox_flush_seconds, phases.mailbox_publish_seconds,
                            phases.mailbox_calls, phases.mailbox_cv_calls, phases.mailbox_cv_timeouts,
                            phases.mailbox_wait_present_sum, phases.mailbox_clock_failures};
    };
    struct RefreshSample {
        u32 frame = 0;
        double elapsed = 0, work = 0;
        TailCounters before, after;
    };
    std::array<RefreshSample, 120> frame_times{};
    TailCounters previous_tail{};
    std::size_t frame_count = 0;
    u64 worst_frame = 0;
    double worst_time = 0;
    const auto reset_trace = [&] {
        frame_count = 0;
        worst_frame = 0;
        worst_time = 0;
        Common::FrameTiming::ResetWindowCounters(phases);
        OpenGL::StateApplyCPU::Reset();
        if (cpu_categories) Common::CPUCategoryTiming::Reset();
        previous_tail = {};
    };
    const auto apply_play_policy = [&] {
        const auto policy = ReadPlayPolicy();
        Settings::values.use_frame_limit = policy.limit_speed;
        Settings::values.frame_limit = policy.maximum_speed;
        s_render_window->SetAdaptiveFrameSkip(ReadPlayMode() == Cara::PlayMode::Performance &&
                                              Config::Get(Config::ADAPTIVE_FRAME_SKIP));
        if (adaptive_clock.Enabled() != policy.adaptive)
            adaptive_clock.SetEnabled(policy.adaptive);
        adaptive_clock.ResetSamples();
        system.perf_stats->ResetFramePacing();
        const auto guest_clock = policy.adaptive ? adaptive_clock.Percent() : policy.guest_clock;
        system.CoreTiming().UpdateClockSpeed(guest_clock);
        OSD::SetGuestClockPercent(guest_clock);
        sampled_frame = VideoCore::GetCurrentFrame();
        discard_next_sample = true;
        reset_trace();
    };
    const auto configure_copy_trace = [&] {
#ifdef CARA_ANDROID_GLES_ATLAS
        const Config::ConfigInfo<bool> flag{{"Debug", "gles_copy_image_census"}, false};
        const bool enabled=Config::Get(flag);
        Cara::TextureCopyTrace::Configure(enabled,FileUtil::GetUserPath(FileUtil::UserPath::LogDir)+"gles-copy-requests.json",241,4);
        OpenGL::ConfigureGlesCopyImageTrace(enabled);
#endif
    };
    configure_copy_trace();
    const auto rebind_after_load = [&] {
        hid = system.ServiceManager().GetService<Service::HID::Module::Interface>("hid:USER")
                  ->GetModule();
        system.perf_stats->SetBoundedFramePacing(true);
        apply_play_policy();
        configure_copy_trace();
        // The restored guest timestamp is the origin of the new sampling epoch.
        system.GetAndResetPerfStats();
        OSD::SetShowFPS(Config::Get(Config::SHOW_FPS));
#ifdef CARA_ANDROID_GLES_ATLAS
        if(owner_chain_wanted) {
            // Arm only after the restored epoch is rebound: a normal LoadState
            // resets frame counters and must not masquerade as backward trace order.
            if(!OpenGL::OwnerChainTrace::Configure(true,getpid(),gettid(),transfer_cost_wanted,large_draw_wanted))
                throw std::runtime_error("Owner-chain refuses rearm or invalid owner");
            OpenGL::RealVertexCapture::Configure(real_vertex_wanted,getpid(),gettid());
            __android_log_print(ANDROID_LOG_INFO,"CaraPerf","owner_chain_arm pid=%d tid=%d generation=1",int(getpid()),int(gettid()));
        }
#endif
    };
    apply_play_policy();
    while (!s_stop_running) {
        if (replay_slot && !replay_loaded && VideoCore::GetCurrentFrame() >= 1) {
            std::lock_guard lock{s_present_mutex};
            hid.reset();
            try {
                system.LoadState(replay_slot);
                rebind_after_load();
                replay_loaded = true;
                __android_log_print(ANDROID_LOG_INFO, "CaraReplay",
                    "load_ok slot=%u frame=%u engine=%s", replay_slot,
                    VideoCore::GetCurrentFrame(), Core::GetSaveStateBuildFingerprint());
            } catch (const std::exception& failure) {
                __android_log_print(ANDROID_LOG_ERROR, "CaraReplay", "load_failed %s", failure.what());
                s_stop_running = true;
                break;
            }
        }
        if (replay_stop && (!replay_slot || replay_loaded) &&
            VideoCore::GetCurrentFrame() >= replay_stop) {
            __android_log_print(ANDROID_LOG_INFO, "CaraReplay",
                "stop frame=%u loaded=%u", VideoCore::GetCurrentFrame(), unsigned(replay_loaded));
            s_stop_running = true;
            break;
        }
        std::optional<StateRequest> state_request;
        {
            std::lock_guard lock{s_running_mutex};
            if (s_pending_settings) {
                ApplyRunningSettings(*s_pending_settings);
                s_pending_settings.reset();
                apply_play_policy();
            }
            state_request = s_state_request;
        }
        if (s_stop_running)
            break;
        // Process states outside RunLoop, after all guest timing callbacks have returned.
        if (state_request) {
            std::array<jlong, Core::SaveStateSlotCount> slots{};
            std::string error;
            try {
                switch (state_request->operation) {
                case StateOperation::List:
                    for (const auto& state : Core::ListSaveStates(system.GetTitleID())) {
                        constexpr auto max_seconds = static_cast<u64>(
                            std::numeric_limits<jlong>::max() / 1000);
                        slots[state.slot - 1] =
                            state.status == Core::SaveStateInfo::ValidationStatus::OK
                                ? static_cast<jlong>(std::clamp(state.time, u64{1}, max_seconds))
                                : -1;
                    }
                    break;
                case StateOperation::Save:
                    system.SaveState(state_request->slot);
                    break;
                case StateOperation::Load: {
                    // State restore may destroy and recreate the renderer and HID service.
                    // Protect presentation for both the restore and any rollback.
                    std::lock_guard lock{s_present_mutex};
                    hid.reset();
                    try {
                        system.LoadState(state_request->slot);
                    } catch (...) {
                        if (system.IsPoweredOn())
                            rebind_after_load();
                        throw;
                    }
                    rebind_after_load();
                    break;
                }
                }
            } catch (const std::exception& failure) {
                error = failure.what();
            }
            if (state_request->operation == StateOperation::Save) {
                // Disk and compression time are not samples of guest execution cost.
                system.perf_stats->ResetFramePacing();
                adaptive_clock.ResetSamples();
                sampled_frame = VideoCore::GetCurrentFrame();
                discard_next_sample = true;
                reset_trace();
            }
            {
                std::lock_guard lock{s_running_mutex};
                s_state_request.reset();
            }
            CompleteStateRequest(*state_request, error,
                                 state_request->operation == StateOperation::List ? &slots : nullptr);
            if (!system.IsPoweredOn())
                break;
        }
        if (s_stop_running)
            break;
        if (s_is_running) {
            result = system.RunLoop();
            if (result == Core::System::ResultStatus::ShutdownRequested) {
                __android_log_print(ANDROID_LOG_INFO, "CaraReplay", "guest_shutdown frame=%u", VideoCore::GetCurrentFrame());
                // End emulation execution
                s_render_window->UpdateSurface(nullptr);
                break;
            } else if (result != Core::System::ResultStatus::Success) {
                __android_log_print(ANDROID_LOG_ERROR, "CaraReplay", "run_error status=%u frame=%u detail=%s", static_cast<unsigned>(result), VideoCore::GetCurrentFrame(), system.GetStatusDetails().c_str());
                s_stop_running = true;
                NativeLibrary::ShowMessageDialog(0, fmt::format("Error {}: {}",
                                                                static_cast<u32>(result),
                                                                system.GetStatusDetails()));
                break;
            }
            const auto frame = VideoCore::GetCurrentFrame();
            if (frame != sampled_frame) {

                if (frames_only && replay_loaded && (frame == 120 || frame == 720)) {
                    ++roi_clock_reads;
                    u64 ns{};
                    const bool ok = Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr, ns);
                    const auto wall = static_cast<u64>(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch()).count());
                    roi_cpu_valid = roi_cpu_valid && ok;
                    if (frame == 120) { roi_started = true; roi_cpu_start = ns; roi_wall_start = wall; }
                    else {
                        roi_cpu_end = ns;
                        roi_cpu_valid = roi_cpu_valid && roi_started && roi_clock_reads == 2 && roi_cpu_end >= roi_cpu_start && wall >= roi_wall_start;
                        __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                            "frame_only_roi begin=120 end=720 clock_ok=%u clock_reads=%u cpu_ns=%llu wall_ns=%llu",
                            unsigned(roi_cpu_valid), roi_clock_reads,
                            static_cast<unsigned long long>(roi_cpu_valid ? roi_cpu_end-roi_cpu_start : 0),
                            static_cast<unsigned long long>(wall-roi_wall_start));
                    }
                }
                const auto current_tail = trace_render_phases ? read_tail() : TailCounters{};
                const auto before_tail = std::exchange(previous_tail, current_tail);
                if (!discard_next_sample && frame == sampled_frame + 1 &&
                    (adaptive_clock.Enabled() || phases.enabled || frames_only)) {
                    using Seconds = std::chrono::duration<double>;
                    const auto timing = system.perf_stats->GetLastFrameTiming();
                    if (adaptive_clock.Enabled()) {
                        const auto previous = adaptive_clock.Percent();
                        const auto next = adaptive_clock.ObserveFrame(Seconds(timing.work).count(),
                                                                      Seconds(timing.elapsed).count());
                        if (next != previous) {
                            system.CoreTiming().UpdateClockSpeed(next);
                            OSD::SetGuestClockPercent(next);
                        }
                    }
                    if (phases.enabled || frames_only) {
                        const auto elapsed = Seconds(timing.elapsed).count() * 1000;
                        frame_times[frame_count++] = {frame, elapsed, Seconds(timing.work).count() * 1000,
                                                       before_tail, current_tail};
                        if (elapsed > worst_time) {
                            worst_time = elapsed;
                            worst_frame = frame;
                        }
                        if (frame_count == frame_times.size()) {
                            std::sort(frame_times.begin(), frame_times.end(),
                                      [](const auto& left, const auto& right) {
                                return std::tie(left.elapsed, left.frame) < std::tie(right.elapsed, right.frame);
                            });
                            OpenGL::StateApplyCPU::Report(frame);
                            const auto guest_clock = adaptive_clock.Enabled()
                                                         ? adaptive_clock.Percent()
                                                         : ReadPlayPolicy().guest_clock;
                            if (frames_only) {
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "frame_only end=%u clock=%u p50_ms=%.6f p99_ms=%.6f worst_ms=%.6f worst_frame=%u",
                                    frame, unsigned(guest_clock), frame_times[60].elapsed,
                                    frame_times[118].elapsed, worst_time, unsigned(worst_frame));
                                constexpr std::size_t chunk_size = 20;
                                bool valid = true;
                                for (std::size_t part = 0; part < frame_times.size()/chunk_size; ++part) {
                                    std::array<char, 640> samples{};
                                    std::size_t used = 0;
                                    for (std::size_t j = 0; j < chunk_size; ++j) {
                                        const auto& sample = frame_times[part*chunk_size+j];
                                        if (!std::isfinite(sample.elapsed) || sample.elapsed < 0 || sample.elapsed > 150000) { valid=false; break; }
                                        const auto ns = static_cast<unsigned long long>(std::llround(sample.elapsed*1e6));
                                        const int count = std::snprintf(samples.data()+used, samples.size()-used,
                                            "%s%u:%llu", used ? "," : "", sample.frame, ns);
                                        if (count < 0 || static_cast<std::size_t>(count) >= samples.size()-used) { valid=false; break; }
                                        used += static_cast<std::size_t>(count);
                                    }
                                    __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                        "frame_samples_v2 end=%u part=%u parts=6 count=20 valid=%u values=%s done=1",
                                        frame, unsigned(part), unsigned(valid), samples.data());
                                    if (!valid) break;
                                }

                            } else {
                            const auto message = fmt::format(
                                "window end={} clock={} p50_ms={:.2f} p99_ms={:.2f} worst_ms={:.2f} worst_frame={} draws={} upload_ms={:.2f} submit_ms={:.2f} download_ms={:.2f} compile_ms={:.2f} lut_ms={:.2f} waits_ms={:.2f}",
                                frame, guest_clock,
                                (frame_times[59].elapsed + frame_times[60].elapsed) / 2,
                                frame_times[118].elapsed,
                                worst_time, worst_frame, phases.pica_draw_requests,
                                phases.vertex_upload_seconds * 1000, phases.draw_submit_seconds * 1000,
                                phases.surface_download_seconds * 1000,
                                phases.shader_compile_seconds * 1000, phases.draw_lut_upload_seconds * 1000,
                                phases.gpu_wait_seconds * 1000);
#ifdef CARA_GL_CONTEXT_DISPATCH
                            if (OpenGL::CommandQueue::Enabled()) {
                                using namespace OpenGL::CommandQueue;
                                const auto q = SnapshotStats();
                                const auto rpc = [&](RpcApi api) {
                                    return static_cast<unsigned long long>(q.rpc_by_api[static_cast<size_t>(api)]);
                                };
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "ordered_gles end=%u worker_cpu_ns=%llu commands=%llu batches=%llu "
                                    "sync=%llu uniform_location=%llu map=%llu unmap=%llu create_program=%llu create_shader=%llu get_integer=%llu lut_jobs=%llu",
                                    static_cast<unsigned>(frame),
                                    static_cast<unsigned long long>(ReadWorkerCPUForProfile()),
                                    static_cast<unsigned long long>(q.recorded_commands),
                                    static_cast<unsigned long long>(q.submitted_batches),
                                    static_cast<unsigned long long>(q.synchronous_calls),
                                    rpc(RpcApi::api_glGetUniformLocation), rpc(RpcApi::api_glMapBufferRange),
                                    rpc(RpcApi::api_glUnmapBuffer), rpc(RpcApi::api_glCreateProgram),
                                    rpc(RpcApi::api_glCreateShader), rpc(RpcApi::api_glGetIntegerv),
                                    static_cast<unsigned long long>(q.transaction_lut_calls));
                                if (OpenGL::RemapOriginProfile::Enabled()) {
                                    auto& rows = OpenGL::RemapOriginProfile::rows;
                                    for (const auto& [key, count] : rows) {
                                        const auto& [origin, entry, covered, src_bpp, dst_bpp, tiled_src, tiled_dst] = key;
                                        __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                            "remap_owner end=%u origin=%u vs_entry=%d covers=%d "
                                            "src_bpp=%u dst_bpp=%u src_tiled=%d dst_tiled=%d calls=%llu bytes=%llu",
                                            static_cast<unsigned>(frame), origin, entry, int(covered),
                                            src_bpp, dst_bpp, int(tiled_src), int(tiled_dst),
                                            static_cast<unsigned long long>(count.calls),
                                            static_cast<unsigned long long>(count.bytes));
                                    }
                                    rows.clear();
                                }
                                if (Backlog::Enabled()) {
                                    for (const auto& row : Backlog::Take()) {
                                        __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                            "backlog end=%u requester=%s query=%s source=%s command=%s vs_entry=%d calls=%llu ns=%llu",
                                            static_cast<unsigned>(frame),
                                            Backlog::SourceNames[static_cast<unsigned>(row.request.source)],
                                            RpcApiName(row.request.api),
                                            Backlog::SourceNames[static_cast<unsigned>(row.command.source)],
                                            RpcApiName(row.command.api),
                                            row.command.entry == Backlog::NoEntry ? -1 : int(row.command.entry),
                                            static_cast<unsigned long long>(row.calls),
                                            static_cast<unsigned long long>(row.ns));
                                    }
                                }
                                const auto timings = TakeSyncTimingsForProfile();
                                for (size_t i = 0; i < timings.size(); ++i) {
                                    const auto& t = timings[i];
                                    if (t.count == 0) continue;
                                    __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                        "sync_time end=%u api=%s calls=%llu before_ns=%llu driver_ns=%llu after_ns=%llu",
                                        static_cast<unsigned>(frame), RpcApiNames[i],
                                        static_cast<unsigned long long>(t.count),
                                        static_cast<unsigned long long>(t.before_driver_ns),
                                        static_cast<unsigned long long>(t.in_driver_ns),
                                        static_cast<unsigned long long>(t.after_driver_ns));
                                }
                            }

#endif
#ifdef CARA_GL_CONTEXT_DISPATCH
                            const bool direct_remap_profile = !OpenGL::CommandQueue::Enabled();
#else
                            constexpr bool direct_remap_profile = true;
#endif
                            if (direct_remap_profile && OpenGL::RemapOriginProfile::Enabled()) {
                                auto& rows = OpenGL::RemapOriginProfile::rows;
                                const bool overflow = rows.size() > 128;
                                if (!overflow) {
                                    for (const auto& [key, count] : rows) {
                                        const auto& [origin, entry, covered, src_bpp, dst_bpp, tiled_src, tiled_dst] = key;
                                        __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                            "remap_owner end=%u origin=%u vs_entry=%d covers=%d src_bpp=%u dst_bpp=%u src_tiled=%d dst_tiled=%d calls=%llu bytes=%llu",
                                            frame, origin, entry, int(covered), src_bpp, dst_bpp,
                                            int(tiled_src), int(tiled_dst),
                                            static_cast<unsigned long long>(count.calls),
                                            static_cast<unsigned long long>(count.bytes));
                                    }
                                }
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "remap_owner_window end=%u direct=1 rows=%zu overflow=%d total_calls=%llu total_bytes=%llu done=1",
                                    frame, rows.size(), int(overflow),
                                    static_cast<unsigned long long>(phases.surface_remap_calls),
                                    static_cast<unsigned long long>(phases.surface_remap_bytes));
                                rows.clear();
                            }
                            const auto reuse = fmt::format(
                                "reuse end={} prep_ms={:.2f} draw_ms={:.2f} "
                                "index_hits={} index_misses={} index_bytes={} "
                                "reused_upload_bytes={} vertex_upload_bytes={} index_upload_bytes={} packed_draws={} "
                                "indexed_direct={} indexed_lit={} indexed_lit_vertices={} indexed_lit_ids={} indexed_fallbacks={} "
                                "native_elements={} native_indices_saved={} runtime_tev_selections={} shader_compiles={} "
                                "uniform_ms={:.2f} state_apply_ms={:.2f} deferred_lut_syncs={} "
                                "persistent_uniform_writes={} persistent_uniform_waits={} "
                                "draw_fbo_hits={} draw_fbo_builds={}",
                                frame, phases.vertex_prepare_seconds * 1000, phases.draw_seconds * 1000,
                                phases.vertex_index_cache_hits, phases.vertex_index_cache_misses,
                                phases.vertex_index_cache_bytes, phases.vertex_upload_reused_bytes,
                                phases.vertex_upload_bytes, phases.vertex_index_upload_bytes,
                                phases.gpu_packed_input_draws, phases.gpu_direct_vertex_draws,
                                phases.gpu_lit_pair_draws, phases.gpu_lit_pair_vertices,
                                phases.gpu_lit_pair_ids, phases.gpu_indexed_shader_fallbacks,
                                phases.gpu_native_element_draws, phases.gpu_native_elements_saved,
                                phases.runtime_tev_selections, phases.shader_compile_calls,
                                phases.uniform_upload_seconds * 1000, phases.state_apply_seconds * 1000,
                                phases.deferred_lighting_fog_lut_syncs, phases.persistent_uniform_writes,
                                phases.persistent_uniform_waits, phases.draw_fbo_hits,
                                phases.draw_fbo_builds);
                            if (cpu_categories) {
                                const auto cpu = Common::CPUCategoryTiming::Snapshot();
                                const auto report = fmt::format(
                                    "cpu end={} other_ms={:.2f} execution_ms={:.2f} svc_ms={:.2f} "
                                    "gpu_command_ms={:.2f} dsp_ms={:.2f} failures={} overflows={}",
                                    frame, cpu.cpu_ns[0] / 1e6, cpu.cpu_ns[1] / 1e6, cpu.cpu_ns[2] / 1e6,
                                    cpu.cpu_ns[3] / 1e6, cpu.cpu_ns[4] / 1e6, cpu.clock_failures,
                                    cpu.counter_overflows);
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", report.c_str());
                            }
                            const auto work = fmt::format(
                                "work end={} pica_lists={} shader_stream_packets={} shader_stream_words={} "
                                "texture_lookup_checks={} texture_lookup_hits={} texture_verify_mismatches={} "
                                "subrect_candidates={} subrect_rejected={}",
                                frame, phases.pica_command_lists, phases.pica_shader_stream_packets,
                                phases.pica_shader_stream_words, phases.texture_lookup_checks,
                                phases.texture_lookup_hits, phases.texture_lookup_verify_mismatches,
                                phases.surface_subrect_candidates, phases.surface_subrect_early_rejects);
                            if (trace_render_phases) {
                                for (std::size_t rank = 114; rank < frame_times.size(); ++rank) {
                                    const auto& sample = frame_times[rank];
                                    const auto& b = sample.before;
                                    const auto& a = sample.after;
                                    const auto report = fmt::format(
                                        "tail end={} rank={} frame={} elapsed_ms={:.2f} work_ms={:.2f} "
                                        "draws={} cpu_vertex_draws={} gpu_cpu_ms={:.2f} guest_cpu_ms={:.2f} "
                                        "compile_ms={:.2f} prepare_ms={:.2f} submit_ms={:.2f} lut_ms={:.2f} wait_ms={:.2f}",
                                        frame, rank + 1, sample.frame, sample.elapsed, sample.work,
                                        a.draws - b.draws, a.cpu_vertex_draws - b.cpu_vertex_draws,
                                        (a.gpu_cpu_ns - b.gpu_cpu_ns) / 1e6,
                                        (a.guest_cpu_ns - b.guest_cpu_ns) / 1e6,
                                        (a.compile - b.compile) * 1000, (a.prepare - b.prepare) * 1000,
                                        (a.submit - b.submit) * 1000, (a.lut - b.lut) * 1000,
                                        (a.wait - b.wait) * 1000);
                                    __android_log_write(ANDROID_LOG_INFO, "CaraPerf", report.c_str());
                                    const char* boundary = std::getenv("CARA_TRACE_GLES_BOUNDARY_WAITS");
                                    if (boundary && std::strcmp(boundary,"1")==0) {
                                        const auto detail = fmt::format(
                                            "boundary_tail end={} rank={} frame={} draw_ms={:.3f} upload_ms={:.3f} state_ms={:.3f} attachment_ms={:.3f} mailbox_ms={:.3f} lock_ms={:.3f} cv_ms={:.3f} compose_ms={:.3f} fence_ms={:.3f} flush_ms={:.3f} publish_ms={:.3f} calls={} cv_calls={} timeouts={} queued_sum={} failures={} done=1",
                                            frame,rank+1,sample.frame,(a.draw-b.draw)*1000,(a.upload-b.upload)*1000,
                                            (a.state-b.state)*1000,(a.attachment-b.attachment)*1000,
                                            (a.mailbox-b.mailbox)*1000,(a.lock-b.lock)*1000,(a.cv-b.cv)*1000,
                                            (a.compose-b.compose)*1000,(a.fence-b.fence)*1000,
                                            (a.flush-b.flush)*1000,(a.publish-b.publish)*1000,
                                            a.mailbox_calls-b.mailbox_calls,a.cv_calls-b.cv_calls,
                                            a.timeouts-b.timeouts,a.queued-b.queued,a.failures-b.failures);
                                        __android_log_write(ANDROID_LOG_INFO,"CaraPerf",detail.c_str());
                                    }
                                }
                                const auto staging = fmt::format(
                                    "staging end={} repeat_candidates={} repeat_issued={} guest_index_compare_span_bytes={} "
                                    "guest_vertex_copy_bytes={} constants_bytes={} resize_zero_bytes={} "
                                    "clear_bytes={} leased_bytes={} shared_upload_bytes={} feedback_copies={} feedback_bytes={} "
                                    "feedback_ms={:.2f}",
                                    frame, phases.repeat_candidates, phases.repeat_issued, phases.vertex_index_compare_span_bytes,
                                    phases.packed_vertices_guest_copy_bytes,
                                    phases.packed_vertices_constant_copy_bytes,
                                    phases.packed_vertices_resize_zero_bytes,
                                    phases.packed_vertices_clear_bytes,
                                    phases.packed_vertices_leased_bytes, phases.vertex_shared_upload_bytes, phases.texture_feedback_copies,
                                    phases.texture_feedback_copy_bytes,
                                    phases.texture_feedback_copy_seconds * 1000);
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", staging.c_str());
                                const auto draw_phases = fmt::format(
                                    "draw_phases end={} framebuffer_ms={:.2f} textures_ms={:.2f} "
                                    "shader_setup_ms={:.2f} invalidation_ms={:.2f} index_reuse_ms={:.2f} "
                                    "stream_map_ms={:.2f} stream_unmap_ms={:.2f} remap_ms={:.2f}",
                                    frame, phases.draw_framebuffer_acquire_seconds * 1000,
                                    phases.draw_texture_acquire_seconds * 1000,
                                    phases.draw_shader_setup_seconds * 1000,
                                    phases.draw_dirty_invalidate_seconds * 1000,
                                    phases.vertex_reuse_check_seconds * 1000,
                                    phases.stream_map_seconds * 1000, phases.stream_unmap_seconds * 1000,
                                    phases.surface_remap_seconds * 1000);
                                const auto lut_phases = fmt::format(
                                    "lut_phases end={} lighting_fog_ms={:.2f} procedural_ms={:.2f} "
                                    "texture_setup_ms={:.2f} texture_transfer_ms={:.2f} "
                                    "texture_restore_ms={:.2f} uploads={} bytes={} pbo_uploads={} "
                                    "pbo_fallbacks={}",
                                    frame, phases.lighting_fog_lut_seconds * 1000,
                                    phases.procedural_lut_seconds * 1000,
                                    phases.lut_texture_setup_seconds * 1000,
                                    phases.lut_texture_transfer_seconds * 1000,
                                    phases.lut_texture_restore_seconds * 1000,
                                    phases.lut_texture_uploads, phases.lut_texture_bytes,
                                    phases.lighting_lut_pbo_uploads, phases.lighting_lut_pbo_fallbacks);
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", draw_phases.c_str());
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", lut_phases.c_str());
                                const auto lut_sources = fmt::format(
                                    "lut_sources end={} lit_draws={} fog_draws={} lit_fog_draws={} "
                                    "light_bytes={} fog_bytes={} light_uploads={} fog_uploads={} "
                                    "mixed_uploads={} light_wall_ms={:.2f} fog_wall_ms={:.2f} "
                                    "mixed_wall_ms={:.2f}",
                                    frame, phases.lit_draws, phases.fog_draws, phases.lit_fog_draws,
                                    phases.lighting_lut_bytes, phases.fog_lut_bytes,
                                    phases.lut_upload_kinds[0], phases.lut_upload_kinds[1],
                                    phases.lut_upload_kinds[2],
                                    phases.lut_upload_wall_seconds[0] * 1000,
                                    phases.lut_upload_wall_seconds[1] * 1000,
                                    phases.lut_upload_wall_seconds[2] * 1000);
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", lut_sources.c_str());

                                constexpr std::array texture_phases = {
                                    "acquire", "selection", "validation", "reinterpretation",
                                    "allocation", "load", "upload", "mipmap"};
                                static_assert(texture_phases.size() == static_cast<std::size_t>(
                                    Common::FrameTiming::TextureAcquisitionPhase::Count));
                                for (std::size_t i = 0; i < texture_phases.size(); ++i) {
                                    const auto& phase = phases.texture_acquisition_samples[i];
                                    if (phase.calls == 0)
                                        continue;
                                    const auto& sample = phase.timing;
                                    const auto report = fmt::format(
                                        "texture_phase end={} phase={} calls={} samples={} "
                                        "sample_cpu_ms={:.2f} sample_wall_ms={:.2f} failures={}",
                                        frame, texture_phases[i], phase.calls, sample.samples,
                                        sample.cpu_seconds * 1000, sample.wall_seconds * 1000,
                                        sample.clock_failures);
                                    __android_log_write(ANDROID_LOG_INFO, "CaraPerf", report.c_str());
                                }

                                const auto sample_phase = [frame](const char* name, const auto& sample) {
                                    if (sample.samples == 0 && sample.clock_failures == 0)
                                        return;
                                    const auto report = fmt::format(
                                        "draw_sample end={} phase={} samples={} sample_cpu_ms={:.2f} "
                                        "sample_wall_ms={:.2f} failures={}",
                                        frame, name, sample.samples, sample.cpu_seconds * 1000,
                                        sample.wall_seconds * 1000, sample.clock_failures);
                                    __android_log_write(ANDROID_LOG_INFO, "CaraPerf", report.c_str());
                                };
                                sample_phase("submit", phases.draw_submit_cpu_samples);
                                sample_phase("framebuffer_attachment", phases.framebuffer_attachment_cpu_samples);
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "masked_color end=%u draws=%llu noop=%llu alpha_always=%llu alpha_never=%llu noop_alpha_always=%llu lit=%llu existing=%llu alias0=%llu alias1=%llu alias2=%llu cube_alias=%llu lut_alias=%llu nonzero_images=%llu",
                                    frame,
                                    static_cast<unsigned long long>(phases.masked_color_draws),
                                    static_cast<unsigned long long>(phases.masked_color_noop),
                                    static_cast<unsigned long long>(phases.masked_color_alpha_always),
                                    static_cast<unsigned long long>(phases.masked_color_alpha_never),
                                    static_cast<unsigned long long>(phases.masked_color_noop_alpha_always),
                                    static_cast<unsigned long long>(phases.masked_color_lit),
                                    static_cast<unsigned long long>(phases.masked_color_existing),
                                    static_cast<unsigned long long>(phases.masked_color_sampler_alias[0]),
                                    static_cast<unsigned long long>(phases.masked_color_sampler_alias[1]),
                                    static_cast<unsigned long long>(phases.masked_color_sampler_alias[2]),
                                    static_cast<unsigned long long>(phases.masked_color_cube_alias),
                                    static_cast<unsigned long long>(phases.masked_color_lut_alias),
                                    static_cast<unsigned long long>(phases.masked_color_nonzero_images));
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "readonly_color end=%u attempts=%llu retained=%llu feedback_rejects=%llu alias_rejects=%llu",
                                    frame,
                                    static_cast<unsigned long long>(phases.readonly_color_attempts),
                                    static_cast<unsigned long long>(phases.readonly_color_retained),
                                    static_cast<unsigned long long>(phases.readonly_color_feedback_rejects),
                                    static_cast<unsigned long long>(phases.readonly_color_alias_rejects));
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "depth_only_fbo end=%u eligible=%llu acquires=%llu attachments=%llu hits=%llu failures=%llu",
                                    frame,
                                    static_cast<unsigned long long>(phases.depth_only_fbo_eligible),
                                    static_cast<unsigned long long>(phases.depth_only_fbo_acquires),
                                    static_cast<unsigned long long>(phases.depth_only_fbo_attachments),
                                    static_cast<unsigned long long>(phases.depth_only_fbo_hits),
                                    static_cast<unsigned long long>(phases.depth_only_fbo_failures));
                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "color_fill_fbo end=%u acquires=%llu attachments=%llu hits=%llu",
                                    frame,
                                    static_cast<unsigned long long>(phases.color_fill_fbo_acquires),
                                    static_cast<unsigned long long>(phases.color_fill_fbo_attachments),
                                    static_cast<unsigned long long>(phases.color_fill_fbo_hits));

                                __android_log_print(ANDROID_LOG_INFO, "CaraPerf",
                                    "framebuffer_attachments end=%u elapsed_ms=%.3f color=%llu depth_stencil=%llu depth=%llu stencil=%llu",
                                    frame, phases.framebuffer_attachment_seconds * 1000,
                                    static_cast<unsigned long long>(phases.framebuffer_attachment_calls[0]),
                                    static_cast<unsigned long long>(phases.framebuffer_attachment_calls[1]),
                                    static_cast<unsigned long long>(phases.framebuffer_attachment_calls[2]),
                                    static_cast<unsigned long long>(phases.framebuffer_attachment_calls[3]));

                                sample_phase("uniform_upload", phases.uniform_upload_cpu_samples);
                                sample_phase("stream_map", phases.stream_map_cpu_samples);
                                sample_phase("stream_unmap", phases.stream_unmap_cpu_samples);
                                sample_phase("vertex_subimage", phases.vertex_subimage_cpu_samples);
                                sample_phase("vertex_orphan", phases.vertex_orphan_cpu_samples);
                            }
                            const auto& lit = phases.lit_index_selection;
                            if (std::any_of(lit.topology.begin(), lit.topology.end(),
                                            [](u64 draws) { return draws != 0; })) {
                                const auto report = fmt::format(
                                    "lit_index end={} list={} strip={} fan={} shader_topology={} "
                                    "need_packed={} shadow_guard={} feedback={} missing_pairs={} "
                                    "low_reuse={} selected={} program_pending={}",
                                    frame, lit.topology[0], lit.topology[1], lit.topology[2],
                                    lit.topology[3], lit.packed_input_required, lit.shadow_route,
                                    lit.feedback_route, lit.pair_data_unavailable,
                                    lit.reuse_below_threshold, lit.selected, lit.program_pending);
                                __android_log_write(ANDROID_LOG_INFO, "CaraPerf", report.c_str());
                            }
                            __android_log_write(ANDROID_LOG_INFO, "CaraPerf", work.c_str());
                            __android_log_write(ANDROID_LOG_INFO, "CaraPerf", reuse.c_str());
                            __android_log_write(ANDROID_LOG_INFO, "CaraPerf", message.c_str());
                            } // ordinary diagnostic reports
                            if (counts_only && !Common::FrameTiming::WriteWorkCounts(
                                    phases, getpid(), gettid(), frame,
                                    [](const char* row) {
                                        return __android_log_write(ANDROID_LOG_INFO, "CaraPerf", row) >= 0;
                                    }))
                                throw std::runtime_error("Counts-only work window export failed");
                            reset_trace();
                        }
                    }
                }
                discard_next_sample = false;
            }
            sampled_frame = frame;
            if (s_update_hid) {
                hid->UpdatePad();
                s_update_hid = false;
            }
        } else {
            // Ensure no audio bleeds out while game is paused
            const float volume = Settings::values.audio_volume;
            Settings::values.audio_volume = 0;

            std::unique_lock lock{s_running_mutex};
            s_running_cv.wait(lock, [] {
                return s_is_running || s_stop_running || s_pending_settings || s_state_request;
            });
            lock.unlock();
            system.perf_stats->ResetFramePacing();
            adaptive_clock.ResetSamples();
            sampled_frame = VideoCore::GetCurrentFrame();
            discard_next_sample = true;
            reset_trace();
            s_render_window->PollEvents();
            Settings::values.audio_volume = volume;
        }
    }

    {
        std::lock_guard lock{s_running_mutex};
        s_state_session = false;
        s_state_request.reset();
        if (s_pending_settings) {
            ApplyRunningSettings(*s_pending_settings);
            s_pending_settings.reset();
        }
        Config::Save();
    }

#ifdef CARA_ANDROID_GLES_ATLAS
    finish_owner_chain(true); // Closed POD export while actual owner/context live.
    Cara::TextureCopyTrace::Flush();
    if(Cara::TextureCopyTrace::TakeExportError())
        __android_log_write(ANDROID_LOG_ERROR,"CaraPerf","copy_request export_failed");
    if(!OpenGL::ExportGlesCopyImageTrace(FileUtil::GetUserPath(FileUtil::UserPath::LogDir)+"gles-copy-census.json"))
        __android_log_write(ANDROID_LOG_ERROR,"CaraPerf","copy_census export_failed");
    if (!OpenGL::ExportFramebufferTransitions(FileUtil::GetUserPath(FileUtil::UserPath::LogDir)+"framebuffer-transitions.jsonl"))
        __android_log_write(ANDROID_LOG_ERROR, "CaraPerf", "attachment_trace export_failed");
#endif

    if (OpenGL::RemapLayoutTrace::Enabled()) {
        std::ofstream layout_file(FileUtil::GetUserPath(FileUtil::UserPath::LogDir) + "remap-layout.json");
        const bool ok = OpenGL::RemapLayoutTrace::Write(layout_file);
        layout_file.close();
        __android_log_print(ANDROID_LOG_INFO, "CaraPerf", "remap_layout_export ok=%d closed=%d owner_tid=%d", int(ok), int(!layout_file.fail()), int(gettid()));
    }

    // Finish any in-flight presentation before releasing the renderer.
    s_is_running = false;
    std::lock_guard present_lock{s_present_mutex};
    // Shutdown the core emulation
#ifdef CARA_GL_CONTEXT_DISPATCH
    const bool had_worker = OpenGL::CommandQueue::Enabled();
    if (had_worker) {
        // Give the producer a live context for resource destruction.
        s_render_window->StopSubmissionWorker();
    }
#endif
    hid.reset();
    // Renderer/resource destructors require the renderer owner's live context.
    // The presenter is already excluded by present_lock above.
    system.Shutdown();
    s_render_window->DoneCurrent();
    s_render_window.reset();
    resetSearchResults();
}

static bool GetSMDHData(Loader::AppLoader* loader, Loader::SMDH* smdh) {
    std::vector<u8> smdh_data;
    [&loader, &smdh_data]() -> void {
        u64 program_id = 0;
        loader->ReadProgramId(program_id);
        loader->ReadIcon(smdh_data);
        if (program_id < 0x00040000'00000000 || program_id > 0x00040000'FFFFFFFF)
            return;

        std::string update_path = Service::AM::GetTitleContentPath(
            Service::FS::MediaType::SDMC, program_id + 0x0000000E'00000000);

        if (!FileUtil::Exists(update_path))
            return;

        std::unique_ptr<Loader::AppLoader> update_loader = Loader::GetLoader(update_path);
        if (!update_loader)
            return;

        std::vector<u8> dlc_data;
        update_loader->ReadIcon(dlc_data);
        if (Loader::IsValidSMDH(dlc_data)) {
            std::swap(smdh_data, dlc_data);
        }
    }();

    if (Loader::IsValidSMDH(smdh_data)) {
        memcpy(smdh, smdh_data.data(), sizeof(Loader::SMDH));
        return true;
    }

    return false;
}

static const GameInfo& GetGameInfo(const std::string& path) {
    u64 timestamp;
    if (IsSafPath(path)) {
        timestamp = NativeLibrary::SafLastModified(path);
    } else {
        timestamp = FileUtil::GetFileModificationTimestamp(path);
    }
    auto [iter, is_new] = s_app_dict.emplace(path, GameInfo{});
    auto& game = iter->second;
    if (!is_new) {
        if (timestamp == game.timestamp) {
            return game;
        }
    }

    auto app_loader = Loader::GetLoader(path);
    if (app_loader == nullptr) {
        return game;
    }

    app_loader->ReadProgramId(game.id);
    app_loader->ReadTitle(game.name);
    app_loader->IsExecutable(game.executable);
    game.strid = fmt::format("{:016X}", game.id);
    game.timestamp = timestamp;

    Loader::SMDH smdh;
    if (GetSMDHData(app_loader.get(), &smdh)) {
        game.icon = smdh.GetIcon(true);
        game.regions = smdh.GetRegions();
    }

    if (game.regions.empty()) {
        game.regions.push_back(Loader::SMDH::GameRegion::Japan);
    }

    return game;
}

static void UpdateDisplayRotation() {
    // display rotation
    NativeLibrary::current_display_rotation = NativeLibrary::GetDisplayRotation();

    // custom layout
    if (NativeLibrary::IsPortrait()) {
        Settings::values.layout_option = Config::Get(Config::LAYOUT_OPTION);
        Settings::values.custom_top_left = Config::Get(Config::PORTRAIT_TOP_LEFT);
        Settings::values.custom_top_top = Config::Get(Config::PORTRAIT_TOP_TOP);
        Settings::values.custom_top_right = Config::Get(Config::PORTRAIT_TOP_RIGHT);
        Settings::values.custom_top_bottom = Config::Get(Config::PORTRAIT_TOP_BOTTOM);
        Settings::values.custom_bottom_left = Config::Get(Config::PORTRAIT_BOTTOM_LEFT);
        Settings::values.custom_bottom_top = Config::Get(Config::PORTRAIT_BOTTOM_TOP);
        Settings::values.custom_bottom_right = Config::Get(Config::PORTRAIT_BOTTOM_RIGHT);
        Settings::values.custom_bottom_bottom = Config::Get(Config::PORTRAIT_BOTTOM_BOTTOM);
        Settings::values.custom_layout = Config::Get(Config::PORTRAIT_CUSTOM_LAYOUT);
        Settings::values.swap_screen = Config::Get(Config::PORTRAIT_SWAP_SCREEN);
    } else {
        Settings::values.layout_option = Config::Get(Config::LANDSCAPE_LAYOUT_OPTION);
        Settings::values.custom_top_left = Config::Get(Config::LANDSCAPE_TOP_LEFT);
        Settings::values.custom_top_top = Config::Get(Config::LANDSCAPE_TOP_TOP);
        Settings::values.custom_top_right = Config::Get(Config::LANDSCAPE_TOP_RIGHT);
        Settings::values.custom_top_bottom = Config::Get(Config::LANDSCAPE_TOP_BOTTOM);
        Settings::values.custom_bottom_left = Config::Get(Config::LANDSCAPE_BOTTOM_LEFT);
        Settings::values.custom_bottom_top = Config::Get(Config::LANDSCAPE_BOTTOM_TOP);
        Settings::values.custom_bottom_right = Config::Get(Config::LANDSCAPE_BOTTOM_RIGHT);
        Settings::values.custom_bottom_bottom = Config::Get(Config::LANDSCAPE_BOTTOM_BOTTOM);
        Settings::values.custom_layout = Config::Get(Config::LANDSCAPE_CUSTOM_LAYOUT);
        Settings::values.swap_screen = Config::Get(Config::LANDSCAPE_SWAP_SCREEN);
    }
}

#ifdef __cplusplus
extern "C" {
#endif

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_InstallCIA(JNIEnv* env, jclass obj,
                                                                   jobjectArray jPaths) {
    const std::vector<std::string> paths = JniHelper::Unwrap<std::vector<std::string>>(jPaths);
    Service::AM::InstallStatus status;
    for (const auto& path : paths) {
        status =
            Service::AM::InstallCIA(path, std::bind(NativeLibrary::UpdateProgress, path,
                                                    std::placeholders::_1, std::placeholders::_2));
        if (Service::AM::InstallStatus::Success != status) {
            NativeLibrary::UpdateProgress(path, static_cast<u32>(status), 0);
        } else {
            NativeLibrary::UpdateProgress(path, 0, 0);
        }
    }

    // clear all cached game infos
    s_app_dict.clear();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_SetUserPath(JNIEnv* env, jclass obj,
                                                                    jstring jPath) {
    // saf
    FileUtil::RegisterIOFactory(std::make_unique<AndroidIOFactory>());

    // init user path
    std::string path = JniHelper::Unwrap(jPath);
    if (path[path.size() - 1] != '/')
        path.push_back('/');
    FileUtil::SetUserPath(path);

    // create user directory
    FileUtil::CreateFullPath(FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "amiibo/");
    FileUtil::CreateFullPath(FileUtil::GetUserPath(FileUtil::UserPath::CacheDir));
    FileUtil::CreateFullPath(FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir));
    FileUtil::CreateFullPath(FileUtil::GetUserPath(FileUtil::UserPath::LogDir));
    if (!FileUtil::Exists(FileUtil::GetUserPath(FileUtil::UserPath::ConfigDir) +
                          "config-mmj.ini")) {
        Config::SaveDefault();
    }

    // Register frontend applets
    Frontend::RegisterDefaultApplets();
    s_keyboard = std::make_shared<AndroidKeyboard>();
    Core::System::GetInstance().RegisterSoftwareKeyboard(s_keyboard);
    Core::System::GetInstance().RegisterImageInterface(std::make_shared<PNGHandler>());
    Camera::RegisterFactory("image", std::make_unique<StillImageCameraFactory>());
    Camera::RegisterFactory("camera", std::make_unique<NDKCameraFactory>());

    // Register real Mic factory
    Frontend::Mic::RegisterRealMicFactory(std::make_unique<AndroidMicFactory>());

    //
    Core::System& system{Core::System::GetInstance()};
    system.nfc_scanning_callback = [](bool isScanning) -> void {
        NativeLibrary::HandleNFCScanning(isScanning);
    };
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_NativeLibrary_IsRunning(JNIEnv* env, jclass obj) {
    return s_is_running;
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_SurfaceChanged(JNIEnv* env, jclass obj,
                                                                       jobject surf) {
    {
        std::lock_guard lock{s_present_mutex};
        if (s_surface)
            ANativeWindow_release(s_surface);
        s_surface = ANativeWindow_fromSurface(env, surf);
        if (s_render_window)
            s_render_window->UpdateSurface(s_surface);
    }
    UpdateDisplayRotation();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_SetExternalDisplay(JNIEnv* env,jclass,
                                                                         jobject surf,jint mode) {
    std::lock_guard lock{s_present_mutex};
    ANativeWindow* replacement=(surf&&(mode==1||mode==2))?ANativeWindow_fromSurface(env,surf):nullptr;
    if(s_external_surface)ANativeWindow_release(s_external_surface);
    s_external_surface=replacement;s_external_mode=replacement?mode:0;
    if(s_render_window)s_render_window->UpdateExternalDisplay(s_external_surface,s_external_mode);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_ExternalTouchEvent(JNIEnv*,jclass,
                                                                         jfloat x,jfloat y,jint action) {
    std::lock_guard lock{s_present_mutex};
    if(s_render_window)s_render_window->ExternalTouch(x,y,action);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_SurfaceDestroyed(JNIEnv* env, jclass obj) {
    std::lock_guard lock{s_present_mutex};
    if (s_surface)
        ANativeWindow_release(s_surface);
    s_surface = nullptr;
    if (s_render_window) {
        s_render_window->UpdateSurface(s_surface);
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_WindowChanged(JNIEnv* env, jclass obj) {
    std::lock_guard lock{s_present_mutex};
    if (s_render_window) {
        UpdateDisplayRotation();
        s_render_window->UpdateWindow();
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_DoFrame(JNIEnv* env, jclass obj) {
    std::unique_lock lock{s_present_mutex, std::try_to_lock};
    if (!lock || !s_is_running || s_stop_running) {
        return;
    }
    s_render_window->TryPresenting();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_HandleImage(JNIEnv* env, jclass obj,
                                                                    jintArray jpixels, jint width,
                                                                    jint height) {
    jint* pixels = env->GetIntArrayElements(jpixels, nullptr);
    NativeLibrary::ImageLoadedCallback(reinterpret_cast<u32*>(pixels), width, height);
    env->ReleaseIntArrayElements(jpixels, pixels, 0);
    env->DeleteLocalRef(jpixels);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_SetBackgroundImage(JNIEnv* env, jclass obj,
                                                                           jintArray jpixels,
                                                                           jint width,
                                                                           jint height) {
    jint* pixels = env->GetIntArrayElements(jpixels, nullptr);
    VideoCore::SetBackgroundImage(reinterpret_cast<u32*>(pixels), width, height);
    env->ReleaseIntArrayElements(jpixels, pixels, 0);
    env->DeleteLocalRef(jpixels);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_InputEvent(JNIEnv* env, jclass obj,
                                                                   jint button, jfloat value) {
    if (InputManager::GetInstance().InputEvent(button, value)) {
        s_update_hid = true;
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_TouchEvent(JNIEnv* env, jclass obj,
                                                                   jint action, jint x, jint y) {
    std::lock_guard lock{s_present_mutex};
    if(s_render_window)s_render_window->PrimaryTouch(x,y,action);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_KeyboardEvent(JNIEnv* env, jclass obj,
                                                                      jint action, jstring jtext) {
    if (s_keyboard)
        s_keyboard->Accept(action, JniHelper::Unwrap(jtext));
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_NativeLibrary_KeyEvent(JNIEnv* env, jclass obj,
                                                                     jint button, jint action) {
    if (InputManager::GetInstance().KeyEvent(button, action)) {
        s_update_hid = true;
        return true;
    }
    return false;
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_MoveEvent(JNIEnv* env, jclass obj,
                                                                  jint axis, jfloat value) {
    if (InputManager::GetInstance().KeyEvent(axis, value)) {
        s_update_hid = true;
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_Run(JNIEnv* env, jclass obj,
                                                            jstring jFile) {
    NativeLibrary::Initialize(env);
    // reload config
    Config::Clear();
    Config::Load();
    // system
#if defined(CARA_ANDROID_CPU_JIT) || defined(CARA_ENABLE_JIT)
    Settings::values.use_cpu_jit = Config::Get(Config::USE_CPU_JIT);
#else
    Settings::values.use_cpu_jit = false;
#endif
    Settings::values.is_new_3ds = Config::Get(Config::IS_NEW_3DS);
    Settings::values.use_virtual_sd = Config::Get(Config::USE_VIRTUAL_SD);
    Settings::values.region_value = Config::Get(Config::SYSTEM_REGION);
    Settings::values.shared_font_type = Config::Get(Config::SHARED_FONT_TYPE);
    // renderer
    Settings::values.use_direct_display = true;
    Settings::values.accurate_max_min = false;
    Settings::values.accurate_rcp_rsq = false;
    Settings::values.skip_load_buffer = false;
    Settings::values.merge_framebuffer = false;
    Settings::values.hw_gs_mode = Config::Get(Config::HW_GS_MODE);
    Settings::values.use_gles = true;
    Settings::values.show_fps = Config::Get(Config::SHOW_FPS);
    Settings::values.use_hw_renderer = true;
    Settings::values.use_hw_shader = Config::Get(Config::USE_HW_SHADER);
    Settings::values.use_shader_jit = false;
    Settings::values.shaders_accurate_mul = Config::Get(Config::SHADERS_ACCURATE_MUL);
    const auto play_policy = ReadPlayPolicy();
    Settings::values.use_frame_limit = play_policy.limit_speed;
    Settings::values.frame_limit = play_policy.maximum_speed;
    Settings::values.resolution_factor = Config::Get(Config::RESOLUTION_FACTOR);
    Settings::values.lossless_output_scale = Config::Get(Config::LOSSLESS_OUTPUT_SCALE);
    Settings::values.factor_3d = Config::Get(Config::FACTOR_3D);
    Settings::values.custom_textures = Config::Get(Config::CUSTOM_TEXTURES);
    Settings::values.pp_shader_name = Config::Get(Config::POST_PROCESSING_SHADER);
    Settings::values.remote_shader_host = Config::Get(Config::REMOTE_SHADER_HOST);
    // audio
    Settings::values.enable_dsp_lle = Config::Get(Config::ENABLE_DSP_LLE);
    Settings::values.dsp_lle_multithread = Config::Get(Config::DSP_LLE_MULTITHREAD);
    Settings::values.audio_volume = Config::Get(Config::AUDIO_VOLUME);
    Settings::values.mic_volume = Config::Get(Config::MIC_VOLUME);
    Settings::values.sink_id = (Config::Get(Config::AUDIO_OUTPUT_TYPE) == 2 ? "cubeb" : "null");
    Settings::values.audio_device_id = Config::Get(Config::AUDIO_OUTPUT_DEVICE);
    Settings::values.enable_audio_stretching = Config::Get(Config::AUDIO_STRETCHING);
    // mic
    const auto mic_type = Config::Get(Config::AUDIO_INPUT_TYPE);
    Settings::values.mic_input_type = mic_type == 3 ? Settings::MicInputType::Real : mic_type == 2 ? Settings::MicInputType::Static : Settings::MicInputType::None;
    Settings::values.mic_input_device = Config::Get(Config::AUDIO_INPUT_DEVICE);
    // debug
    Settings::values.shadow_rendering = Config::Get(Config::SHADOW_RENDERING);
    Settings::values.use_present_thread = Config::Get(Config::USE_PRESENT_THREAD);
    Settings::values.core_downcount_hack = Config::Get(Config::CPU_USAGE_LIMIT);
    u8 shaderType = Config::Get(Config::SHADER_TYPE);
    if (shaderType == 0) {
        Settings::values.use_separable_shader = false;
        Settings::values.use_shader_cache = false;
    } else if (shaderType == 1) {
        Settings::values.use_separable_shader = false;
        Settings::values.use_shader_cache = true;
    } else {
        Settings::values.use_separable_shader = true;
        Settings::values.use_shader_cache = true;
    }
    Settings::SetLLEModules(Config::Get(Config::LLE_MODULES));
    // custom layout
    Settings::values.swap_screen = false;
    // UpdateDisplayRotation loads the orientation-specific layout below.
    UpdateDisplayRotation();
    //
    Settings::values.init_clock = Settings::InitClock::SystemTime;
    Settings::values.init_time = 946681277;
    Settings::values.core_ticks_hack = 0;
    Settings::values.skip_slow_draw = Config::Get(Config::SKIP_SLOW_DRAW);
    Settings::values.display_transfer_hack = false;
    Settings::values.skip_cpu_write = Config::Get(Config::SKIP_CPU_WRITE);
    Settings::values.skip_texture_copy = Config::Get(Config::SKIP_TEXTURE_COPY);
    Settings::values.disable_clip_coef = false;
    Settings::values.y2r_perform_hack = false;
    Settings::values.y2r_event_delay = false;
    Settings::values.force_texture_filter = Config::Get(Config::FORCE_TEXTURE_FILTER);
    Settings::values.async_shader_compile = Config::Get(Config::ASYNC_SHADER_COMPILE);
    Settings::values.stream_buffer_hack = !Settings::values.use_present_thread;
    Settings::values.use_fence_sync = Config::Get(Config::USE_FENCE_SYNC);

    // profile
    InputManager::GetInstance().Init();

    // camera
    Settings::values.camera_name[Service::CAM::OuterRightCamera] = Config::Get(Config::CAMERA_DEVICE);
    Settings::values.camera_name[Service::CAM::InnerCamera] = Config::Get(Config::CAMERA_DEVICE);
    Settings::values.camera_name[Service::CAM::OuterLeftCamera] = Config::Get(Config::CAMERA_DEVICE);
    Settings::values.camera_config[Service::CAM::OuterRightCamera] = "0";
    Settings::values.camera_config[Service::CAM::InnerCamera] = "1";
    Settings::values.camera_config[Service::CAM::OuterLeftCamera] = "2";

    // play coin
    Service::PTM::Module::SetPlayCoins(99);

    // language
    std::shared_ptr<Service::CFG::Module> cfg = std::make_shared<Service::CFG::Module>();
    cfg->SetSystemLanguage(Config::Get(Config::SYSTEM_LANGUAGE));
    cfg->UpdateConfigNANDSavegame();

    // run
    BootGame(JniHelper::Unwrap(jFile));

    // Java observes the native thread return after all cleanup completes.
    InputManager::GetInstance().Shutdown();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_ResumeEmulation(JNIEnv* env, jclass obj) {
    if (!s_stop_running) {
        s_is_running = true;
        s_running_cv.notify_all();
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_PauseEmulation(JNIEnv* env, jclass obj) {
    s_is_running = false;
    s_running_cv.notify_all();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_StopEmulation(JNIEnv* env, jclass obj) {
    s_stop_running = true;
    {
        // The emulation thread destroys the window under this same mutex.
        std::lock_guard lock{s_present_mutex};
        if (s_render_window)
            s_render_window->StopPresenting();
    }
    s_running_cv.notify_all();
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_NativeLibrary_requestSaveState(
    JNIEnv*, jclass, jint id, jint action, jint slot) {
    const auto operation = static_cast<StateOperation>(action);
    if (id <= 0 ||
        (operation != StateOperation::List && operation != StateOperation::Save &&
         operation != StateOperation::Load) ||
        (operation != StateOperation::List &&
         (slot < 1 || slot > static_cast<jint>(Core::SaveStateSlotCount)))) {
        return JNI_FALSE;
    }
    {
        std::lock_guard lock{s_running_mutex};
        if (!s_state_session || s_stop_running || s_state_request)
            return JNI_FALSE;
        s_state_request = StateRequest{id, operation, static_cast<u32>(slot)};
    }
    s_running_cv.notify_all();
    return JNI_TRUE;
}

JNIEXPORT jintArray JNICALL Java_org_cara_emu_NativeLibrary_getRunningSettings(JNIEnv* env,
                                                                                jclass obj) {
    std::lock_guard lock{s_running_mutex};
    if (s_pending_settings) {
        jintArray array = env->NewIntArray(RunningSettingsCount);
        if (array)
            env->SetIntArrayRegion(array, 0, RunningSettingsCount, s_pending_settings->data());
        return array;
    }
    int i = 0;
    RunningSettings settings{};

    settings[i++] = Settings::values.core_ticks_hack > 0;
    settings[i++] = Settings::values.skip_slow_draw;
    settings[i++] = Settings::values.skip_cpu_write;
    settings[i++] = Settings::values.skip_texture_copy;
    settings[i++] = Settings::values.force_texture_filter;
    settings[i++] = Settings::values.hw_gs_mode;
    settings[i++] = Settings::values.shadow_rendering;
    settings[i++] = Settings::values.async_shader_compile;
    settings[i++] = std::min(std::max(Settings::values.resolution_factor - 1, 0), 3);
    settings[i++] = static_cast<int>(Settings::values.layout_option);
    settings[i++] = static_cast<int>(Settings::values.shaders_accurate_mul);
    settings[i++] = Settings::values.custom_layout;
    settings[i++] = Config::Get(Config::FRAME_LIMIT);
    settings[i++] = Config::Get(Config::ACCURACY_MODE);
    settings[i++] = Config::Get(Config::USE_FRAME_LIMIT);
    settings[i++] = Config::Get(Config::ADAPTIVE_FRAME_SKIP);
    settings[i++] = Config::Get(Config::FIXED_GUEST_CLOCK);
    settings[i++] = Config::Get(Config::GUEST_CLOCK_PERCENT);
    settings[i++] = Config::Get(Config::SHOW_FPS);
    settings[i++] = Cara::LCDUpscaleFactor(Settings::values.lossless_output_scale) / 2;

    jintArray array = env->NewIntArray(i);
    if (array)
        env->SetIntArrayRegion(array, 0, i, settings.data());
    return array;
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_setRunningSettings(JNIEnv* env, jclass,
                                                                           jintArray array) {
    if (!array || env->GetArrayLength(array) != RunningSettingsCount)
        return;
    RunningSettings settings{};
    env->GetIntArrayRegion(array, 0, RunningSettingsCount, settings.data());
    if (env->ExceptionCheck())
        return;
    {
        std::lock_guard lock{s_running_mutex};
        if (s_stop_running)
            return;
        s_pending_settings = settings;
    }
    s_running_cv.notify_all();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_setCustomLayout(JNIEnv* env, jclass obj,
                                                                        jboolean is_top_screen,
                                                                        jint left, jint top,
                                                                        jint right, jint bottom) {
    Settings::values.custom_layout = true;
    if (is_top_screen) {
        Settings::values.custom_top_left = left;
        Settings::values.custom_top_top = top;
        Settings::values.custom_top_right = right;
        Settings::values.custom_top_bottom = bottom;

        if (NativeLibrary::IsPortrait()) {
            Config::Set(Config::PORTRAIT_TOP_LEFT, left);
            Config::Set(Config::PORTRAIT_TOP_TOP, top);
            Config::Set(Config::PORTRAIT_TOP_RIGHT, right);
            Config::Set(Config::PORTRAIT_TOP_BOTTOM, bottom);
            Config::Set(Config::PORTRAIT_CUSTOM_LAYOUT, true);
        } else {
            Config::Set(Config::LANDSCAPE_TOP_LEFT, left);
            Config::Set(Config::LANDSCAPE_TOP_TOP, top);
            Config::Set(Config::LANDSCAPE_TOP_RIGHT, right);
            Config::Set(Config::LANDSCAPE_TOP_BOTTOM, bottom);
            Config::Set(Config::LANDSCAPE_CUSTOM_LAYOUT, true);
        }
    } else {
        Settings::values.custom_bottom_left = left;
        Settings::values.custom_bottom_top = top;
        Settings::values.custom_bottom_right = right;
        Settings::values.custom_bottom_bottom = bottom;

        if (NativeLibrary::IsPortrait()) {
            Config::Set(Config::PORTRAIT_BOTTOM_LEFT, left);
            Config::Set(Config::PORTRAIT_BOTTOM_TOP, top);
            Config::Set(Config::PORTRAIT_BOTTOM_RIGHT, right);
            Config::Set(Config::PORTRAIT_BOTTOM_BOTTOM, bottom);
            Config::Set(Config::PORTRAIT_CUSTOM_LAYOUT, true);
        } else {
            Config::Set(Config::LANDSCAPE_BOTTOM_LEFT, left);
            Config::Set(Config::LANDSCAPE_BOTTOM_TOP, top);
            Config::Set(Config::LANDSCAPE_BOTTOM_RIGHT, right);
            Config::Set(Config::LANDSCAPE_BOTTOM_BOTTOM, bottom);
            Config::Set(Config::LANDSCAPE_CUSTOM_LAYOUT, true);
        }
    }
    s_render_window->UpdateLayout();
}

JNIEXPORT jobject JNICALL Java_org_cara_emu_NativeLibrary_getCustomLayout(JNIEnv* env, jclass obj,
                                                                           jboolean is_top_screen) {
    int left, top, right, bottom;
    if (is_top_screen) {
        left = Settings::values.custom_top_left;
        top = Settings::values.custom_top_top;
        right = Settings::values.custom_top_right;
        bottom = Settings::values.custom_top_bottom;
    } else {
        left = Settings::values.custom_bottom_left;
        top = Settings::values.custom_bottom_top;
        right = Settings::values.custom_bottom_right;
        bottom = Settings::values.custom_bottom_bottom;
    }
    return JniHelper::RectObject(left, top, right, bottom);
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_Screenshot(JNIEnv* env, jclass obj,
                                                                   jobject listener) {
    if (VideoCore::g_screenshot_complete_callback) {
        return;
    }
    jobject listener_ref = env->NewGlobalRef(listener);
    VideoCore::g_screenshot_complete_callback = [listener_ref](u32 width, u32 height,
                                                               const std::vector<u32>& pixels) {
        JNIEnv* env = JniHelper::GetEnvForThread();
        jclass clazz = env->GetObjectClass(listener_ref);
        jmethodID method = env->GetMethodID(clazz, "OnScreenshotComplete", "(II[I)V");
        jintArray array = JniHelper::Wrap(pixels);
        env->CallVoidMethod(listener_ref, method, (jint)width, (jint)height, array);
        env->DeleteLocalRef(array);
        env->DeleteLocalRef(clazz);
        env->DeleteGlobalRef(listener_ref);
    };
}

JNIEXPORT jintArray JNICALL Java_org_cara_emu_NativeLibrary_searchMemory(
    JNIEnv* env, jclass obj, jint start_addr, jint stop_addr, jint value_type, jint search_type,
    jint scan_type, jint value) {
    return searchMemoryRegion(start_addr, stop_addr, value_type, search_type, scan_type, value);
}

JNIEXPORT jintArray JNICALL Java_org_cara_emu_NativeLibrary_getSearchResults(JNIEnv* env,
                                                                              jclass obj) {
    return getSearchResults();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_resetSearchResults(JNIEnv* env,
                                                                           jclass obj) {
    resetSearchResults();
}

JNIEXPORT jintArray JNICALL Java_org_cara_emu_NativeLibrary_loadPageTable(JNIEnv* env,
                                                                           jclass obj) {
    u32 start_addr = 0;
    u32 mem_size = 0;
    std::vector<u32> pages;
    Core::System& system{Core::System::GetInstance()};
    auto pagetable = system.Memory().GetCurrentPageTable();

    for (u32 i = 0; i < pagetable->GetPointerArray().size(); ++i) {
        auto p = pagetable->pointers[i];
        if (p != nullptr) {
            u32 addr = i << Memory::PAGE_BITS;
            if ((start_addr + mem_size) != addr) {
                if (mem_size > 0) {
                    pages.push_back(start_addr);
                    pages.push_back(mem_size);
                    mem_size = 0;
                }
                start_addr = addr;
            }
            mem_size += Memory::PAGE_SIZE;
        }
    }

    return JniHelper::Wrap(pages);
}

JNIEXPORT jbyteArray JNICALL Java_org_cara_emu_NativeLibrary_loadPage(JNIEnv* env, jclass obj,
                                                                       jint index) {
    Core::System& system{Core::System::GetInstance()};
    auto p = system.Memory().GetCurrentPageTable()->pointers[index];
    if (p != nullptr) {
        return JniHelper::Wrap(p, Memory::PAGE_SIZE);
    } else {
        return nullptr;
    }
}

JNIEXPORT jint JNICALL Java_org_cara_emu_NativeLibrary_readMemory(JNIEnv* env, jclass obj,
                                                                   jint jAddr, jint valueType) {
    u32 addr = static_cast<u32>(jAddr);
    u32 index = addr >> Memory::PAGE_BITS;
    u32 offset = addr & Memory::PAGE_MASK;
    Core::System& system{Core::System::GetInstance()};
    auto p = system.Memory().GetCurrentPageTable()->pointers[index];
    if (p != nullptr) {
        if (valueType == 0) {
            return *reinterpret_cast<u32*>(p + offset);
        } else if (valueType == 1) {
            return *reinterpret_cast<u16*>(p + offset);
        } else if (valueType == 2) {
            return *reinterpret_cast<u8*>(p + offset);
        }
    }
    return 0;
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_writeMemory(JNIEnv* env, jclass obj,
                                                                    jint jAddr, jint valueType,
                                                                    jint value) {
    u32 addr = static_cast<u32>(jAddr);
    u32 index = addr >> Memory::PAGE_BITS;
    u32 offset = addr & Memory::PAGE_MASK;
    Core::System& system{Core::System::GetInstance()};
    auto p = system.Memory().GetCurrentPageTable()->pointers[index];
    if (p != nullptr) {
        if (valueType == 0) {
            *reinterpret_cast<u32*>(p + offset) = static_cast<u32>(value);
        } else if (valueType == 1) {
            *reinterpret_cast<u16*>(p + offset) = static_cast<u16>(value);
        } else if (valueType == 2) {
            *reinterpret_cast<u8*>(p + offset) = static_cast<u8>(value);
        }
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_reloadCheatCode(JNIEnv* env, jclass obj) {
    Core::System& system{Core::System::GetInstance()};
    system.CheatEngine().ReloadCheatFile();
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_loadAmiibo(JNIEnv* env, jclass obj,
                                                                   jstring jPath) {
    Core::System& system{Core::System::GetInstance()};
    Service::SM::ServiceManager& sm = system.ServiceManager();
    auto nfc = sm.GetService<Service::NFC::Module::Interface>("nfc:u");
    if (nfc) {
        nfc->LoadAmiibo(JniHelper::Unwrap(jPath));
    }
}

JNIEXPORT void JNICALL Java_org_cara_emu_NativeLibrary_ResetCamera(JNIEnv* env, jclass obj) {
    Settings::Apply();
}

JNIEXPORT jstring JNICALL Java_org_cara_emu_NativeLibrary_GetAppId(JNIEnv* env, jclass obj,
                                                                    jstring jPath) {
    return JniHelper::Wrap(GetGameInfo(JniHelper::Unwrap(jPath)).strid);
}

JNIEXPORT jstring JNICALL Java_org_cara_emu_NativeLibrary_GetAppTitle(JNIEnv* env, jclass obj,
                                                                       jstring jPath) {
    return JniHelper::Wrap(GetGameInfo(JniHelper::Unwrap(jPath)).name);
}

JNIEXPORT jbyteArray JNICALL Java_org_cara_emu_NativeLibrary_GetAppIcon(JNIEnv* env, jclass obj,
                                                                         jstring jPath) {
    auto& icon = GetGameInfo(JniHelper::Unwrap(jPath)).icon;
    return JniHelper::Wrap(reinterpret_cast<const u8*>(icon.data()), icon.size() * 2);
}

JNIEXPORT jint JNICALL Java_org_cara_emu_NativeLibrary_GetAppRegion(JNIEnv* env, jclass obj,
                                                                     jstring jPath) {
    auto& regions = GetGameInfo(JniHelper::Unwrap(jPath)).regions;
    return regions.size() == 7 ? 7 : static_cast<jint>(regions[0]);
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_NativeLibrary_IsAppExecutable(JNIEnv* env, jclass obj,
                                                                            jstring jPath) {
    return GetGameInfo(JniHelper::Unwrap(jPath)).executable;
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_NativeLibrary_IsAppVisible(JNIEnv* env, jclass obj,
                                                                         jstring jPath) {
    return GetGameInfo(JniHelper::Unwrap(jPath)).icon.size() > 0;
}

JNIEXPORT jstring JNICALL Java_org_cara_emu_utils_TranslateHelper_GoogleTranslateToken(
    JNIEnv* env, jclass clazz, jstring jText) {
    u32 ttk0 = 444129;
    u32 ttk1 = 803085091;
    u32 mask0[] = {'+', '-', 'a', '^', '+', 6};
    u32 mask1[] = {'+', '-', 3, '^', '+', 'b', '+', '-', 'f'};
    std::vector<u32> d;

    jclass stringClass = env->GetObjectClass(jText);
    jmethodID lengthID = env->GetMethodID(stringClass, "length", "()I");
    jmethodID codePointAtID = env->GetMethodID(stringClass, "codePointAt", "(I)I");
    int length = env->CallIntMethod(jText, lengthID);

    auto GoogleTranslateRL = [](u32 a, const u32* b, u32 size) -> u32 {
        for (u32 c = 0; c < size - 2; c += 3) {
            u32 d = b[c + 2];
            if (d >= 'a') {
                d -= 87;
            }
            d = '+' == b[c + 1] ? a >> d : a << d;
            a = '+' == b[c] ? a + d : a ^ d;
        }
        return a;
    };

    for (u32 f = 0; f < length; f++) {
        u32 g = env->CallIntMethod(jText, codePointAtID, (jint)f);
        if (128 > g) {
            d.push_back(g);
        } else {
            if (2048 > g) {
                d.push_back(g >> 6 | 192);
            } else {
                u32 gg = 0;
                if (f + 1 < length) {
                    gg = env->CallIntMethod(jText, codePointAtID, (jint)f + 1);
                }
                if (55296 == (g & 64512) && f + 1 < length && 56320 == (gg & 64512)) {
                    g = 65536 + ((g & 1023) << 10) + (gg & 1023);
                    d.push_back(g >> 18 | 240);
                    d.push_back(g >> 12 & 63 | 128);
                } else {
                    d.push_back(g >> 12 | 224);
                }
                d.push_back(g >> 6 & 63 | 128);
            }
            d.push_back(g & 63 | 128);
        }
    }
    u32 aa = ttk0;
    for (u32 e = 0; e < d.size(); e++) {
        aa += d[e];
        aa = GoogleTranslateRL(aa, mask0, 6);
    }
    aa = GoogleTranslateRL(aa, mask1, 9);
    aa ^= ttk1;
    if (0 > aa) {
        aa = (aa & 2147483647) + 2147483648;
    }
    aa %= 1000000;

    env->DeleteLocalRef(stringClass);
    return JniHelper::Wrap(fmt::format("{}.{}", aa, aa ^ ttk0));
}

JNIEXPORT jint JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlayCreateRoom(
    JNIEnv* env, jclass clazz, jstring ipaddress, jint port, jstring username) {
    return static_cast<jint>(
        NetPlayCreateRoom(JniHelper::Unwrap(ipaddress), port, JniHelper::Unwrap(username)));
}

JNIEXPORT jint JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlayJoinRoom(
    JNIEnv* env, jclass clazz, jstring ipaddress, jint port, jstring username) {
    return static_cast<jint>(
        NetPlayJoinRoom(JniHelper::Unwrap(ipaddress), port, JniHelper::Unwrap(username)));
}

JNIEXPORT jobjectArray JNICALL
Java_org_cara_emu_utils_NetPlayManager_NetPlayRoomInfo(JNIEnv* env, jclass clazz) {
    return JniHelper::Wrap(NetPlayRoomInfo());
}

JNIEXPORT jboolean JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlayIsJoined(JNIEnv* env,
                                                                                   jclass clazz) {
    return NetPlayIsJoined();
}

JNIEXPORT jboolean JNICALL
Java_org_cara_emu_utils_NetPlayManager_NetPlayIsHostedRoom(JNIEnv* env, jclass clazz) {
    return NetPlayIsHostedRoom();
}

JNIEXPORT void JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlaySendMessage(JNIEnv* env,
                                                                                  jclass clazz,
                                                                                  jstring msg) {
    NetPlaySendMessage(JniHelper::Unwrap(msg));
}

JNIEXPORT void JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlayKickUser(JNIEnv* env,
                                                                               jclass clazz,
                                                                               jstring username) {
    NetPlayKickUser(JniHelper::Unwrap(username));
}

JNIEXPORT void JNICALL Java_org_cara_emu_utils_NetPlayManager_NetPlayLeaveRoom(JNIEnv* env,
                                                                                jclass clazz) {
    NetPlayLeaveRoom();
}

JNIEXPORT jstring JNICALL
Java_org_cara_emu_utils_NetPlayManager_NetPlayGetConsoleId(JNIEnv* env, jclass clazz) {
    return JniHelper::Wrap(NetPlayGetConsoleId());
}

#ifdef __cplusplus
}
#endif
