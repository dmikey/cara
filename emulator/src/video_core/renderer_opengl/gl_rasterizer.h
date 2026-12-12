// Copyright 2015 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <optional>
#include <unordered_set>
#include "video_core/renderer_opengl/gl_nearest_borrow_plan.h"
#include <vector>
#include <glad/glad.h>
#include "common/bit_field.h"
#include "common/common_types.h"
#include "common/vector_math.h"
#include "core/hw/gpu.h"
#include "video_core/pica_state.h"
#include "video_core/pica_types.h"
#include "video_core/rasterizer_interface.h"
#include "video_core/regs_framebuffer.h"
#include "video_core/regs_lighting.h"
#include "video_core/regs_rasterizer.h"
#include "video_core/regs_texturing.h"
#include "video_core/renderer_opengl/gl_rasterizer_cache.h"
#include "video_core/renderer_opengl/gl_resource_manager.h"
#include "video_core/renderer_opengl/gl_shader_manager.h"
#include "video_core/renderer_opengl/gl_state.h"
#include "video_core/renderer_opengl/gl_vertex_source_map.h"
#include "video_core/renderer_opengl/gl_vertex_index_cache.h"
#include "video_core/renderer_opengl/gl_vertex_upload_bank.h"
#include "video_core/renderer_opengl/gl_packed_pool_observer.h"
#include "video_core/renderer_opengl/gl_shared_vertex_shadow.h"
#include "video_core/renderer_opengl/gl_vertex_input_layout.h"
#include "video_core/renderer_opengl/gl_stream_buffer.h"
#include "video_core/renderer_opengl/pica_to_gl.h"
#include "video_core/shader/shader.h"
#include "video_core/renderer_opengl/gl_software_batch_policy.h"

namespace OpenGL {

class RasterizerOpenGL : public VideoCore::RasterizerInterface {
    friend struct LUTResidencyTestAccess;
    const bool shader_census;
    std::unordered_set<u32> shader_census_drawn_programs;
public:
    RasterizerOpenGL();
    ~RasterizerOpenGL() override;
    bool RunUniformReuseSelfTest(std::string& error);
    bool RunSoftwareBatchVisibilitySelfTest(std::string& error);
    bool RunLUTEffectiveChangeSelfTest(std::string& error);
    bool RunSurfaceCoherenceSelfTest(std::string& error) { return res_cache.RunSmallWriteSelfTest(error); }
    bool RunNativeRGBA8RemapSelfTest(std::string& error) { return res_cache.RunNativeRGBA8RemapSelfTest(error); }
    bool RunNativeShaderCopySelfTest(std::string& error) { return res_cache.RunNativeShaderCopySelfTest(error); }
    bool RunNativeRequiredCopySelfTest(std::string& error) { return res_cache.RunNativeRequiredCopySelfTest(error); }
    struct NativeNearestBorrowStats {
        u64 attempts=0, prepared_rejections=0, state_rejections=0, plan_rejections=0,
            cache_rejections=0, late_rejections=0, baseline_restarts=0, borrowed_draws=0, barriers=0;
    };
    static bool NativeNearestBorrowEnabled();
    const NativeNearestBorrowStats& NativeNearestBorrowCounters() const { return native_borrow_stats; }
    bool NativeNearestBorrowAvailable() const { return GLAD_GL_NV_texture_barrier && glTextureBarrierNV; }
    u64 NativeCopyTexSurfaceCopyCalls() const { return res_cache.NativeCopyTexSurfaceCopyCalls(); }
    u64 NativeShaderSurfaceCopyCalls() const { return res_cache.NativeShaderSurfaceCopyCalls(); }

    void AddTriangle(const Pica::Shader::OutputVertex& v0, const Pica::Shader::OutputVertex& v1,
                     const Pica::Shader::OutputVertex& v2) override;
    void DrawTriangles() override;
    void BeginPicaCommandList() override;
    void PrePicaRegisterWrite(u32 id, u32 value, u32 mask) override;
    void EndPicaCommandList() override;
    void FlushDeferredDraws() override;
    void NotifyPicaRegisterChanged(u32 id) override;
    void FlushAll() override;
    void FlushRegion(PAddr addr, u32 size) override;
    void InvalidateRegion(PAddr addr, u32 size) override;
    void FlushAndInvalidateRegion(PAddr addr, u32 size) override;
    bool AccelerateDisplayTransfer(const GPU::Regs::DisplayTransferConfig& config) override;
    bool AccelerateTextureCopy(const GPU::Regs::DisplayTransferConfig& config) override;
    bool AccelerateFill(const GPU::Regs::MemoryFillConfig& config) override;
    bool AccelerateDisplay(const GPU::Regs::FramebufferConfig& config, PAddr framebuffer_addr,
                           u32 pixel_stride, ScreenInfo& screen_info) override;
    bool AccelerateDrawBatch(bool is_indexed) override;
    void CheckForConfigChanges() override;
    void OnFrameUpdate() override;

    void BindFramebufferColor(OpenGLState& state, const Surface& surface);
#ifdef CARA_ANDROID_GLES_ATLAS
    bool TryBindColorFillFramebuffer(OpenGLState& state, const Surface& surface);
#endif

    void BindFramebufferDepthStencil(OpenGLState& state, const Surface& surface);
    void BindFramebufferDepth(OpenGLState& state, const Surface& surface);

private:
    struct SamplerInfo {
        using TextureConfig = Pica::TexturingRegs::TextureConfig;

        OGLSampler sampler;

        /// Creates the sampler object, initializing its state so that it's in sync with the
        /// SamplerInfo struct.
        void Create();
        /// Syncs the sampler object with the config, updating any necessary state.
        void SyncWithConfig(const TextureConfig& config);

        bool NativeNearestCompatible() const {
            return mag_filter==TextureConfig::Nearest && min_filter==TextureConfig::Nearest &&
                mip_filter==TextureConfig::Nearest && wrap_s==TextureConfig::ClampToEdge &&
                wrap_t==TextureConfig::ClampToEdge && lod_min==0 && lod_max==0 && lod_bias==0;
        }
    private:
        TextureConfig::TextureFilter mag_filter;
        TextureConfig::TextureFilter min_filter;
        TextureConfig::TextureFilter mip_filter;
        TextureConfig::WrapMode wrap_s;
        TextureConfig::WrapMode wrap_t;
        u32 border_color;
        u32 lod_min;
        u32 lod_max;
        s32 lod_bias;
    };

    /// Structure that the hardware rendered vertices are composed of
    struct HardwareVertex {
        HardwareVertex() = default;
        HardwareVertex(const Pica::Shader::OutputVertex& v, bool flip_quaternion) {
            position[0] = v.pos.x.ToFloat32();
            position[1] = v.pos.y.ToFloat32();
            position[2] = v.pos.z.ToFloat32();
            position[3] = v.pos.w.ToFloat32();
            color[0] = v.color.x.ToFloat32();
            color[1] = v.color.y.ToFloat32();
            color[2] = v.color.z.ToFloat32();
            color[3] = v.color.w.ToFloat32();
            tex_coord0[0] = v.tc0.x.ToFloat32();
            tex_coord0[1] = v.tc0.y.ToFloat32();
            tex_coord1[0] = v.tc1.x.ToFloat32();
            tex_coord1[1] = v.tc1.y.ToFloat32();
            tex_coord2[0] = v.tc2.x.ToFloat32();
            tex_coord2[1] = v.tc2.y.ToFloat32();
            tex_coord0_w = v.tc0_w.ToFloat32();
            normquat[0] = v.quat.x.ToFloat32();
            normquat[1] = v.quat.y.ToFloat32();
            normquat[2] = v.quat.z.ToFloat32();
            normquat[3] = v.quat.w.ToFloat32();
            view[0] = v.view.x.ToFloat32();
            view[1] = v.view.y.ToFloat32();
            view[2] = v.view.z.ToFloat32();

            if (flip_quaternion) {
                for (float& x : normquat) {
                    x = -x;
                }
            }
        }

        GLvec4 position;
        GLvec4 color;
        GLvec2 tex_coord0;
        GLvec2 tex_coord1;
        GLvec2 tex_coord2;
        GLfloat tex_coord0_w;
        GLvec4 normquat;
        GLvec3 view;
    };

    /// Syncs entire status to match PICA registers
    void SyncEntireState();

    /// Syncs the clip enabled status to match the PICA register
    void SyncClipEnabled();

    /// Syncs the clip coefficients to match the PICA register
    void SyncClipCoef();

    /// Sets the OpenGL shader in accordance with the current PICA register state
    void SetShader();

    /// Syncs the cull mode to match the PICA register
    void SyncCullMode();

    /// Syncs the depth scale to match the PICA register
    void SyncDepthScale();

    /// Syncs the depth offset to match the PICA register
    void SyncDepthOffset();

    /// Syncs the blend enabled status to match the PICA register
    void SyncBlendEnabled();

    /// Syncs the blend functions to match the PICA register
    void SyncBlendFuncs();

    /// Syncs the blend color to match the PICA register
    void SyncBlendColor();

    /// Syncs the fog states to match the PICA register
    void SyncFogColor();

    /// Syncs the fog lut data to match the PICA register
    void SyncFogLutData() override;

    /// Sync the procedural texture noise configuration to match the PICA register
    void SyncProcTexNoise();

    /// Sync the procedural texture bias configuration to match the PICA register
    void SyncProcTexBias();

    /// Sync proctex lut data
    void SyncProcTexLutData() override;

    /// Syncs the alpha test states to match the PICA register
    void SyncAlphaTest();

    /// Syncs the logic op states to match the PICA register
    void SyncLogicOp();

    /// Syncs the color write mask to match the PICA register state
    void SyncColorWriteMask();

    /// Syncs the stencil write mask to match the PICA register state
    void SyncStencilWriteMask();

    /// Syncs the depth write mask to match the PICA register state
    void SyncDepthWriteMask();

    /// Syncs the stencil test states to match the PICA register
    void SyncStencilTest();

    /// Syncs the depth test states to match the PICA register
    void SyncDepthTest();

    /// Syncs the TEV combiner color buffer to match the PICA register
    void SyncCombinerColor();

    /// Syncs the TEV constant color to match the PICA register
    void SyncTevConstColor(int tev_index, const Pica::TexturingRegs::TevStageConfig& tev_stage);

    /// Syncs the lighting global ambient color to match the PICA register
    void SyncGlobalAmbient();

    /// sync the lighting lut scale
    void SyncLightingLutScale();

    /// sync the lighting lut data
    void SyncLightingLutData() override;

    /// Syncs the specified light's specular 0 color to match the PICA register
    void SyncLightSpecular0(int light_index);

    /// Syncs the specified light's specular 1 color to match the PICA register
    void SyncLightSpecular1(int light_index);

    /// Syncs the specified light's diffuse color to match the PICA register
    void SyncLightDiffuse(int light_index);

    /// Syncs the specified light's ambient color to match the PICA register
    void SyncLightAmbient(int light_index);

    /// Syncs the specified light's position to match the PICA register
    void SyncLightPosition(int light_index);

    /// Syncs the specified spot light direcition to match the PICA register
    void SyncLightSpotDirection(int light_index);

    /// Syncs the specified light's distance attenuation bias to match the PICA register
    void SyncLightDistanceAttenuationBias(int light_index);

    /// Syncs the specified light's distance attenuation scale to match the PICA register
    void SyncLightDistanceAttenuationScale(int light_index);

    /// Syncs the shadow rendering bias to match the PICA register
    void SyncShadowBias();

    /// Syncs the shadow texture bias to match the PICA register
    void SyncShadowTextureBias();

    /// Syncs and uploads the lighting, fog and proctex LUTs
    void SyncAndUploadLUTs();
    void SyncAndUploadLUTsLF(bool uses_lighting = true, bool uses_fog = true);

    /// Upload the uniform blocks to the uniform buffer object
    void UploadUniforms(bool accelerate_draw);

    /// Generic draw function for DrawTriangles and AccelerateDrawBatch
    bool Draw(bool accelerate, bool is_indexed);
    void TraceSoftwareBatchVisibilityFBO(const char* stage,GLuint selected_color=0,GLuint selected_depth=0);
    std::uint64_t software_visibility_oracle_trace_sequence=0;
    u32 software_visibility_first_gl_error=0,software_visibility_first_query_error=0;
    void FlushSoftwareBatch(SoftwareBatching::Reason reason, bool plan_boundary=true);
    bool SoftwareBatchResourcesSafe(bool include_vertex_inputs, bool indexed);
    SoftwareBatching::Planner software_batch_planner;
    // Unknown callers remain conservative; prehooks record the request mode.
    bool software_batch_input_guard_required=true,software_batch_input_indexed=true;
    SoftwareBatching::FramebufferVisibility software_framebuffer_visibility;
    bool software_census_submission_succeeded=false;
    bool software_batch_flushing=false,software_batch_draw_safe=false,software_has_deferred=false;
    bool software_census_after_draw=false;
    std::uint64_t software_vertices_since_request=0,software_completed_requests=0;

    /// Internal implementation for AccelerateDrawBatch
    bool AccelerateDrawBatchInternal(bool is_indexed);

    struct VertexArrayInfo {
        u32 vs_input_index_min;
        u32 vs_input_index_max;
        u32 vs_input_size;
    };

    /// Retrieve the range and the size of the input vertex
    VertexArrayInfo AnalyzeVertexArray(bool is_indexed);

    /// Setup vertex array for AccelerateDrawBatch
    void SetupVertexArray(u8* array_ptr, GLintptr buffer_offset, GLuint vs_input_index_min,
                          GLuint vs_input_index_max);

    NativeNearestBorrowStats native_borrow_stats{};

    /// Setup vertex shader for AccelerateDrawBatch
    bool SetupVertexShader();

    /// Setup geometry shader for AccelerateDrawBatch
    bool SetupGeometryShader();
#ifdef CARA_IOS_GLES
    bool PrepareIOSVertices(bool is_indexed);
    bool CaptureNativeNearestBorrow(bool indexed);
    bool NativeNearestBorrowDrawStateSafe() const;
    bool BeforeNativeNearestBorrowDraw();
    u64 native_borrow_input_epoch=0, native_borrow_pica_epoch=0, native_borrow_capture_input_epoch=0, native_borrow_capture_pica_epoch=0;
    NearestBorrow::Inputs native_borrow_inputs{};
    bool native_borrow_prepared=false, native_borrow_fragment_selected=false, native_borrow_restart=false;
    std::optional<RasterizerCacheOpenGL::NearestBorrowLease> native_borrow_lease;

    OGLTexture ios_vertex_fallback_texture;
    OGLTexture ios_vertex_index_fallback_texture;
    IOSVertexSourceMap ios_vertex_source_map;
    std::vector<u16> ios_vertex_input_indices;
    unsigned ios_indexed_vertex_inputs = 0;
    u16 ios_vertex_input_mask = 0xffff;
    bool ios_direct_vertex_reuse = false;
    bool ios_lit_pair_vertex_reuse = false;
    bool ios_feedback_vertex_reuse = false;
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    bool PrepareIOSComputeRaw(bool indexed);
    void DispatchIOSComputeRaw();
    bool ios_compute_raw=false;
    ShaderProgramManager::ComputeRawProgram ios_compute_program{};
    struct ComputeRawOutput { OGLTexture texture;bool used=false; };
    std::array<ComputeRawOutput,2> ios_compute_outputs;
    unsigned ios_compute_next=0,ios_compute_slot=0;
    u64 ios_compute_dispatches=0,ios_compute_sources=0,ios_compute_corners=0;
    u64 ios_compute_war_barriers=0,ios_compute_allocations=0;
    u64 ios_compute_attempts=0,ios_compute_declines=0,ios_compute_eligible=0;
    u64 ios_compute_program_misses=0,ios_compute_gather_fallbacks=0;
    void ReportIOSComputeRaw(const char* phase,u32 frame) const;
#endif
    u32 ios_vertex_input_span = 0;
    OGLBuffer ios_feedback_buffer;
    OGLTexture ios_feedback_texture;
    OGLBuffer ios_vertex_element_fallback;
    struct IOSLayoutUniform {
        GLint location = -1;
        bool initialized = false;
        std::array<std::array<GLint,4>,16> values{};
    };
    bool ios_reuse_layout_uniforms = false;
    std::unordered_map<GLuint,IOSLayoutUniform> ios_layout_uniforms;
    std::array<std::array<GLint,4>,16> ios_packed_layout{};
    bool PrepareIOSPackedVertices(const IOSVertexInputLayout& layout);
    PackedPoolObserver::Token packed_pool_observation;
    void FinishPackedPoolObservation();
    u32 ios_vertex_input_records = 0;
    GLint ios_vertex_max_texture_size = 0;
    struct IOSVertexUpload {
        OGLTexture texture;
        OGLTexture indices;
        OGLBuffer elements;
        // Exact CPU shadows permit skipping writes without relying on RAM dirty
        // tracking or hash collision assumptions. Released with the pool entry.
        SharedVertexShadow input_shadow;
        IndexPayloadReuse::Shadow index_shadow;
        IndexPayloadReuse::Shadow elements_shadow;
        unsigned rows = 0;
    };
    using IOSVertexFrameUploads = IOSVertexUploadBank::Bank<IOSVertexUpload>;
    static_assert(sizeof(GLvec4) == 16 && sizeof(u16) == 2);
    std::array<IOSVertexFrameUploads, 3> ios_vertex_frame_uploads;
    unsigned ios_vertex_upload_frame = ~0u;
    size_t ios_vertex_upload_index = 0;
    std::vector<u32> ios_triangle_indices;
    static_assert(IOS_VERTEX_INPUT_WIDTH == 128, "Index cache row alignment must match the shader");
    IOSVertexIndexCache ios_vertex_index_cache{32 * 1024 * 1024, 2048, IndexPayloadReuse::Enabled()};
    const IOSVertexIndexCache::Data* ios_cached_index_data = nullptr;
    const std::vector<u32>& IOSTriangles() const {
        return ios_cached_index_data ? ios_cached_index_data->triangles : ios_triangle_indices;
    }
    const std::vector<u16>& IOSInputIndices() const {
        return ios_cached_index_data && ios_indexed_vertex_inputs == 2 ?
            ios_cached_index_data->packed : ios_vertex_input_indices;
    }
    std::vector<GLvec4> ios_vertex_inputs;
    // Only a successfully materialized packed draw uses this byte span. Its
    // allocation remains reusable between draws; the logical span may shrink.
    std::unique_ptr<u8[]> packed_staging;
    size_t packed_staging_capacity = 0;
    size_t packed_staging_bytes = 0;
    // Immutable CPU snapshot only; never reserves a GPU upload-pool owner.
    std::shared_ptr<const std::vector<u8>> ios_packed_snapshot_lease;
    const u8* IOSVertexInputData() const {
        if (packed_staging_bytes) return packed_staging.get();
        return ios_packed_snapshot_lease ? ios_packed_snapshot_lease->data() :
            reinterpret_cast<const u8*>(ios_vertex_inputs.data());
    }
    size_t IOSVertexInputBytes() const {
        if (packed_staging_bytes) return packed_staging_bytes;
        return ios_packed_snapshot_lease ? ios_packed_snapshot_lease->size() :
            ios_vertex_inputs.size()*sizeof(GLvec4);
    }
#endif

    OpenGLState state;

    RasterizerCacheOpenGL res_cache;

    std::vector<HardwareVertex> vertex_batch;

    bool is_mali_gpu;

    bool shader_dirty;
    bool fragment_uses_lighting_quaternion = true;
    UnusedQuaternion::Policy unused_quaternion_policy{};
    bool unused_quaternion_fragment_no_read = false;

    struct {
        UniformData data;
        bool dirty;

        UniformLightData light_data;
        bool light_dirty;

        std::array<bool, Pica::LightingRegs::NumLightingSampler> lighting_lut_dirty;
        bool lighting_lut_dirty_any;
        bool fog_lut_dirty;
        bool proctex_noise_lut_dirty;
        bool proctex_color_map_dirty;
        bool proctex_alpha_map_dirty;
        bool proctex_lut_dirty;
        bool proctex_diff_lut_dirty;
    } uniform_block_data{};

#ifdef CARA_IOS_GLES
    std::optional<ShaderProgramManager::RuntimeTevWords> runtime_tev_words;
#endif
    std::unique_ptr<ShaderProgramManager> shader_program_manager;

    // clean surface/shader cache
    constexpr static u32 CLEAN_FRAME_INTERVAL = 60 * 60;
    u32 last_clean_frame = 0;

    // They shall be big enough for about one frame.
    static constexpr std::size_t VERTEX_BUFFER_SIZE = 16 * 1024 * 1024;
    static constexpr std::size_t INDEX_BUFFER_SIZE = 4 * 1024 * 1024;
    static constexpr std::size_t UNIFORM_BUFFER_SIZE = 4 * 1024 * 1024;
    static constexpr std::size_t TEXTURE_BUFFER_SIZE = 4 * 1024 * 1024;

    OGLVertexArray sw_vao; // VAO for software shader draw
    OGLVertexArray hw_vao; // VAO for hardware shader / accelerate draw
    std::array<bool, 16> hw_vao_enabled_attributes{};

    // A GLuint may be reused after Surface destruction. Weak control-block identity
    // distinguishes allocation lifetimes without retaining cache surfaces/textures.
    static bool SameFramebufferSurface(const std::weak_ptr<CachedSurface>& previous,
                                       const Surface& surface) {
        return !previous.owner_before(surface) && !surface.owner_before(previous);
    }
    void DiscardExpiredFramebufferAttachments(); // framebuffer must already be bound
#ifdef CARA_ANDROID_GLES_ATLAS
    GLuint BindDepthOnlyFramebuffer(const Surface& depth);
    void ClearDepthOnlyFramebuffer();
    GLuint BindCachedDrawFramebuffer(const Surface& color, const Surface& depth, bool stencil);
    void ClearDrawFramebufferCache();
    struct DrawFramebufferEntry {
        OGLFramebuffer framebuffer;
        std::weak_ptr<CachedSurface> color;
        std::weak_ptr<CachedSurface> depth;
        GLuint color_name{};
        GLuint depth_name{};
        bool stencil{};
    };
    std::array<DrawFramebufferEntry, 8> draw_framebuffers;
    std::size_t next_draw_framebuffer{};
#endif
    struct {
        std::weak_ptr<CachedSurface> color_surface;
        std::weak_ptr<CachedSurface> depth_surface;
        bool depth_stencil;
        GLuint color_attachment;
        GLuint depth_attachment;
        u32 color_width;
        u32 color_height;
        u32 depth_width;
        u32 depth_height;
    } framebuffer_info{};

    std::array<SamplerInfo, 3> texture_samplers;
    OGLStreamBuffer vertex_buffer;
    OGLStreamBuffer uniform_buffer;
    OGLStreamBuffer index_buffer;
    OGLStreamBuffer texture_buffer;
    OGLStreamBuffer texture_lf_buffer;
    OGLFramebuffer framebuffer;
#ifdef CARA_ANDROID_GLES_ATLAS
    // One fixed color-clear target, not a per-surface/pair FBO pool. Weak
    // allocation identity protects against reuse of a deleted numeric name.
    OGLFramebuffer depth_only_framebuffer;
    std::weak_ptr<CachedSurface> depth_only_surface;
    GLuint depth_only_attachment{};
    bool depth_only_announced{};
    OGLFramebuffer color_fill_framebuffer;
    std::weak_ptr<CachedSurface> color_fill_surface;
    GLuint color_fill_attachment{};
    bool color_fill_announced{};
#endif

    GLint uniform_buffer_alignment;
    VSUniformData previous_vs_uniforms{};
    bool previous_vs_uniforms_valid = false;
    std::size_t uniform_size_aligned_vs;
    std::size_t uniform_size_aligned_fs;
    std::size_t uniform_size_aligned_light;

    SamplerInfo texture_cube_sampler;

    OGLTexture texture_null;
#ifdef CARA_IOS_GLES
    std::vector<u8> lighting_lut_image;
    struct LightingLUTResidency;
    std::unique_ptr<LightingLUTResidency> lighting_lut_residency;
#ifdef CARA_ANDROID_GLES_ATLAS
    struct LightingLUTUnpackStream;
    std::unique_ptr<LightingLUTUnpackStream> lighting_lut_unpack_stream;
#endif
#endif
#ifdef CARA_ANDROID_GLES_ATLAS
    static constexpr size_t LightingTextureBatchSize = 32;
    std::array<OGLTexture, LightingTextureBatchSize> lighting_texture_batch;
    size_t next_lighting_texture = LightingTextureBatchSize;
    OGLTexture lighting_texture_generation;
#endif
    OGLTexture texture_buffer_lut_lf;
    OGLTexture texture_buffer_lut_rg;
    OGLTexture texture_buffer_lut_rgba;

    std::array<std::array<GLvec2, 256>, Pica::LightingRegs::NumLightingSampler> lighting_lut_data{};
    std::array<GLvec2, 128> fog_lut_data{};
    std::array<GLvec2, 128> proctex_noise_lut_data{};
    std::array<GLvec2, 128> proctex_color_map_data{};
    std::array<GLvec2, 128> proctex_alpha_map_data{};
    std::array<GLvec4, 256> proctex_lut_data{};
    std::array<GLvec4, 256> proctex_diff_lut_data{};
};

} // namespace OpenGL
