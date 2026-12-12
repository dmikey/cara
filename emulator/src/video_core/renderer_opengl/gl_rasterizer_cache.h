// Copyright 2015 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include "video_core/renderer_opengl/gl_remap_origin_profile.h"
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
#include "video_core/renderer_opengl/gl_owner_chain_trace.h"
#include "common/common_types.h"
#include "video_core/video_core.h"
#include <unistd.h>
#endif
#include <array>
#include <optional>
#include <span>
#include <list>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-local-typedefs"
#endif
#include <boost/icl/interval_map.hpp>
#include <boost/icl/interval_set.hpp>
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include <unordered_map>
#include <boost/functional/hash.hpp>
#include <glad/glad.h>
#include "common/assert.h"
#include "common/common_funcs.h"
#include "common/common_types.h"
#include "common/math_util.h"
#include "core/custom_tex_cache.h"
#include "video_core/renderer_opengl/gl_resource_manager.h"
#include "video_core/renderer_opengl/gl_surface_params.h"
#include "video_core/renderer_opengl/gl_nearest_borrow_plan.h"
#include "video_core/renderer_opengl/gl_surface_invalidation_context.h"
#include "video_core/texture/texture_decode.h"

namespace OpenGL {

#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
void ConfigureGlesCopyImageTrace(bool enabled);
bool ExportGlesCopyImageTrace(const std::string& path);
#endif

class FormatReinterpreterOpenGL;
class SurfaceRemapper;

using SurfaceSet = std::set<Surface>;

using SurfaceRegions = boost::icl::interval_set<PAddr, std::less, SurfaceInterval>;
using SurfaceMap =
    boost::icl::interval_map<PAddr, Surface, boost::icl::partial_absorber, std::less,
                             boost::icl::inplace_plus, boost::icl::inter_section, SurfaceInterval>;
using SurfaceCache =
    boost::icl::interval_map<PAddr, SurfaceSet, boost::icl::partial_absorber, std::less,
                             boost::icl::inplace_plus, boost::icl::inter_section, SurfaceInterval>;

static_assert(std::is_same<SurfaceRegions::interval_type, SurfaceCache::interval_type>() &&
                  std::is_same<SurfaceMap::interval_type, SurfaceCache::interval_type>(),
              "incorrect interval types");

using SurfaceRect_Tuple = std::tuple<Surface, Common::Rectangle<u32>>;
using SurfaceSurfaceRect_Tuple = std::tuple<Surface, Surface, Common::Rectangle<u32>>;

enum class ScaleMatch {
    Exact,   // only accept same res scale
    Upscale, // only allow higher scale than params
    Ignore   // accept every scaled res
};

struct TextureCubeConfig {
    PAddr px;
    PAddr nx;
    PAddr py;
    PAddr ny;
    PAddr pz;
    PAddr nz;
    u32 width;
    Pica::TexturingRegs::TextureFormat format;
};

/**
 * A watcher that notifies whether a cached surface has been changed. This is useful for caching
 * surface collection objects, including texture cube and mipmap.
 */
struct SurfaceWatcher {
public:
    explicit SurfaceWatcher(std::weak_ptr<CachedSurface>&& surface) : surface(std::move(surface)) {}

    /**
     * Checks whether the surface has been changed.
     * @return false if the surface content has been changed since last Validate() call or has been
     * destroyed; otherwise true
     */
    bool IsValid() const {
        return !surface.expired() && valid;
    }

    /// Marks that the content of the referencing surface has been updated to the watcher user.
    void Validate() {
        ASSERT(!surface.expired());
        valid = true;
    }

    /// Gets the referencing surface. Returns null if the surface has been destroyed
    Surface Get() const {
        return surface.lock();
    }

private:
    friend struct CachedSurface;
    std::weak_ptr<CachedSurface> surface;
    bool valid = false;
};

struct CachedSurface : SurfaceParams, std::enable_shared_from_this<CachedSurface> {
    bool CanFill(const SurfaceParams& dest_surface, SurfaceInterval fill_interval) const;
    bool CanCopy(const SurfaceParams& dest_surface, SurfaceInterval copy_interval) const;

    bool IsRegionValid(SurfaceInterval interval) const {
        return (invalid_regions.find(interval) == invalid_regions.end());
    }

    bool IsSurfaceFullyInvalid() const {
        auto interval = GetInterval();
        return *invalid_regions.equal_range(interval).first == interval;
    }

    bool registered = false;
    SurfaceRegions invalid_regions;

    u32 fill_size = 0; /// Number of bytes to read from fill_data
    std::array<u8, 4> fill_data;

#if defined(__ANDROID__)
    RemapOriginProfile::Owner last_remap_owner;
    std::uint64_t remap_trace_id = 0;
#endif
    OGLTexture texture;
    OGLTexture texture_copy;

    /// max mipmap level that has been attached to the texture
    u32 max_level = 0;
    /// level_watchers[i] watches the (i+1)-th level mipmap source surface
    std::array<std::shared_ptr<SurfaceWatcher>, 7> level_watchers;

    const Core::CustomTexInfo* custom_tex_info = nullptr;
    u32 last_used_frame = 0;

    static constexpr unsigned int GetGLBytesPerPixel(PixelFormat format) {
        // OpenGL needs 4 bpp alignment for D24 since using GL_UNSIGNED_INT as type
        return format == PixelFormat::Invalid
                   ? 0
                   : (format == PixelFormat::D24 || GetFormatType(format) == SurfaceType::Texture)
                         ? 4
                         : SurfaceParams::GetFormatBpp(format) / 8;
    }

    std::vector<u8> gl_buffer;
    std::vector<u32> depth_upload_buffer; // Normalized UNORM32 upload view of canonical D24 bytes.
    std::vector<u8> rgba_readback_buffer;

    // Read/Write data in 3DS memory to/from gl_buffer
    void LoadGLBuffer(PAddr load_start, PAddr load_end);
    void FlushGLBuffer(PAddr flush_start, PAddr flush_end);

    // Custom texture loading and dumping
    const Core::CustomTexInfo* LoadCustomTexture(u64 tex_hash);

    // Upload/Download data in gl_buffer in/to this surface's texture
    void UploadGLTexture(const Common::Rectangle<u32>& rect,
                         FormatReinterpreterOpenGL* depth_transfer = nullptr);
    void DownloadGLTexture(const Common::Rectangle<u32>& rect);
    double last_download_wait_seconds = 0;
    double last_download_read_seconds = 0;
    double last_download_pack_seconds = 0;

    void DumpToFile();
    GLuint GetTextureCopyHandle();

    std::shared_ptr<SurfaceWatcher> CreateWatcher() {
        auto watcher = std::make_shared<SurfaceWatcher>(weak_from_this());
        watchers.push_front(watcher);
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
        if(OwnerChainTrace::CostsEnabled() && OwnerChainTrace::Owner(getpid(),gettid())) {
            if(auto* row=OwnerChainTrace::Begin(OwnerChainTrace::Kind::LookupDecision,
                    VideoCore::GetCurrentFrame(),getpid(),gettid())) {
                OwnerChainTrace::Add(*row,OwnerChainTrace::capture.current_request);
                OwnerChainTrace::Add(*row,remap_trace_id);OwnerChainTrace::Add(*row,1);
                OwnerChainTrace::Add(*row,0); // Cause/lifetime linkage UNKNOWN.
            }
        }
#endif
        return watcher;
    }

    std::shared_ptr<SurfaceWatcher> GetTextureLookupWatcher() {
        // Reuse one node per surface; cache eviction must not accumulate dead
        // weak watcher-list nodes on long-lived textures.
        if (!texture_lookup_watcher || !texture_lookup_watcher->Get())
            texture_lookup_watcher = CreateWatcher();
        return texture_lookup_watcher;
    }

    void InvalidateAllWatcher() {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
        if(OwnerChainTrace::CostsEnabled() && OwnerChainTrace::Owner(getpid(),gettid()) &&
           OwnerChainTrace::capture.current_request && VideoCore::GetCurrentFrame()==120) {
            OwnerChainTrace::CostScope cost([&] { return std::array<OwnerChainTrace::U,4>{9,120,OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(remap_trace_id); });
            OwnerChainTrace::U visited=0,live=0,changed=0;
            // Count the existing traversal only. No extra locks/list scan.
            for(const auto& watcher:watchers) {
                ++visited;
                if(auto locked=watcher.lock()) {
                    ++live;if(locked->valid)++changed;
                    locked->valid=false;
                }
            }
            if(auto* row=OwnerChainTrace::Begin(OwnerChainTrace::Kind::Watchers,120,getpid(),gettid())) {
                for(auto v:{OwnerChainTrace::capture.current_request,remap_trace_id,
                            visited,live,changed,live-changed,visited-live})OwnerChainTrace::Add(*row,v);
            }
            return;
        }
#endif
        for (const auto& watcher : watchers) {
            if (auto locked = watcher.lock()) {
                locked->valid = false;
            }
        }
    }

    void UnlinkAllWatcher() {
        for (const auto& watcher : watchers) {
            if (auto locked = watcher.lock()) {
                locked->valid = false;
                locked->surface.reset();
            }
        }
        watchers.clear();
    }

private:
    std::list<std::weak_ptr<SurfaceWatcher>> watchers;
    std::shared_ptr<SurfaceWatcher> texture_lookup_watcher;
};

struct CachedTextureCube {
    OGLTexture texture;
    u16 res_scale = 1;
    std::shared_ptr<SurfaceWatcher> px;
    std::shared_ptr<SurfaceWatcher> nx;
    std::shared_ptr<SurfaceWatcher> py;
    std::shared_ptr<SurfaceWatcher> ny;
    std::shared_ptr<SurfaceWatcher> pz;
    std::shared_ptr<SurfaceWatcher> nz;
};

class RasterizerCacheOpenGL : NonCopyable {
    friend struct SoftwareBatchVisibilityTestAccess;
public:
    RasterizerCacheOpenGL();
    ~RasterizerCacheOpenGL();

    // ROM-free GPU/cache oracle; invoke before guest execution on an unused scratch page.
    bool RunSmallWriteSelfTest(std::string& error);
    bool RunNativeRGBA8RemapSelfTest(std::string& error);
    bool RunNativeShaderCopySelfTest(std::string& error); // compatibility alias
    bool RunNativeRequiredCopySelfTest(std::string& error);
    bool RunTextureLookupSelfTest(std::string& error);
    bool RunDepthCPUCoherenceSelfTest(std::string& error);

    /// Blit one surface's texture to another
    bool BlitSurfaces(const Surface& src_surface, const Common::Rectangle<u32>& src_rect,
                      const Surface& dst_surface, const Common::Rectangle<u32>& dst_rect);

    /// Copy one surface's region to another
    void CopySurface(const Surface& src_surface, const Surface& dst_surface,
                     SurfaceInterval copy_interval);

    // Diagnostic count of successful alternate CopySurface backend calls only.
    // Separate from alias-remap totals; no guest-state or resource ownership meaning.
    u64 NativeShaderSurfaceCopyCalls() const { return native_shader_surface_copy_calls; }
    u64 NativeCopyTexSurfaceCopyCalls() const { return native_copytex_surface_copy_calls; }

    // Bounded diagnostic observations only; no lifetime extension or GL query.
    bool ValidationCopyTracePresent() const { return validation_copy_trace != nullptr; }
    void ClearValidationCopyDrawAttachments();
    void RecordValidationCopyDrawAttachments(const Surface& color, const Surface& depth);

    /// Load a texture from 3DS memory to OpenGL and cache it (if not already cached)
    Surface GetSurface(const SurfaceParams& params, ScaleMatch match_res_scale,
                       bool load_if_create);

    /// Attempt to find a subrect (resolution scaled) of a surface, otherwise loads a texture from
    /// 3DS memory to OpenGL and caches it (if not already cached)
    SurfaceRect_Tuple GetSurfaceSubRect(const SurfaceParams& params, ScaleMatch match_res_scale,
                                        bool load_if_create);

    /// Get a surface based on the texture configuration
    Surface GetTextureSurface(const Pica::TexturingRegs::FullTextureConfig& config);
    Surface GetTextureSurface(const Pica::Texture::TextureInfo& info, u32 max_level = 0);

    // Experimental draw-local lease only. Neither API acquires/validates a texture
    // nor changes logical destination validity. Caller owns opt-in/shader/NV gates.
    struct NearestBorrowLease {
        Surface owner;
        GLuint handle=0;
        SurfaceParams owner_params{}, logical_params{};
        Pica::Texture::TextureInfo info{};
        SurfaceInterval read_interval{};
        NearestBorrow::Rect read_rect{}, write_rect{}, logical_read{};
        std::array<s32,4> view{}, crop{};
        u64 registration_generation=0;
    };
    std::optional<NearestBorrowLease> DescribeNearestBorrow(
        const Surface& intended_color, const Pica::Texture::TextureInfo& info, u32 max_level,
        NearestBorrow::Rect logical_read, NearestBorrow::Rect conservative_write) const;
    bool RevalidateNearestBorrow(const NearestBorrowLease& lease, const Surface& current_color,
        GLuint current_color_attachment, GLuint unit0_binding,
        std::span<const GLuint> other_sampled_handles, bool aliases_complete) const;

    // Pure cache-state body shared with ROM/GL-free original-data fixtures. Uses
    // actual SurfaceParams and CachedSurface interval validity, never mock callbacks.
    static std::optional<NearestBorrowLease> DescribeNearestBorrowState(
        const Surface& intended_color, const Pica::Texture::TextureInfo& info, u32 max_level,
        NearestBorrow::Rect logical_read, NearestBorrow::Rect conservative_write,
        bool pending_removal, u64 registration_generation);
    static bool RevalidateNearestBorrowState(const NearestBorrowLease& lease,
        const Surface& current_color, GLuint current_color_attachment, GLuint unit0_binding,
        std::span<const GLuint> other_sampled_handles, bool aliases_complete,
        bool pending_removal, u64 registration_generation);

    /// Get a texture cube based on the texture configuration
    const CachedTextureCube& GetTextureCube(const TextureCubeConfig& config);

    GLuint GetTextureCopyHandle(const Surface& surface);

    /// Get the color and depth surfaces based on the framebuffer configuration
    SurfaceSurfaceRect_Tuple GetFramebufferSurfaces(bool using_color_fb, bool using_depth_fb,
                                                    const Common::Rectangle<s32>& viewport_rect);

    /// Get a surface that matches the fill config
    Surface GetFillSurface(const GPU::Regs::MemoryFillConfig& config);

    /// Get a surface that matches a "texture copy" display transfer config
    SurfaceRect_Tuple GetTexCopySurface(const SurfaceParams& params);

    /// Write any cached resources overlapping the region back to memory (if dirty)
    void FlushRegion(PAddr addr, u32 size, const Surface& flush_surface = nullptr);

    /// Mark region as being invalidated by region_owner (nullptr if 3DS memory)
    bool ValidationCopyTracingEnabled() const { return validation_copy_trace != nullptr; }
    void InvalidateRegion(PAddr addr, u32 size, const Surface& region_owner,
                          SurfaceInvalidationOrigin origin = SurfaceInvalidationOrigin::Unknown,
                          const SurfaceInvalidationContext* context = nullptr);

    /// Flush all cached resources tracked by this cache manager
    void FlushAll();

    /// Handle any config changes
    void CleanUp(u32 deadline_frame);

    u16 GetScaleFactor() const;

    void SetScaleFactor(u16 scale);

private:
    void ObserveFramebufferSelection(const SurfaceParams& original, const SurfaceParams& effective,
        const Surface& legacy, const Surface& depth, const Common::Rectangle<u32>& color_rect,
        const Common::Rectangle<u32>& depth_rect, SurfaceInterval viewport, bool depth_requested);
    void DuplicateSurface(const Surface& src_surface, const Surface& dest_surface);

    /// Update surface's texture for given region when necessary
    void ValidateSurface(const Surface& surface, PAddr addr, u32 size);

    // Returns false if there is a surface in the cache at the interval with the same bit-width,
    bool NoUnimplementedReinterpretations(const OpenGL::Surface& surface,
                                          OpenGL::SurfaceParams& params,
                                          const OpenGL::SurfaceInterval& interval);

    // Return true if a surface with an invalid pixel format exists at the interval
    bool IntervalHasInvalidPixelFormat(SurfaceParams& params, const SurfaceInterval& interval);

    // Attempt to find a reinterpretable surface in the cache and use it to copy for validation
    bool ValidateByReinterpretation(const Surface& surface, const SurfaceParams& params,
                                    const SurfaceInterval& interval, SurfaceInterval* copied_interval);

    /// Create a new surface
    Surface CreateSurface(const SurfaceParams& params);

    /// Register surface into the cache
    void RegisterSurface(const Surface& surface);

    /// Remove surface from the cache
    void UnregisterSurface(const Surface& surface);

    /// Increase/decrease the number of surface in pages touching the specified region
    void UpdatePagesCachedCount(PAddr addr, u32 size, int delta);

    struct ValidationCopyTrace;
    std::unique_ptr<ValidationCopyTrace> validation_copy_trace;
    struct SurfaceUploadTrace;
    std::unique_ptr<SurfaceUploadTrace> surface_upload_trace;

    enum class FlushReason : u32 { External, Validation, SmallCPUWrite, All, Cleanup };
    struct FlushTraceFrame {
        std::uintptr_t address{}, image_base{};
        std::string image, symbol;
    };
    struct FlushTrace {
        FlushReason reason{};
        u32 requested_bytes{}, surface_address{}, pixel_format{}, width{}, height{};
        u64 calls{}, readback_bytes{};
        double seconds{}, wait_seconds{}, read_seconds{}, pack_seconds{};
        std::vector<FlushTraceFrame> stack;
        SurfaceParams source_params{}, destination_params{};
        u32 copy_reject_bits{};
    };
    struct TextureLookupEntry {
        SurfaceParams params;
        ScaleMatch scale_match = ScaleMatch::Exact;
        u64 generation = 0;
        u16 selected_scale = 0;
        std::shared_ptr<SurfaceWatcher> watcher;
    };
    static constexpr size_t TextureLookupCapacity = 8;
    std::array<TextureLookupEntry, TextureLookupCapacity> texture_lookup_entries{};
    size_t texture_lookup_next = 0;
    u64 texture_lookup_generation = 1;
    bool texture_lookup_reuse = false;
    bool texture_lookup_verify = false;
    bool texture_exact_prefilter = false;
    void AdvanceTextureLookupGeneration() {
        if (++texture_lookup_generation == 0) {
            texture_lookup_entries = {};
            texture_lookup_next = 0;
            texture_lookup_generation = 1;
        }
    }
    bool trace_flushes = false;
    bool retain_small_cpu_writes = false;
    bool tight_framebuffer_backing = false;
    bool gpu_surface_remap = false;
    std::unique_ptr<SurfaceRemapper> surface_remapper;
    u64 native_shader_surface_copy_calls = 0;
    u64 native_copytex_surface_copy_calls = 0;
    bool TryRemapSurface(const Surface& destination, const SurfaceParams& params,
                         SurfaceInterval* remapped_interval = nullptr,
                         const SurfaceInterval* requested_interval = nullptr);
    FlushReason flush_reason = FlushReason::External;
    std::vector<FlushTrace> flush_trace;
    SurfaceParams validation_destination{};
    void RecordFlush(const Surface& surface, u32 requested_bytes, u32 width, u32 height,
                     double seconds);
    void WriteFlushTrace() const;
    bool ExportDepthForCPU(const Surface& surface, const SurfaceInterval& interval);
    Surface depth_export_scratch; // Host-only, never registered or given guest ownership.

    u16 resolution_scale_factor = 1;

    using PageMap = boost::icl::interval_map<u32, int>;

    SurfaceCache surface_cache;
    PageMap cached_pages;
    SurfaceMap dirty_regions;
    SurfaceSet remove_surfaces;

    std::unordered_map<u64, CachedTextureCube> texture_cube_cache;
    std::unique_ptr<FormatReinterpreterOpenGL> format_reinterpreter;
};
} // namespace OpenGL
