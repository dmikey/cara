#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
#include "video_core/renderer_opengl/gl_owner_chain_trace.h"
#endif
#include "video_core/renderer_opengl/gl_stable_subrect_tie.h"
#include "video_core/renderer_opengl/gl_remap_layout_trace.h"
#include "video_core/renderer_opengl/gl_driver_transactions.h"
#include "cara/guest_gpu_trace.h"
#include "cara/texture_copy_trace.h"
#include "video_core/renderer_opengl/gl_copy_image_admission.h"
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
#include <unistd.h>
#include <android/log.h>
#endif
// Copyright 2015 Citra Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#if defined(__APPLE__)
#include <execinfo.h>
#include <dlfcn.h>
#endif
#include <iterator>
#include <limits>
#include <stdexcept>
#include <memory>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>
#include <boost/range/iterator_range.hpp>
#include <glad/glad.h>
#include "common/alignment.h"
#include "common/bit_field.h"
#include "common/color.h"
#include "common/hash.h"
#include "common/frame_timing.h"
#include "video_core/renderer_opengl/gl_texture_lookup_key.h"
#include "video_core/renderer_opengl/gl_validation_copy_profile.h"
#include "video_core/renderer_opengl/gl_reinterpret_lookup_cache.h"
#include "common/logging/log.h"
#include "common/math_util.h"
#include "common/microprofile.h"
#include "common/scope_exit.h"
#include "common/vector_math.h"
#include "core/core.h"
#include "core/custom_tex_cache.h"
#include "core/frontend/emu_window.h"
#include "core/hle/kernel/process.h"
#include "core/memory.h"
#include "core/settings.h"
#include "video_core/pica_state.h"
#include "cara/quad_uv_plan_census.h"
#include "cara/quad_input_capture_trace.h"
#include "video_core/renderer_base.h"
#include "video_core/renderer_opengl/gl_format_reinterpreter.h"
#include "video_core/renderer_opengl/gl_color_readback.h"
#include "video_core/renderer_opengl/gl_surface_remap.h"
#include "video_core/renderer_opengl/gl_surface_remap_layout.h"
#include "video_core/renderer_opengl/gl_rasterizer.h"
#include "video_core/renderer_opengl/gl_rasterizer_cache.h"
#include "video_core/renderer_opengl/gl_state.h"
#include "video_core/renderer_opengl/gl_vars.h"
#include "video_core/renderer_opengl/gl_native_rgba8_remap.h"
#include "video_core/utils.h"
#include "video_core/video_core.h"

namespace OpenGL {

using SurfaceType = SurfaceParams::SurfaceType;
using PixelFormat = SurfaceParams::PixelFormat;

template <u32 bytes_per_pixel>
static void FlushLinearSwapped(u8* destination, const u8* source, u32 start, u32 end) {
    auto copy_byte = [&](u32 offset) {
        const u32 pixel = offset / bytes_per_pixel * bytes_per_pixel;
        destination[offset] = source[pixel + bytes_per_pixel - 1 - offset % bytes_per_pixel];
    };
    u32 offset = start;
    for (; offset < end && offset % bytes_per_pixel; ++offset) copy_byte(offset);
    for (; offset + bytes_per_pixel <= end; offset += bytes_per_pixel) {
        for (u32 component = 0; component < bytes_per_pixel; ++component)
            destination[offset + component] = source[offset + bytes_per_pixel - 1 - component];
    }
    for (; offset < end; ++offset) copy_byte(offset);
}

struct FormatTuple {
    GLint internal_format;
    GLenum format;
    GLenum type;
};

static constexpr std::array<FormatTuple, 5> fb_format_tuples = {{
    {GL_RGBA8, GL_RGBA, GL_UNSIGNED_INT_8_8_8_8},     // RGBA8
    {GL_RGB8, GL_BGR, GL_UNSIGNED_BYTE},              // RGB8
    {GL_RGB5_A1, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1}, // RGB5A1
    {GL_RGB565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5},     // RGB565
    {GL_RGBA4, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4},   // RGBA4
}};

// Same as above, with minor changes for OpenGL ES. Replaced
// GL_UNSIGNED_INT_8_8_8_8 with GL_UNSIGNED_BYTE and
// GL_BGR with GL_RGB
static constexpr std::array<FormatTuple, 5> fb_format_tuples_oes = {{
    {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE},            // RGBA8
    {GL_RGB8, GL_RGB, GL_UNSIGNED_BYTE},              // RGB8
    {GL_RGB5_A1, GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1}, // RGB5A1
    {GL_RGB565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5},     // RGB565
    {GL_RGBA4, GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4},   // RGBA4
}};

static constexpr std::array<FormatTuple, 4> depth_format_tuples = {{
    {GL_DEPTH_COMPONENT16, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT}, // D16
    {},
    {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT},   // D24
    {GL_DEPTH24_STENCIL8, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8}, // D24S8
}};

constexpr FormatTuple tex_tuple = {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};

static OGLFramebuffer g_read_framebuffer;
static OGLFramebuffer g_draw_framebuffer;

const FormatTuple& GetFormatTuple(PixelFormat pixel_format) {
    const SurfaceType type = SurfaceParams::GetFormatType(pixel_format);
    if (type == SurfaceType::Color) {
        if (GLES) {
            return fb_format_tuples_oes[static_cast<unsigned int>(pixel_format)];
        }
        return fb_format_tuples[static_cast<unsigned int>(pixel_format)];
    } else if (type == SurfaceType::Depth || type == SurfaceType::DepthStencil) {
        std::size_t tuple_idx = static_cast<std::size_t>(pixel_format) - 14;
        ASSERT(tuple_idx < depth_format_tuples.size());
        return depth_format_tuples[tuple_idx];
    }
    return tex_tuple;
}

template <typename Map, typename Interval>
static constexpr auto RangeFromInterval(Map& map, const Interval& interval) {
    return boost::make_iterator_range(map.equal_range(interval));
}

template <bool morton_to_gl, PixelFormat format>
static void MortonCopyTile(u32 stride, u8* tile_buffer, u8* gl_buffer) {
    constexpr u32 bytes_per_pixel = SurfaceParams::GetFormatBpp(format) / 8;
    constexpr u32 gl_bytes_per_pixel = CachedSurface::GetGLBytesPerPixel(format);
    for (u32 y = 0; y < 8; ++y) {
        for (u32 x = 0; x < 8; ++x) {
            u8* tile_ptr = tile_buffer + VideoCore::MortonInterleave(x, y) * bytes_per_pixel;
            u8* gl_ptr = gl_buffer + ((7 - y) * stride + x) * gl_bytes_per_pixel;
            if constexpr (morton_to_gl) {
                if constexpr (format == PixelFormat::D24S8) {
                    gl_ptr[0] = tile_ptr[3];
                    std::memcpy(gl_ptr + 1, tile_ptr, 3);
                } else if (format == PixelFormat::RGBA8 && GLES) {
                    // because GLES does not have ABGR format
                    // so we will do byteswapping here
                    gl_ptr[0] = tile_ptr[3];
                    gl_ptr[1] = tile_ptr[2];
                    gl_ptr[2] = tile_ptr[1];
                    gl_ptr[3] = tile_ptr[0];
                } else if (format == PixelFormat::RGB8 && GLES) {
                    gl_ptr[0] = tile_ptr[2];
                    gl_ptr[1] = tile_ptr[1];
                    gl_ptr[2] = tile_ptr[0];
                } else {
                    std::memcpy(gl_ptr, tile_ptr, bytes_per_pixel);
                }
            } else {
                if constexpr (format == PixelFormat::D24S8) {
                    std::memcpy(tile_ptr, gl_ptr + 1, 3);
                    tile_ptr[3] = gl_ptr[0];
                } else if (format == PixelFormat::RGBA8 && GLES) {
                    // because GLES does not have ABGR format
                    // so we will do byteswapping here
                    tile_ptr[0] = gl_ptr[3];
                    tile_ptr[1] = gl_ptr[2];
                    tile_ptr[2] = gl_ptr[1];
                    tile_ptr[3] = gl_ptr[0];
                } else if (format == PixelFormat::RGB8 && GLES) {
                    tile_ptr[0] = gl_ptr[2];
                    tile_ptr[1] = gl_ptr[1];
                    tile_ptr[2] = gl_ptr[0];
                } else {
                    std::memcpy(tile_ptr, gl_ptr, bytes_per_pixel);
                }
            }
        }
    }
}

template <bool morton_to_gl, PixelFormat format>
static void MortonCopy(u32 stride, u32 height, u8* gl_buffer, PAddr base, PAddr start, PAddr end) {
    constexpr u32 bytes_per_pixel = SurfaceParams::GetFormatBpp(format) / 8;
    constexpr u32 tile_size = bytes_per_pixel * 64;

    constexpr u32 gl_bytes_per_pixel = CachedSurface::GetGLBytesPerPixel(format);
    static_assert(gl_bytes_per_pixel >= bytes_per_pixel, "");
    gl_buffer += gl_bytes_per_pixel - bytes_per_pixel;

    const PAddr aligned_down_start = base + Common::AlignDown(start - base, tile_size);
    const PAddr aligned_start = base + Common::AlignUp(start - base, tile_size);
    const PAddr aligned_end = base + Common::AlignDown(end - base, tile_size);

    ASSERT(!morton_to_gl || (aligned_start == start && aligned_end == end));

    const u32 begin_pixel_index = (aligned_down_start - base) / bytes_per_pixel;
    u32 x = (begin_pixel_index % (stride * 8)) / 8;
    u32 y = (begin_pixel_index / (stride * 8)) * 8;

    gl_buffer += ((height - 8 - y) * stride + x) * gl_bytes_per_pixel;

    auto glbuf_next_tile = [&] {
        x = (x + 8) % stride;
        gl_buffer += 8 * gl_bytes_per_pixel;
        if (!x) {
            y += 8;
            gl_buffer -= stride * 9 * gl_bytes_per_pixel;
        }
    };

    u8* tile_buffer = VideoCore::Memory()->GetPhysicalPointer(start);

    if (start < aligned_start && !morton_to_gl) {
        std::array<u8, tile_size> tmp_buf;
        MortonCopyTile<morton_to_gl, format>(stride, &tmp_buf[0], gl_buffer);
        std::memcpy(tile_buffer, &tmp_buf[start - aligned_down_start],
                    std::min(aligned_start, end) - start);

        if (end <= aligned_start) return;
        tile_buffer += aligned_start - start;
        glbuf_next_tile();
    }

    const u8* buffer_end = tile_buffer + (aligned_end - aligned_start);
    while (tile_buffer < buffer_end) {
        MortonCopyTile<morton_to_gl, format>(stride, tile_buffer, gl_buffer);
        tile_buffer += tile_size;
        glbuf_next_tile();
    }

    if (end > std::max(aligned_start, aligned_end) && !morton_to_gl) {
        std::array<u8, tile_size> tmp_buf;
        MortonCopyTile<morton_to_gl, format>(stride, &tmp_buf[0], gl_buffer);
        std::memcpy(tile_buffer, &tmp_buf[0], end - aligned_end);
    }
}

static constexpr std::array<void (*)(u32, u32, u8*, PAddr, PAddr, PAddr), 18> morton_to_gl_fns = {
    MortonCopy<true, PixelFormat::RGBA8>,  // 0
    MortonCopy<true, PixelFormat::RGB8>,   // 1
    MortonCopy<true, PixelFormat::RGB5A1>, // 2
    MortonCopy<true, PixelFormat::RGB565>, // 3
    MortonCopy<true, PixelFormat::RGBA4>,  // 4
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,                             // 5 - 13
    MortonCopy<true, PixelFormat::D16>,  // 14
    nullptr,                             // 15
    MortonCopy<true, PixelFormat::D24>,  // 16
    MortonCopy<true, PixelFormat::D24S8> // 17
};

static constexpr std::array<void (*)(u32, u32, u8*, PAddr, PAddr, PAddr), 18> gl_to_morton_fns = {
    MortonCopy<false, PixelFormat::RGBA8>,  // 0
    MortonCopy<false, PixelFormat::RGB8>,   // 1
    MortonCopy<false, PixelFormat::RGB5A1>, // 2
    MortonCopy<false, PixelFormat::RGB565>, // 3
    MortonCopy<false, PixelFormat::RGBA4>,  // 4
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,
    nullptr,                              // 5 - 13
    MortonCopy<false, PixelFormat::D16>,  // 14
    nullptr,                              // 15
    MortonCopy<false, PixelFormat::D24>,  // 16
    MortonCopy<false, PixelFormat::D24S8> // 17
};

// Allocate an uninitialized texture of appropriate size and format for the surface
static void AllocateSurfaceTexture(GLuint texture, const FormatTuple& format_tuple, u32 width,
                                   u32 height) {
    // Keep track of previous texture bindings
    GLuint old_tex = OpenGLState::BindTexture2D(0, texture);

    glTexImage2D(GL_TEXTURE_2D, 0, format_tuple.internal_format, width, height, 0,
                 format_tuple.format, format_tuple.type, nullptr);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // Restore previous texture bindings
    OpenGLState::BindTexture2D(0, old_tex);
}

static void AllocateTextureCube(GLuint texture, const FormatTuple& format_tuple, u32 width) {
    // Keep track of previous texture bindings
    GLuint old_tex = OpenGLState::BindTextureCube(texture);

    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_BASE_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, 0);

#ifdef CARA_MAC_ATLAS_PIPELINE
    // Immutable texture storage is not a GL4.1 core requirement.
    for (GLenum face=0;face<6;++face)
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X+face,0,format_tuple.internal_format,
                     width,width,0,format_tuple.format,format_tuple.type,nullptr);
#else
    glTexStorage2D(GL_TEXTURE_CUBE_MAP, 1, format_tuple.internal_format, width, width);
#endif

    // Restore previous texture bindings
    OpenGLState::BindTextureCube(old_tex);
}

// Native copies retain their runtime queries unless explicitly disabled. The
// diagnostic override permits checked oracle runs without changing normal copies.
static bool NativeCopyRuntimeQueriesEnabled() {
    static const bool enabled = [] {
        const char* force = std::getenv("CARA_NATIVE_COPY_FORCE_QUERIES");
        if (force && std::strcmp(force, "1") == 0) return true;
        const char* value = std::getenv("CARA_NATIVE_COPY_RUNTIME_QUERIES");
        return !value || std::strcmp(value, "0") != 0;
    }();
    return enabled;
}


#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
namespace CopyImageTrial {
namespace T = Cara::TextureCopyTrace;
namespace A = CopyImageAdmission;
struct Row {
    u64 parent{}, parent_frame{}, video_frame{}; unsigned phase{}, reject{}, api{};
    A::Image source{}, destination{}; A::Rect src{}, dst{};
    u32 source_format{}, destination_format{};
    T::Time total{}, driver{};
};
struct Data {
    bool enabled{}; int pid{}, tid{}; u64 rows{}, dropped{}, calls{}, eligible{}, applied{};
    u64 failures{}, total_applied{}; unsigned api{}; char version[256]{};
    std::array<Row,256> records{};
};
static Data data;
static thread_local Row* active_row{};
static bool Requested() {
    static const bool enabled=[] {const char* v=std::getenv("CARA_GLES_COPY_IMAGE_RGB8");return v && std::strcmp(v,"1")==0;}();
    return enabled;
}
static unsigned API() {
    if(GLAD_GL_ES_VERSION_3_2 && glCopyImageSubData)return 1;
    if(GLAD_GL_EXT_copy_image && glCopyImageSubDataEXT)return 2;
    if(GLAD_GL_OES_copy_image && glCopyImageSubDataOES)return 3;
    return 0;
}
static bool Direct() {
#ifdef CARA_GL_CONTEXT_DISPATCH
    if(CommandQueue::Enabled())return false;
#endif
    return GLES && !DriverTransactions::Pending();
}
static A::Image Image(const Surface& s) {
    A::Image i{};if(!s)return i;
    i.registered=s->registered;i.custom=bool(s->custom_tex_info);
    i.rgb8=s->pixel_format==SurfaceParams::PixelFormat::RGB8;
    i.color=s->type==SurfaceType::Color;
    i.name=s->texture.handle;i.width=s->width;i.height=s->height;
    i.scale=s->res_scale;i.max_level=s->max_level;i.address=s->addr;i.bytes=s->size;
    // Prove backing-span continuity and guest/host disjointness; do not replace
    // any cache validity/ownership decision made by the original caller.
    if(i.bytes && s->end>s->addr && u64(s->end)-s->addr==i.bytes) {
        const auto first=VideoCore::Memory()->GetPhysicalRef(s->addr);
        const auto last=VideoCore::Memory()->GetPhysicalRef(s->end-1);
        if(first && last){i.host=reinterpret_cast<std::uintptr_t>(first.GetPtr());
            i.host_available=first.GetSize();i.last_host=reinterpret_cast<std::uintptr_t>(last.GetPtr());}
    }
    return i;
}
static A::Rect Rect(const Common::Rectangle<u32>& r){return {r.left,r.bottom,r.right,r.top};}
class Scope {
    Row* previous{};T::Clocks started{};bool active{};
public:
    Scope(A::Image a,A::Rect ar,A::Image b,A::Rect br,unsigned reject,u32 sf,u32 df) {
        if(!data.enabled || !T::Enabled() || !T::current)return;
        if(data.pid!=getpid() || data.tid!=gettid() || active_row){++data.failures;return;}
        ++data.calls;if(reject==0 && API())++data.eligible;
        if(data.rows==data.records.size()){++data.dropped;return;}
        auto& row=data.records[data.rows++];
        row={};row.parent=T::current->sequence;row.parent_frame=T::current->frame;
        row.video_frame=VideoCore::GetCurrentFrame();row.phase=unsigned(T::current_phase);
        row.source=a;row.destination=b;row.src=ar;row.dst=br;row.reject=reject;
        row.source_format=sf;row.destination_format=df;
        previous=active_row;active_row=&row;active=true;started=T::ReadClocks();
    }
    ~Scope(){if(active){active_row->total=T::Difference(started,T::ReadClocks());active_row=previous;}}
};
static void ImageJSON(std::ostream& o,const A::Image& i) {
    o<<"{\"registered\":"<<i.registered<<",\"custom\":"<<i.custom<<",\"rgb8\":"<<i.rgb8<<",\"color\":"<<i.color
     <<",\"name\":"<<i.name<<",\"width\":"<<i.width<<",\"height\":"<<i.height<<",\"scale\":"<<i.scale
     <<",\"max_level\":"<<i.max_level<<",\"address\":"<<i.address<<",\"bytes\":"<<i.bytes
     <<",\"host\":"<<i.host<<",\"host_available\":"<<i.host_available<<",\"last_host\":"<<i.last_host<<'}';
}
static void RectJSON(std::ostream& o,A::Rect r){o<<'['<<r.left<<','<<r.bottom<<','<<r.right<<','<<r.top<<']';}
} // namespace CopyImageTrial

void ConfigureGlesCopyImageTrace(bool enabled) {
    using namespace CopyImageTrial;
    data={};active_row=nullptr;data.enabled=enabled;
    if(!enabled && !Requested())return;
    data.pid=getpid();data.tid=gettid();
    if(!enabled)return;
    data.api=API();
    const auto* v=glGetString(GL_VERSION);
    if(v)std::strncpy(data.version,reinterpret_cast<const char*>(v),sizeof(data.version)-1);
    else ++data.failures;
    if(!Direct())++data.failures;
}
bool ExportGlesCopyImageTrace(const std::string& path) {
    using namespace CopyImageTrial;
    if(Requested())__android_log_print(ANDROID_LOG_INFO,"CaraPerf","copy_image_rgb8 applied=%llu configured_owner=%d done=1",
        static_cast<unsigned long long>(data.total_applied),data.tid);
    if(!data.enabled)return true;
    if(active_row || data.pid!=getpid() || data.tid!=gettid())return false;
    std::ofstream o(path);if(!o)return false;
    o<<"{\"schema\":1,\"pid\":"<<data.pid<<",\"tid\":"<<data.tid<<",\"api\":"<<data.api
     <<",\"version\":"<<std::quoted(data.version)<<",\"requested\":"<<Requested()<<",\"calls\":"<<data.calls
     <<",\"eligible\":"<<data.eligible<<",\"applied\":"<<data.applied<<",\"dropped\":"<<data.dropped
     <<",\"failures\":"<<data.failures<<",\"records\":[";
    for(u64 n=0;n<data.rows;++n){if(n)o<<',';const auto& r=data.records[n];
        o<<"{\"parent\":"<<r.parent<<",\"parent_frame\":"<<r.parent_frame<<",\"video_frame\":"<<r.video_frame
         <<",\"phase\":"<<r.phase<<",\"reject\":"<<r.reject<<",\"api\":"<<r.api
         <<",\"source_format\":"<<r.source_format<<",\"destination_format\":"<<r.destination_format<<",\"source\":";
        ImageJSON(o,r.source);o<<",\"destination\":";ImageJSON(o,r.destination);
        o<<",\"source_rect\":";RectJSON(o,r.src);o<<",\"destination_rect\":";RectJSON(o,r.dst);
        o<<",\"total_wall_ns\":"<<r.total.wall<<",\"total_cpu_ns\":"<<r.total.cpu
         <<",\"total_failures\":"<<r.total.clock_failures<<",\"driver_wall_ns\":"<<r.driver.wall
         <<",\"driver_cpu_ns\":"<<r.driver.cpu<<",\"driver_calls\":"<<r.driver.calls
         <<",\"driver_failures\":"<<r.driver.clock_failures<<'}';}
    o<<"],\"done\":true}\n";o.flush();return bool(o);
}
#endif

static void BlitTextures(GLuint src_tex, const Common::Rectangle<u32>& src_rect, GLuint dst_tex,
                         const Common::Rectangle<u32>& dst_rect, SurfaceType type,
                         bool checked_copy = false) {
    bool producer_recording = false;
    if (const auto* bridge=DriverTransactions::Pending()) {
        // Only already-unchecked color blits can use ordinary producer GL
        // recording. Keep depth/stencil, force-checked and default paths on the
        // original synchronous handoff. No Surface/rectangle reference escapes.
        if ((type == SurfaceType::Color || type == SurfaceType::Texture) &&
            DriverTransactions::TryUncheckedBlitProducer()) {
            producer_recording = !(checked_copy && (GLES || NativeCopyRuntimeQueriesEnabled()));
        }
        if (!producer_recording) {
            bridge->sync_void(DriverTransactions::Kind::Blit,[&] {
                BlitTextures(src_tex,src_rect,dst_tex,dst_rect,type,checked_copy);
            });return;
        }
    }
    const bool checked_queries = checked_copy && (GLES || NativeCopyRuntimeQueriesEnabled());
    OpenGLState prev_state = OpenGLState::GetCurState();
    bool narrow_state = false;
    SCOPE_EXIT({
        if (!narrow_state || !prev_state.TryApplyBlitState())
            prev_state.SubApply();
    });
    if (checked_queries && glGetError() != GL_NO_ERROR)
        throw std::runtime_error("Native texture copy rejected preexisting GL error");
    // A framebuffer copy requires a known attachment category. The surface overload
    // additionally rejects incompatible attachment formats before this checked fallback.
    if (checked_copy && type != SurfaceType::Color && type != SurfaceType::Texture &&
        type != SurfaceType::Depth && type != SurfaceType::DepthStencil)
        throw std::runtime_error("Native texture copy requires a supported attachment type");
    OpenGLState state;
    state.draw.read_framebuffer = g_read_framebuffer.handle;
    state.draw.draw_framebuffer = g_draw_framebuffer.handle;
    static const bool blit_state_scope = [] {
        const char* value = std::getenv("CARA_BLIT_STATE_SCOPE");
        return value && std::strcmp(value, "1") == 0;
    }();
    narrow_state = blit_state_scope && state.TryApplyBlitState();
    if (!narrow_state)
        state.SubApply();

    u32 buffers = 0;

    if (type == SurfaceType::Color || type == SurfaceType::Texture) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, src_tex,
                               0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0,
                               0);

        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, dst_tex,
                               0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0,
                               0);

        buffers = GL_COLOR_BUFFER_BIT;
    } else if (type == SurfaceType::Depth) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, src_tex, 0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, dst_tex, 0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);

        buffers = GL_DEPTH_BUFFER_BIT;
    } else if (type == SurfaceType::DepthStencil) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                               src_tex, 0);

        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                               dst_tex, 0);

        buffers = GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT;
    }

    if (checked_queries && (glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE ||
                         glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE))
        throw std::runtime_error("Native texture copy framebuffer is incomplete");

    // TODO (wwylele): use GL_NEAREST for shadow map texture
    // Note: shadow map is treated as RGBA8 format in PICA, as well as in the rasterizer cache, but
    // doing linear intepolation componentwise would cause incorrect value. However, for a
    // well-programmed game this code path should be rarely executed for shadow map with
    // inconsistent scale.
    // GLES validation blits must preserve bytes at equal size. Keep linear down/upscaling.
    const bool same_size = src_rect.GetWidth() == dst_rect.GetWidth() &&
                           src_rect.GetHeight() == dst_rect.GetHeight();
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    const auto copy_driver_start=CopyImageTrial::active_row ? Cara::TextureCopyTrace::ReadClocks() : Cara::TextureCopyTrace::Clocks{};
#endif
    {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
        OwnerChainTrace::CostScope driver_cost([&] { return std::array<OwnerChainTrace::U,4>{12,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(0); });
#endif
        glBlitFramebuffer(src_rect.left, src_rect.bottom, src_rect.right, src_rect.top, dst_rect.left,
                          dst_rect.bottom, dst_rect.right, dst_rect.top, buffers,
                          buffers == GL_COLOR_BUFFER_BIT && !(GLES && same_size) ? GL_LINEAR : GL_NEAREST);
    }
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    if(CopyImageTrial::active_row)Cara::TextureCopyTrace::Add(CopyImageTrial::active_row->driver,
        Cara::TextureCopyTrace::Difference(copy_driver_start,Cara::TextureCopyTrace::ReadClocks()));
#endif
    if (checked_queries && glGetError() != GL_NO_ERROR)
        throw std::runtime_error("Native framebuffer texture copy failed");
    if (producer_recording)
        DriverTransactions::unchecked_blit_commands_recorded.fetch_add(1,std::memory_order_relaxed);
}

static void BlitTextures(const Surface& src, const Common::Rectangle<u32>& src_rect,
                         const Surface& dst, const Common::Rectangle<u32>& dst_rect) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    // Default OFF. No queries, clocks, proof scans or allocations when neither
    // the trial nor its bounded census is enabled. Other dispatchers retain GL.
    const bool trace_needed=CopyImageTrial::data.enabled && Cara::TextureCopyTrace::Enabled() && Cara::TextureCopyTrace::current;
    const bool trial_needed=(CopyImageTrial::Requested() || trace_needed) && CopyImageTrial::Direct();
    const auto trial_src=trial_needed ? CopyImageTrial::Image(src) : CopyImageAdmission::Image{};
    const auto trial_dst=trial_needed ? CopyImageTrial::Image(dst) : CopyImageAdmission::Image{};
    const auto trial_reject=trial_needed ? CopyImageAdmission::Check(trial_src,CopyImageTrial::Rect(src_rect),
        trial_dst,CopyImageTrial::Rect(dst_rect)) : CopyImageAdmission::Reject::ImageKind;
    CopyImageTrial::Scope copy_trace(trial_src,CopyImageTrial::Rect(src_rect),trial_dst,
        CopyImageTrial::Rect(dst_rect),unsigned(trial_reject),unsigned(src->pixel_format),unsigned(dst->pixel_format));
    if(trial_needed && CopyImageTrial::Requested() && trial_reject==CopyImageAdmission::Reject::None && CopyImageTrial::API()) {
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GLES copy-image rejected preexisting error");
        const auto started=CopyImageTrial::active_row ? Cara::TextureCopyTrace::ReadClocks() : Cara::TextureCopyTrace::Clocks{};
        const unsigned api=CopyImageTrial::API();
        const auto fn=api==1 ? glCopyImageSubData : api==2 ? glCopyImageSubDataEXT : glCopyImageSubDataOES;
        fn(src->texture.handle,GL_TEXTURE_2D,0,src_rect.left,src_rect.bottom,0,
           dst->texture.handle,GL_TEXTURE_2D,0,dst_rect.left,dst_rect.bottom,0,
           src_rect.right-src_rect.left,src_rect.top-src_rect.bottom,1);
        if(CopyImageTrial::active_row){CopyImageTrial::active_row->api=api;
            Cara::TextureCopyTrace::Add(CopyImageTrial::active_row->driver,
                Cara::TextureCopyTrace::Difference(started,Cara::TextureCopyTrace::ReadClocks()));}
        if(glGetError()!=GL_NO_ERROR)throw std::runtime_error("GLES copy-image failed");
        if(CopyImageTrial::active_row)++CopyImageTrial::data.applied;
        if(++CopyImageTrial::data.total_applied==1)
            __android_log_print(ANDROID_LOG_INFO,"CaraPerf","copy_image_rgb8 active=1 api=%u rgb8=1 scale=1",api);
        return;
    }
#endif
#ifndef CARA_IOS_GLES
    if (GLAD_GL_ARB_copy_image && glCopyImageSubData && src->pixel_format == dst->pixel_format &&
        src->pixel_format < SurfaceParams::PixelFormat::IA8 && src_rect.bottom < src_rect.top) {
        // same color format, same size, don't flip vertically
        u32 src_width = src_rect.GetWidth();
        u32 src_height = src_rect.GetHeight();

        u32 dst_width = dst_rect.GetWidth();
        u32 dst_height = dst_rect.GetHeight();

        if (src_width == dst_width && src_height == dst_height) {
            glCopyImageSubData(src->texture.handle, GL_TEXTURE_2D, 0, src_rect.left,
                               src_rect.bottom, 0, dst->texture.handle, GL_TEXTURE_2D, 0,
                               dst_rect.left, dst_rect.bottom, 0, src_width, src_height, 1);
            return;
        }
    }

#endif
    // Preserve legal color conversions, but reject attachment-category changes and
    // depth format conversions before callers can validate a stale destination.
    const bool depth_copy =
        src->type == SurfaceType::Depth || src->type == SurfaceType::DepthStencil;
    if (!GLES && (!SurfaceParams::CheckFormatsBlittable(src->pixel_format, dst->pixel_format) ||
                  (depth_copy && src->pixel_format != dst->pixel_format))) {
        throw std::runtime_error("Native framebuffer copy has unsupported attachment formats");
    }
    BlitTextures(src->texture.handle, src_rect, dst->texture.handle, dst_rect, src->type, !GLES);
}

static bool FillSurface(const Surface& surface, const u8* fill_data,
                        const Common::Rectangle<u32>& fill_rect) {
    OpenGLState prev_state = OpenGLState::GetCurState();
    OpenGLState state;
    state.scissor.enabled = true;
    state.scissor.x = static_cast<GLint>(fill_rect.left);
    state.scissor.y = static_cast<GLint>(fill_rect.bottom);
    state.scissor.width = static_cast<GLsizei>(fill_rect.GetWidth());
    state.scissor.height = static_cast<GLsizei>(fill_rect.GetHeight());
    auto rasterizer = dynamic_cast<RasterizerOpenGL*>(VideoCore::Rasterizer());

    surface->InvalidateAllWatcher();

    if (surface->type == SurfaceType::Color || surface->type == SurfaceType::Texture) {
#ifdef CARA_ANDROID_GLES_ATLAS
        if (!rasterizer->TryBindColorFillFramebuffer(state, surface))
#endif
            rasterizer->BindFramebufferColor(state, surface);

        Pica::Texture::TextureInfo tex_info{};
        tex_info.format = static_cast<Pica::TexturingRegs::TextureFormat>(surface->pixel_format);
        Common::Vec4<u8> color = Pica::Texture::LookupTexture(fill_data, 0, 0, tex_info);

        std::array<GLfloat, 4> color_values = {color.x / 255.f, color.y / 255.f, color.z / 255.f,
                                               color.w / 255.f};

        state.color_mask.red_enabled = GL_TRUE;
        state.color_mask.green_enabled = GL_TRUE;
        state.color_mask.blue_enabled = GL_TRUE;
        state.color_mask.alpha_enabled = GL_TRUE;
        state.SubApply();
        glClearBufferfv(GL_COLOR, 0, &color_values[0]);
    } else if (surface->type == SurfaceType::Depth) {
        rasterizer->BindFramebufferDepth(state, surface);

        u32 value_32bit = 0;
        GLfloat value_float;

        if (surface->pixel_format == SurfaceParams::PixelFormat::D16) {
            std::memcpy(&value_32bit, fill_data, 2);
            value_float = value_32bit / 65535.0f; // 2^16 - 1
        } else if (surface->pixel_format == SurfaceParams::PixelFormat::D24) {
            std::memcpy(&value_32bit, fill_data, 3);
            value_float = value_32bit / 16777215.0f; // 2^24 - 1
        }

        state.depth.write_mask = GL_TRUE;
        state.SubApply();
        glClearBufferfv(GL_DEPTH, 0, &value_float);
    } else if (surface->type == SurfaceType::DepthStencil) {
        rasterizer->BindFramebufferDepthStencil(state, surface);

        u32 value_32bit;
        std::memcpy(&value_32bit, fill_data, sizeof(u32));

        GLfloat value_float = (value_32bit & 0xFFFFFF) / 16777215.0f; // 2^24 - 1
        GLint value_int = (value_32bit >> 24);

        state.depth.write_mask = GL_TRUE;
        state.stencil.write_mask = -1;
        state.SubApply();
        glClearBufferfi(GL_DEPTH_STENCIL, 0, value_float, value_int);
    }
    prev_state.SubApply();
    return true;
}

bool CachedSurface::CanFill(const SurfaceParams& dest_surface,
                            SurfaceInterval fill_interval) const {
    if (type == SurfaceType::Fill && IsRegionValid(fill_interval) &&
        boost::icl::first(fill_interval) >= addr &&
        boost::icl::last_next(fill_interval) <= end && // dest_surface is within our fill range
        dest_surface.FromInterval(fill_interval).GetInterval() ==
            fill_interval) { // make sure interval is a rectangle in dest surface
        if (fill_size * 8 != dest_surface.GetFormatBpp()) {
            // Check if bits repeat for our fill_size
            const u32 dest_bytes_per_pixel = std::max(dest_surface.GetFormatBpp() / 8, 1u);
            std::vector<u8> fill_test(fill_size * dest_bytes_per_pixel);

            for (u32 i = 0; i < dest_bytes_per_pixel; ++i)
                std::memcpy(&fill_test[i * fill_size], &fill_data[0], fill_size);

            for (u32 i = 0; i < fill_size; ++i)
                if (std::memcmp(&fill_test[dest_bytes_per_pixel * i], &fill_test[0],
                                dest_bytes_per_pixel) != 0)
                    return false;

            if (dest_surface.GetFormatBpp() == 4 && (fill_test[0] & 0xF) != (fill_test[0] >> 4))
                return false;
        }
        return true;
    }
    return false;
}

bool CachedSurface::CanCopy(const SurfaceParams& dest_surface,
                            SurfaceInterval copy_interval) const {
    SurfaceParams subrect_params = dest_surface.FromInterval(copy_interval);
    ASSERT(subrect_params.GetInterval() == copy_interval);
    if (CanSubRect(subrect_params))
        return true;

    if (CanFill(dest_surface, copy_interval))
        return true;

    return false;
}

void RasterizerCacheOpenGL::CopySurface(const Surface& src_surface, const Surface& dst_surface,
                                        SurfaceInterval copy_interval) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    OwnerChainTrace::CostScope transfer_cost([&] { return std::array<OwnerChainTrace::U,4>{4,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(dst_surface?dst_surface->remap_trace_id:0); });
#endif
    MICROPROFILE_SCOPE(OpenGL_CopySurface);

    SurfaceParams subrect_params = dst_surface->FromInterval(copy_interval);
    ASSERT(subrect_params.GetInterval() == copy_interval);

    ASSERT(src_surface != dst_surface);

    // This is only called when CanCopy is true, no need to run checks here
    if (src_surface->type == SurfaceType::Fill) {
        // FillSurface needs a 4 bytes buffer
        const u32 fill_offset =
            (boost::icl::first(copy_interval) - src_surface->addr) % src_surface->fill_size;
        std::array<u8, 4> fill_buffer;

        u32 fill_buff_pos = fill_offset;
        for (int i : {0, 1, 2, 3})
            fill_buffer[i] = src_surface->fill_data[fill_buff_pos++ % src_surface->fill_size];

        FillSurface(dst_surface, &fill_buffer[0], dst_surface->GetScaledSubRect(subrect_params));
        return;
    }
    if (src_surface->CanSubRect(subrect_params)) {
        // Native-only alternate API for this same required rectangle. No owner
        // selection, validation or guest work is omitted. The two experimental
        // backends are intentionally mutually exclusive.
        static const bool native_copytex = [] {
            const char* value = std::getenv("CARA_NATIVE_COPYTEX_SURFACE_COPY");
            return value && std::strcmp(value, "1") == 0;
        }();
        static const bool requested_shader_copy = [] {
            const char* value = std::getenv("CARA_NATIVE_SHADER_SURFACE_COPY");
            return value && std::strcmp(value, "1") == 0;
        }();
        if (!GLES && native_copytex && requested_shader_copy)
            throw std::runtime_error("Native CopyTex and shader copy experiments are mutually exclusive");
        if (native_copytex && !GLES &&
            !(GLAD_GL_ARB_copy_image && glCopyImageSubData) &&
            src_surface->type == SurfaceType::Color && dst_surface->type == SurfaceType::Color &&
            src_surface->pixel_format == PixelFormat::RGBA8 &&
            dst_surface->pixel_format == PixelFormat::RGBA8 &&
            src_surface->res_scale == 1 && dst_surface->res_scale == 1 &&
            src_surface->is_tiled == dst_surface->is_tiled &&
            !src_surface->custom_tex_info && !dst_surface->custom_tex_info &&
            src_surface->texture.handle != 0 && dst_surface->texture.handle != 0 &&
            src_surface->texture.handle != dst_surface->texture.handle &&
            src_surface->IsRegionValid(copy_interval) && dst_surface->CanSubRect(subrect_params)) {
            const auto source_rect = src_surface->GetScaledSubRect(subrect_params);
            const auto destination_rect = dst_surface->GetScaledSubRect(subrect_params);
            const auto positive_in_bounds = [](const auto& rect, const Surface& surface) {
                return rect.left < rect.right && rect.bottom < rect.top &&
                       rect.right <= surface->GetScaledWidth() &&
                       rect.top <= surface->GetScaledHeight() &&
                       rect.right <= static_cast<u32>(std::numeric_limits<GLint>::max()) &&
                       rect.top <= static_cast<u32>(std::numeric_limits<GLint>::max());
            };
            if (positive_in_bounds(source_rect, src_surface) &&
                positive_in_bounds(destination_rect, dst_surface) &&
                source_rect.GetWidth() == destination_rect.GetWidth() &&
                source_rect.GetHeight() == destination_rect.GetHeight()) {
                const bool checked = NativeCopyRuntimeQueriesEnabled();
                if (checked && glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Native CopyTex rejected preexisting GL error");
                // The tracker has no active texture field. Preserve raw active
                // unit with one query; texture0/read-FBO use tracked restoration.
                GLint previous_active = GL_TEXTURE0;
                glGetIntegerv(GL_ACTIVE_TEXTURE, &previous_active);
                const GLuint previous_read = OpenGLState::BindReadFramebuffer(g_read_framebuffer.handle);
                const GLuint previous_texture = OpenGLState::BindTexture2D(0, dst_surface->texture.handle);
                SCOPE_EXIT({
                    OpenGLState::BindTexture2D(0, previous_texture);
                    glActiveTexture(static_cast<GLenum>(previous_active));
                    OpenGLState::BindReadFramebuffer(previous_read);
                });
                glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                       GL_TEXTURE_2D, src_surface->texture.handle, 0);
                glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                       GL_TEXTURE_2D, 0, 0);
                glReadBuffer(GL_COLOR_ATTACHMENT0);
                if (checked && glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    throw std::runtime_error("Native CopyTex read framebuffer is incomplete");
                glCopyTexSubImage2D(GL_TEXTURE_2D, 0, destination_rect.left, destination_rect.bottom,
                                   source_rect.left, source_rect.bottom,
                                   source_rect.GetWidth(), source_rect.GetHeight());
                if (checked && glGetError() != GL_NO_ERROR)
                    throw std::runtime_error("Native CopyTex surface copy failed");
                ++native_copytex_surface_copy_calls;
                return;
            }
        }
        // Existing shader backend, unchanged when selected alone.
        static const bool native_shader_copy = [] {
            const char* value = std::getenv("CARA_NATIVE_SHADER_SURFACE_COPY");
            return value && std::strcmp(value, "1") == 0;
        }();
        if (native_shader_copy && !GLES &&
            !(GLAD_GL_ARB_copy_image && glCopyImageSubData) &&
            src_surface->type == SurfaceType::Color && dst_surface->type == SurfaceType::Color &&
            src_surface->pixel_format == PixelFormat::RGBA8 &&
            dst_surface->pixel_format == PixelFormat::RGBA8 &&
            src_surface->res_scale == 1 && dst_surface->res_scale == 1 &&
            !src_surface->custom_tex_info && !dst_surface->custom_tex_info &&
            src_surface->texture.handle != 0 && dst_surface->texture.handle != 0 &&
            src_surface->texture.handle != dst_surface->texture.handle &&
            src_surface->IsRegionValid(copy_interval) && dst_surface->CanSubRect(subrect_params)) {
            if (glGetError() != GL_NO_ERROR)
                throw std::runtime_error("Native texture copy rejected preexisting GL error");
            if (!surface_remapper) surface_remapper = std::make_unique<SurfaceRemapper>();
            if (surface_remapper->RemapRGBA8(src_surface->texture.handle, *src_surface,
                    dst_surface->texture.handle, *dst_surface,
                    dst_surface->GetScaledSubRect(subrect_params), true)) {
                ++native_shader_surface_copy_calls;
                return;
            }
        }
        BlitTextures(src_surface, src_surface->GetScaledSubRect(subrect_params), dst_surface,
                     dst_surface->GetScaledSubRect(subrect_params));
        return;
    }
    UNREACHABLE();
}

void CachedSurface::LoadGLBuffer(PAddr load_start, PAddr load_end) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    OwnerChainTrace::CostScope transfer_cost([&] { return std::array<OwnerChainTrace::U,4>{6,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(remap_trace_id); });
#endif
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Load);
    ASSERT(type != SurfaceType::Fill);

    const u8* const texture_src_data = VideoCore::Memory()->GetPhysicalPointer(addr);
    if (texture_src_data == nullptr)
        return;

    if (gl_buffer.empty()) {
        gl_buffer.resize(width * height * GetGLBytesPerPixel(pixel_format));
    }

    // TODO: Should probably be done in ::Memory:: and check for other regions too
    if (load_start < Memory::VRAM_VADDR_END && load_end > Memory::VRAM_VADDR_END)
        load_end = Memory::VRAM_VADDR_END;

    if (load_start < Memory::VRAM_VADDR && load_end > Memory::VRAM_VADDR)
        load_start = Memory::VRAM_VADDR;

    ASSERT(load_start >= addr && load_end <= end);
    const u32 start_offset = load_start - addr;

    if (!is_tiled) {
        ASSERT(type == SurfaceType::Color || type == SurfaceType::Depth || type == SurfaceType::DepthStencil);
        if (pixel_format == PixelFormat::D24 || pixel_format == PixelFormat::D24S8) {
            const u32 guest_bpp = GetFormatBpp() / 8;
            for (u32 pixel = start_offset / guest_bpp;
                 pixel < (load_end - addr + guest_bpp - 1) / guest_bpp; ++pixel) {
                const u8* source = texture_src_data + size_t(pixel) * guest_bpp;
                u8* target = gl_buffer.data() + size_t(pixel) * 4;
                if (pixel_format == PixelFormat::D24S8) {
                    target[0]=source[3]; target[1]=source[0]; target[2]=source[1]; target[3]=source[2];
                } else {
                    target[0]=0; target[1]=source[0]; target[2]=source[1]; target[3]=source[2];
                }
            }
            return;
        }
        // TODO(liushuyu): check if the byteswap here is 100% correct, cannot fully test this
        if (pixel_format == PixelFormat::RGBA8) {
            for (std::size_t i = start_offset; i < load_end - addr; i += 4) {
                gl_buffer[i] = texture_src_data[i + 3];
                gl_buffer[i + 1] = texture_src_data[i + 2];
                gl_buffer[i + 2] = texture_src_data[i + 1];
                gl_buffer[i + 3] = texture_src_data[i];
            }
        } else if (pixel_format == PixelFormat::RGB8) {
            for (std::size_t i = start_offset; i < load_end - addr; i += 3) {
                gl_buffer[i] = texture_src_data[i + 2];
                gl_buffer[i + 1] = texture_src_data[i + 1];
                gl_buffer[i + 2] = texture_src_data[i];
            }
        } else {
            std::memcpy(&gl_buffer[start_offset], texture_src_data + start_offset,
                        load_end - load_start);
        }
    } else {
        if (type == SurfaceType::Texture) {
            Pica::Texture::TextureInfo tex_info;
            tex_info.width = width;
            tex_info.height = height;
            tex_info.format = static_cast<Pica::TexturingRegs::TextureFormat>(pixel_format);
            tex_info.SetDefaultStride();
            tex_info.physical_address = addr;

            const SurfaceInterval load_interval(load_start, load_end);
            const auto rect = GetSubRect(FromInterval(load_interval));
            ASSERT(FromInterval(load_interval).GetInterval() == load_interval);

            for (unsigned y = rect.bottom; y < rect.top; ++y) {
                for (unsigned x = rect.left; x < rect.right; ++x) {
                    auto vec4 =
                        Pica::Texture::LookupTexture(texture_src_data, x, height - 1 - y, tex_info);
                    const std::size_t offset = (x + (width * y)) * 4;
                    std::memcpy(&gl_buffer[offset], vec4.AsArray(), 4);
                }
            }
        } else {
            morton_to_gl_fns[static_cast<std::size_t>(pixel_format)](stride, height, &gl_buffer[0],
                                                                     addr, load_start, load_end);
        }
    }
}

void CachedSurface::FlushGLBuffer(PAddr flush_start, PAddr flush_end) {
    u8* const dst_buffer = VideoCore::Memory()->GetPhysicalPointer(addr);
    if (dst_buffer == nullptr)
        return;

    // TODO: Should probably be done in ::Memory:: and check for other regions too
    // same as loadglbuffer()
    if (flush_start < Memory::VRAM_VADDR_END && flush_end > Memory::VRAM_VADDR_END)
        flush_end = Memory::VRAM_VADDR_END;

    if (flush_start < Memory::VRAM_VADDR && flush_end > Memory::VRAM_VADDR)
        flush_start = Memory::VRAM_VADDR;

    ASSERT(flush_start >= addr && flush_end <= end);
    const u32 start_offset = flush_start - addr;
    const u32 end_offset = flush_end - addr;

    if (type == SurfaceType::Fill) {
        const u32 coarse_start_offset = start_offset - (start_offset % fill_size);
        const u32 backup_bytes = start_offset % fill_size;
        std::array<u8, 4> backup_data;
        if (backup_bytes)
            std::memcpy(&backup_data[0], &dst_buffer[coarse_start_offset], backup_bytes);

        for (u32 offset = coarse_start_offset; offset < end_offset; offset += fill_size) {
            std::memcpy(&dst_buffer[offset], &fill_data[0],
                        std::min(fill_size, end_offset - offset));
        }

        if (backup_bytes)
            std::memcpy(&dst_buffer[coarse_start_offset], &backup_data[0], backup_bytes);
    } else if (!is_tiled) {
        ASSERT(type == SurfaceType::Color || type == SurfaceType::Depth || type == SurfaceType::DepthStencil);
        if (pixel_format == PixelFormat::D24 || pixel_format == PixelFormat::D24S8) {
            const u32 guest_bpp = GetFormatBpp() / 8;
            for (u32 i=start_offset; i<end_offset; ++i) {
                const u32 pixel=i/guest_bpp, component=i%guest_bpp;
                const u32 source_component=pixel_format==PixelFormat::D24S8 ? (component+1)%4 : component+1;
                dst_buffer[i]=gl_buffer[size_t(pixel)*4+source_component];
            }
        } else if (pixel_format == PixelFormat::RGBA8 || pixel_format == PixelFormat::RGB8) {
            // Dirty ownership can split inside a pixel after a CPU byte write.
            // Do not overwrite the neighboring CPU-owned bytes when flushing it.
            if (pixel_format == PixelFormat::RGBA8)
                FlushLinearSwapped<4>(dst_buffer, gl_buffer.data(), start_offset, end_offset);
            else
                FlushLinearSwapped<3>(dst_buffer, gl_buffer.data(), start_offset, end_offset);
        } else {
            std::memcpy(dst_buffer + start_offset, &gl_buffer[start_offset], flush_end - flush_start);
        }
    } else {
        gl_to_morton_fns[static_cast<std::size_t>(pixel_format)](stride, height, &gl_buffer[0],
                                                                 addr, flush_start, flush_end);
    }
}

const Core::CustomTexInfo* CachedSurface::LoadCustomTexture(u64 tex_hash) {
    auto& custom_tex_cache = Core::System::GetInstance().CustomTexCache();
    return custom_tex_cache.LoadTexture(tex_hash);
}

void CachedSurface::UploadGLTexture(const Common::Rectangle<u32>& rect,
                                    FormatReinterpreterOpenGL* depth_transfer) {
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Upload);
    // Required for rect to function properly with custom textures
    Common::Rectangle custom_rect = rect;
    PixelFormat custom_format = pixel_format;

    if (Settings::values.custom_textures && pixel_format < PixelFormat::D16) {
        u64 tex_hash = Common::TextureHash64(gl_buffer.data(), gl_buffer.size());
        if (!custom_tex_info || custom_tex_info->hash != tex_hash) {
            custom_tex_info = LoadCustomTexture(tex_hash);
        }
        if (custom_tex_info) {
            // always going to be using rgba8
            custom_format = PixelFormat::RGBA8;
            custom_rect.left = (custom_rect.left * custom_tex_info->width) / width;
            custom_rect.top = (custom_rect.top * custom_tex_info->height) / height;
            custom_rect.right = (custom_rect.right * custom_tex_info->width) / width;
            custom_rect.bottom = (custom_rect.bottom * custom_tex_info->height) / height;
        }
    }

    // Load data from memory to the surface
    u32 bytes_per_pixel = GetGLBytesPerPixel(custom_format);
    GLint x0 = static_cast<GLint>(custom_rect.left);
    GLint y0 = static_cast<GLint>(custom_rect.bottom);
    std::size_t buffer_offset = (y0 * stride + x0) * bytes_per_pixel;

    const FormatTuple& tuple = GetFormatTuple(custom_format);
    GLuint target_tex = texture.handle;

    // Depth uploads consume client bytes with canonical unpack state, including
    // callers that left an unpack PBO or nonzero skips bound.
    const bool depth_upload = pixel_format == PixelFormat::D16 || pixel_format == PixelFormat::D24 ||
                              pixel_format == PixelFormat::D24S8;
    if (depth_upload && (rect.right <= rect.left || rect.top <= rect.bottom ||
        rect.right > stride || rect.top > height ||
        (u64(rect.top - 1) * stride + rect.right) > gl_buffer.size() / bytes_per_pixel)) {
        throw std::runtime_error("Depth RAM upload source rectangle is out of bounds");
    }
    GLint unpack_buffer=0, unpack_alignment=4, unpack_row=0, unpack_skip_rows=0, unpack_skip_pixels=0;
    if (depth_upload) {
        glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&unpack_buffer);
        glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpack_alignment);
        glGetIntegerv(GL_UNPACK_ROW_LENGTH,&unpack_row);
        glGetIntegerv(GL_UNPACK_SKIP_ROWS,&unpack_skip_rows);
        glGetIntegerv(GL_UNPACK_SKIP_PIXELS,&unpack_skip_pixels);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        glPixelStorei(GL_UNPACK_ALIGNMENT,1);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,0); glPixelStorei(GL_UNPACK_SKIP_PIXELS,0);
    }
    SCOPE_EXIT({ if (depth_upload) {
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack_buffer);
        glPixelStorei(GL_UNPACK_ALIGNMENT,unpack_alignment);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,unpack_row);
        glPixelStorei(GL_UNPACK_SKIP_ROWS,unpack_skip_rows);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS,unpack_skip_pixels);
    } });
    // If not 1x scale, create 1x texture that we will blit from to replace texture subrect in
    // surface
    OGLTexture unscaled_tex;
    if (res_scale != 1) {
        x0 = 0;
        y0 = 0;
        unscaled_tex.Create();
        if (custom_tex_info) {
            AllocateSurfaceTexture(unscaled_tex.handle, tuple, custom_tex_info->width, custom_tex_info->height);
        } else {
            AllocateSurfaceTexture(unscaled_tex.handle, tuple, rect.GetWidth(), rect.GetHeight());
        }
        target_tex = unscaled_tex.handle;
    } else if (custom_tex_info) {
        AllocateSurfaceTexture(texture.handle, tuple, custom_tex_info->width, custom_tex_info->height);
    }

    const u8* upload_data=gl_buffer.data()+buffer_offset;
    if (!GLES && pixel_format == PixelFormat::D24 && !custom_tex_info) {
        depth_upload_buffer.resize(size_t(stride)*height);
        for (u32 y=rect.bottom; y<rect.top; ++y) for (u32 x=rect.left; x<rect.right; ++x) {
            const size_t index=size_t(y)*stride+x;
            const u8* bytes=gl_buffer.data()+index*4;
            const u32 z=u32(bytes[1]) | (u32(bytes[2])<<8) | (u32(bytes[3])<<16);
            // GL_UNSIGNED_INT is UNORM32; zero extending UNORM24 loses 8 bits
            // of scale. Keep canonical CPU/guest staging separate from upload.
            depth_upload_buffer[index]=(z<<8)|(z>>16);
        }
        upload_data=reinterpret_cast<const u8*>(depth_upload_buffer.data())+buffer_offset;
    }
    GLuint old_tex = OpenGLState::BindTexture2D(0, target_tex);
    if (GLES && (pixel_format == PixelFormat::D24 || pixel_format == PixelFormat::D24S8)) {
        // Packed D24 uploads on Apple GLES can collapse adjacent guest depths.
        // Integer texels and exact fragment depth writes preserve every code.
        const Common::Rectangle<u32> target_rect{
            u32(x0), u32(y0) + rect.GetHeight(), u32(x0) + rect.GetWidth(), u32(y0)};
        const u32 target_width = unscaled_tex.handle ? rect.GetWidth() : GetScaledWidth();
        const u32 target_height = unscaled_tex.handle ? rect.GetHeight() : GetScaledHeight();
        if (!depth_transfer || buffer_offset > gl_buffer.size() ||
            !depth_transfer->UploadDepthChecked(target_tex, pixel_format, target_rect,
                gl_buffer.data() + buffer_offset, gl_buffer.size() - buffer_offset,
                stride, target_width, target_height)) {
            throw std::runtime_error("Exact depth RAM upload failed; surface remains invalid");
        }
    } else if (custom_tex_info) {
        glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(custom_tex_info->width));
        glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, custom_tex_info->width, custom_tex_info->height,
                        GL_RGBA, GL_UNSIGNED_BYTE, custom_tex_info->tex.data());
    } else {
        glPixelStorei(GL_UNPACK_ROW_LENGTH, static_cast<GLint>(stride));
        glTexSubImage2D(GL_TEXTURE_2D, 0, x0, y0, static_cast<GLsizei>(rect.GetWidth()),
                        static_cast<GLsizei>(rect.GetHeight()), tuple.format, tuple.type,
                        upload_data);
    }
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    OpenGLState::BindTexture2D(0, old_tex);

    if (unscaled_tex.handle) {
        auto scaled_rect = rect;
        scaled_rect.left *= res_scale;
        scaled_rect.top *= res_scale;
        scaled_rect.right *= res_scale;
        scaled_rect.bottom *= res_scale;
        BlitTextures(unscaled_tex.handle, {0, custom_rect.GetHeight(), custom_rect.GetWidth(), 0},
                     texture.handle, scaled_rect, type);
    }

    InvalidateAllWatcher();
}

void CachedSurface::DownloadGLTexture(const Common::Rectangle<u32>& rect) {
    Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::SurfaceDownload);
    u32 bytes_per_pixel = GetGLBytesPerPixel(pixel_format);
    const bool repack_color = GLES && type == SurfaceType::Color && pixel_format != PixelFormat::RGBA8;
    Cara::TextureCopyTrace::DownloadSurface(*this, rect.left, rect.bottom, rect.GetWidth(), rect.GetHeight(),
        std::uint64_t(rect.GetWidth()) * rect.GetHeight() * (repack_color ? 4 : bytes_per_pixel));
    Cara::TextureCopyTrace::Scope download_phase(Cara::TextureCopyTrace::Phase::Download);
    if (Common::FrameTiming::counters.enabled) {
        ++Common::FrameTiming::counters.surface_download_calls;
        Common::FrameTiming::counters.surface_download_bytes += u64(rect.GetWidth()) * rect.GetHeight() * (repack_color ? 4 : bytes_per_pixel);
    }
    const FormatTuple& tuple = GetFormatTuple(pixel_format);
    if (gl_buffer.empty()) {
        gl_buffer.resize(stride * height * bytes_per_pixel);
    }

    GLint x0 = rect.left;
    GLint y0 = rect.bottom;
    GLuint target_tex = texture.handle;

    // If not 1x scale, blit scaled texture to a new 1x texture and use that to flush
    OGLTexture unscaled_tex;
    if (res_scale != 1) {
        auto scaled_rect = rect;
        scaled_rect.left *= res_scale;
        scaled_rect.top *= res_scale;
        scaled_rect.right *= res_scale;
        scaled_rect.bottom *= res_scale;
        unscaled_tex.Create();
        x0 = 0;
        y0 = 0;
        target_tex = unscaled_tex.handle;

        Common::Rectangle<u32> unscaled_tex_rect{0, rect.GetHeight(), rect.GetWidth(), 0};
        AllocateSurfaceTexture(unscaled_tex.handle, tuple, rect.GetWidth(), rect.GetHeight());
        BlitTextures(texture.handle, scaled_rect, unscaled_tex.handle, unscaled_tex_rect, type);
    } else {
        OpenGLState::ResetTexture(target_tex);
    }

    glPixelStorei(GL_PACK_ROW_LENGTH, static_cast<GLint>(stride));
    OpenGLState::BindReadFramebuffer(g_read_framebuffer.handle);
    std::size_t buffer_offset = (rect.bottom * stride + rect.left) * bytes_per_pixel;
    if (type == SurfaceType::Color || type == SurfaceType::Texture) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target_tex,
                               0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0,
                               0);
    } else if (type == SurfaceType::Depth) {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, target_tex,
                               0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, 0, 0);
    } else {
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                               target_tex, 0);
    }
    static const bool wait_trace = [] {
        const char* value = std::getenv("CARA_READBACK_WAIT_TRACE");
        return value && std::strcmp(value, "1") == 0;
    }();
    last_download_wait_seconds = last_download_read_seconds = last_download_pack_seconds = 0;
    // ES only guarantees RGBA/UNSIGNED_BYTE for normalized color readback.
    // Upload tuples such as RGB/UNSIGNED_BYTE and packed 16-bit formats need
    // not be accepted by glReadPixels, even when the framebuffer is complete.
    GLenum read_format = tuple.format;
    GLenum read_type = tuple.type;
    u8* read_destination = &gl_buffer[buffer_offset];
    if (repack_color) {
        rgba_readback_buffer.resize(size_t(rect.GetWidth()) * rect.GetHeight() * 4);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
        read_format = GL_RGBA;
        read_type = GL_UNSIGNED_BYTE;
        read_destination = rgba_readback_buffer.data();
    }
    if (wait_trace) {
        // Diagnostic only: explicitly complete queued GPU work before reading.
        // The remaining read can still include tile export/format conversion.
        auto started = std::chrono::steady_clock::now();
        {
            Common::FrameTiming::Scope wait_timing(Common::FrameTiming::Phase::GPUWait);
            glFinish();
        }
        last_download_wait_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        started = std::chrono::steady_clock::now();
        {
            Common::FrameTiming::Scope read_timing(Common::FrameTiming::Phase::SurfaceReadPixels);
            Cara::TextureCopyTrace::Scope copy_read_phase(Cara::TextureCopyTrace::Phase::ReadPixels);
            glReadPixels(x0, y0, static_cast<GLsizei>(rect.GetWidth()),
                         static_cast<GLsizei>(rect.GetHeight()), read_format, read_type,
                         read_destination);
        }
        last_download_read_seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    } else {
        Common::FrameTiming::Scope read_timing(Common::FrameTiming::Phase::SurfaceReadPixels);
        Cara::TextureCopyTrace::Scope copy_read_phase(Cara::TextureCopyTrace::Phase::ReadPixels);
        glReadPixels(x0, y0, static_cast<GLsizei>(rect.GetWidth()),
                     static_cast<GLsizei>(rect.GetHeight()), read_format, read_type,
                     read_destination);
    }
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    if (repack_color) {
        const bool clock_pack = Common::FrameTiming::counters.clocked;
        const auto started = clock_pack ? Common::FrameTiming::ReadPhaseWallClock()
                                        : std::chrono::steady_clock::time_point{};
        Common::FrameTiming::Scope pack_timing(Common::FrameTiming::Phase::SurfacePack);
        Cara::TextureCopyTrace::Scope copy_pack_phase(Cara::TextureCopyTrace::Phase::Repack);
        const u8* source = rgba_readback_buffer.data();
        for (u32 y = 0; y < rect.GetHeight(); ++y) {
            u8* destination = &gl_buffer[buffer_offset + size_t(y) * stride * bytes_per_pixel];
            for (u32 x = 0; x < rect.GetWidth(); ++x, source += 4, destination += bytes_per_pixel) {
                if (pixel_format == PixelFormat::RGB8) {
                    std::memcpy(destination, source, 3);
                } else {
                    const u16 pixel = pixel_format == PixelFormat::RGB565 ? ColorReadback::PackRGB565(source)
                                    : pixel_format == PixelFormat::RGB5A1 ? ColorReadback::PackRGB5A1(source)
                                                                         : ColorReadback::PackRGBA4(source);
                    std::memcpy(destination, &pixel, sizeof(pixel));
                }
            }
        }
        last_download_pack_seconds = clock_pack ? std::chrono::duration<double>(Common::FrameTiming::ReadPhaseWallClock() - started).count() : 0;
    }
}

void CachedSurface::DumpToFile() {
    if (gl_buffer.empty()) {
        DownloadGLTexture(GetRect());
    }

    const std::string& output = FileUtil::GetUserPath(FileUtil::UserPath::LogDir);
    const auto& image_interface = Core::System::GetInstance().GetImageInterface();
    std::string path =
        fmt::format("{}{:08X}_{}_{}_{}.png", output, addr, width, height, (u32)pixel_format);
    u32 bytes_per_pixel = GetGLBytesPerPixel(pixel_format);
    const FormatTuple& tuple = GetFormatTuple(pixel_format);
    std::vector<u8> pixels(width * height * bytes_per_pixel);
    ConvertToRGBA8888((u32*)pixels.data(), gl_buffer.data(), width * height, tuple.format,
                      tuple.type);
    image_interface->EncodePNG(path, pixels, width, height);
}

GLuint CachedSurface::GetTextureCopyHandle() {
    if (texture_copy.handle == 0) {
        texture_copy.Create();
        AllocateSurfaceTexture(texture_copy.handle, GetFormatTuple(pixel_format), GetScaledWidth(), GetScaledHeight());
    }
#ifdef CARA_IOS_GLES
    const Common::Rectangle<u32> rect{0, GetScaledHeight(), GetScaledWidth(), 0};
    BlitTextures(texture.handle, rect, texture_copy.handle, rect, type);
#else
    if (GLAD_GL_ARB_copy_image && glCopyImageSubData) {
        glCopyImageSubData(texture.handle, GL_TEXTURE_2D, 0, 0, 0, 0, texture_copy.handle, GL_TEXTURE_2D, 0, 0, 0, 0, GetScaledWidth(), GetScaledHeight(), 1);
    } else {
        const Common::Rectangle<u32> rect{0, GetScaledHeight(), GetScaledWidth(), 0};
        BlitTextures(texture.handle, rect, texture_copy.handle, rect, type, true);
    }
#endif
    return texture_copy.handle;
}

enum MatchFlags {
    Invalid = 1,      // Flag that can be applied to other match types, invalid matches require
                      // validation before they can be used
    Exact = 1 << 1,   // Surfaces perfectly match
    SubRect = 1 << 2, // Surface encompasses params
    Copy = 1 << 3,    // Surface we can copy from
    Expand = 1 << 4,  // Surface that can expand params
    TexCopy = 1 << 5  // Surface that will match a display transfer "texture copy" parameters
};

static constexpr MatchFlags operator|(MatchFlags lhs, MatchFlags rhs) {
    return static_cast<MatchFlags>(static_cast<int>(lhs) | static_cast<int>(rhs));
}

/// Get the best surface match (and its match type) for the given flags
template <MatchFlags find_flags>
static Surface FindMatch(const SurfaceCache& surface_cache, const SurfaceParams& params,
                         ScaleMatch match_scale_type,
                         std::optional<SurfaceInterval> validate_interval = std::nullopt,
                         ExactLookupSelection<const CachedSurface*>* selection = nullptr,
                         bool exact_prefilter = false,
                         SurfaceInterval* selected_copy_interval = nullptr) {
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Selection);
    Surface match_surface = nullptr;
    bool match_valid = false;
    u32 match_scale = 0;
    SurfaceInterval match_interval{};
    if constexpr (find_flags & MatchFlags::Copy) {
        if (selected_copy_interval) *selected_copy_interval = {};
    }

    static const bool stable_subrect_ties = [] {
        if constexpr (find_flags == (MatchFlags::SubRect | MatchFlags::Invalid)) {
            return StableSubrectTiesEnabled();
        }
        return false;
    }();
    const bool subrect_prefilter = [] {
        if constexpr (find_flags == (MatchFlags::SubRect | MatchFlags::Invalid)) {
            static const bool enabled = [] {
                const char* value = std::getenv("CARA_SURFACE_SUBRECT_PREFILTER");
                return value && std::strcmp(value, "1") == 0;
            }();
            return enabled;
        }
        return false;
    }();
    for (const auto& pair : RangeFromInterval(surface_cache, params.GetInterval())) {
        for (const auto& surface : pair.second) {
            if (subrect_prefilter) {
                auto& timing = Common::FrameTiming::counters;
                if (timing.enabled) ++timing.surface_subrect_candidates;
                // CanSubRect only examines the surface layout. Keep scale,
                // validity, rank, and iteration order for every survivor.
                if (!surface->CanSubRect(params)) {
                    if (timing.enabled) ++timing.surface_subrect_early_rejects;
                    continue;
                }
            }
            if constexpr (find_flags == (MatchFlags::Exact | MatchFlags::Invalid)) {
                const bool profile = Common::FrameTiming::TextureAcquisitionTracingActive();
                if (profile) ++Common::FrameTiming::counters.texture_exact_candidates;
                if (exact_prefilter || profile) {
                    const bool exact = surface->ExactMatch(params);
                    if (!exact) {
                        if (profile) ++Common::FrameTiming::counters.texture_exact_wrong_layout;
                        if (exact_prefilter) {
                            if (profile) ++Common::FrameTiming::counters.texture_exact_early_rejects;
                            continue;
                        }
                    }
                }
                if (profile) ++Common::FrameTiming::counters.texture_exact_validity_lookups;
            }
            const bool res_scale_matched = match_scale_type == ScaleMatch::Exact
                                               ? (params.res_scale == surface->res_scale)
                                               : (params.res_scale <= surface->res_scale);
            // validity will be checked in GetCopyableInterval
            bool is_valid =
                find_flags & MatchFlags::Copy
                    ? true
                    : surface->IsRegionValid(validate_interval.value_or(params.GetInterval()));

            if (!(find_flags & MatchFlags::Invalid) && !is_valid)
                continue;

            auto IsMatch_Helper = [&](auto check_type, auto match_fn) {
                if (!(find_flags & check_type))
                    return;

                bool matched;
                SurfaceInterval surface_interval;
                std::tie(matched, surface_interval) = match_fn();
                if (!matched)
                    return;

                if (!res_scale_matched && match_scale_type != ScaleMatch::Ignore &&
                    surface->type != SurfaceType::Fill)
                    return;

                // The sink is used only by GetSurface's Exact|Invalid query.
                // Observe all eligible identities, not only winner updates;
                // validity can change later without a structural cache mutation.
                if (selection) selection->Observe(surface.get(), surface->res_scale);

                // Found a match, update only if this is better than the previous one
                auto UpdateMatch = [&] {
                    match_surface = surface;
                    match_valid = is_valid;
                    match_scale = surface->res_scale;
                    match_interval = surface_interval;
                };

                if (surface->res_scale > match_scale) {
                    UpdateMatch();
                    return;
                } else if (surface->res_scale < match_scale) {
                    return;
                }

                if (is_valid && !match_valid) {
                    UpdateMatch();
                    return;
                } else if (is_valid != match_valid) {
                    return;
                }

                if (boost::icl::length(surface_interval) > boost::icl::length(match_interval)) {
                    UpdateMatch();
                }
                else if (match_surface && surface != match_surface &&
                         boost::icl::length(surface_interval) == boost::icl::length(match_interval)) {
#if defined(__ANDROID__)
                    RemapLayoutTrace::Tie(params, *match_surface, *surface,
                        unsigned(find_flags), unsigned(match_scale_type),
                        boost::icl::first(surface_interval), boost::icl::last_next(surface_interval),
                        is_valid, VideoCore::GetCurrentFrame());
#endif
                    if (stable_subrect_ties && PreferStableSubrectTie(*surface, *match_surface))
                        UpdateMatch();
                }
            };
            IsMatch_Helper(std::integral_constant<MatchFlags, MatchFlags::Exact>{}, [&] {
                return std::make_pair(surface->ExactMatch(params), surface->GetInterval());
            });
            IsMatch_Helper(std::integral_constant<MatchFlags, MatchFlags::SubRect>{}, [&] {
                return std::make_pair(subrect_prefilter || surface->CanSubRect(params), surface->GetInterval());
            });
            IsMatch_Helper(std::integral_constant<MatchFlags, MatchFlags::Copy>{}, [&] {
                ASSERT(validate_interval);
                auto copy_interval =
                    params.FromInterval(*validate_interval).GetCopyableInterval(surface);
                bool matched = boost::icl::length(copy_interval & *validate_interval) != 0 &&
                               surface->CanCopy(params, copy_interval);
                return std::make_pair(matched, copy_interval);
            });
            IsMatch_Helper(std::integral_constant<MatchFlags, MatchFlags::Expand>{}, [&] {
                return std::make_pair(surface->CanExpand(params), surface->GetInterval());
            });
            IsMatch_Helper(std::integral_constant<MatchFlags, MatchFlags::TexCopy>{}, [&] {
                return std::make_pair(surface->CanTexCopy(params), surface->GetInterval());
            });
        }
    }
    if constexpr (find_flags & MatchFlags::Copy) {
        if (selected_copy_interval && match_surface) *selected_copy_interval = match_interval;
    }
    return match_surface;
}

// Read-only tight-fit search. The experimental caller supplies separate safety guards.
struct FramebufferCandidateVisits { u64 visited = 0, compatible = 0; };
static Surface FindTightFramebufferCandidate(const SurfaceCache& cache, const SurfaceParams& query,
                                             const SurfaceSet& pending,
                                             FramebufferCandidateVisits& visits) {
    Surface best;
    bool best_valid = false;
    if (query.pixel_format != PixelFormat::RGBA8 || query.type != SurfaceType::Color ||
        !query.size || query.end <= query.addr) return best;
    for (const auto& pair : RangeFromInterval(cache, query.GetInterval())) {
        for (const auto& candidate : pair.second) {
            ++visits.visited; // Interval-map visits, explicitly not unique identities.
            if (!candidate->registered || candidate->custom_tex_info || pending.count(candidate) ||
                candidate->type != SurfaceType::Color || candidate->res_scale != query.res_scale ||
                !candidate->CanSubRect(query)) continue;
            ++visits.compatible;
            const bool valid = candidate->IsRegionValid(query.GetInterval());
            if (!best || candidate->size < best->size ||
                (candidate->size == best->size && valid && !best_valid)) {
                best = candidate;
                best_valid = valid;
            }
        }
    }
    return best;
}

// A query must occupy whole, evenly spaced partitions of this backing. This
// excludes expanded screen views whose padded extents overlap (for example,
// two 512-row views starting 400 rows apart in a 912-row allocation).
static bool WholeFramebufferPartition(const SurfaceParams& backing, const SurfaceParams& query) {
    return query.pixel_format == PixelFormat::RGBA8 && query.type == SurfaceType::Color &&
           query.width && query.height && query.size && query.end > query.addr &&
           query.width == query.stride && backing.width == query.width &&
           backing.stride == query.stride && query.addr >= backing.addr && query.end <= backing.end &&
           backing.height % query.height == 0 && backing.size % query.size == 0 &&
           (query.addr - backing.addr) % query.size == 0;
}

// Fail cheap sampler guards before any surface-map walk. Layouts are stack
// metadata, not acquired textures or hashes. Disabled units are never inspected.
static bool DescribeTightFramebufferSamplers(
    const std::array<Pica::TexturingRegs::FullTextureConfig, 3>& textures,
    std::array<SurfaceParams, 3>& layouts) {
    for (size_t unit = 0; unit < textures.size(); ++unit) {
        const auto& t = textures[unit];
        if (!t.enabled) continue;
        if ((unit == 0 && t.config.type != Pica::TexturingRegs::TextureConfig::Texture2D) ||
            t.config.lod.max_level != 0 || !t.config.width || !t.config.height ||
            (t.config.width % 8) || (t.config.height % 8) || unsigned(t.format) > 13 ||
            !t.config.GetPhysicalAddress()) return false;
        auto& sample = layouts[unit];
        sample.addr = t.config.GetPhysicalAddress();
        sample.width = t.config.width; sample.height = t.config.height;
        sample.is_tiled = true;
        sample.pixel_format = SurfaceParams::PixelFormatFromTextureFormat(t.format);
        sample.UpdateParams();
        if (!sample.size || sample.end <= sample.addr) return false;
    }
    return true;
}

static Surface SelectTightFramebufferBacking(
    const SurfaceCache& cache, const SurfaceParams& query, const SurfaceSet& pending,
    const Surface& legacy, const Surface& depth, const Common::Rectangle<u32>& color_rect,
    const Common::Rectangle<u32>& depth_rect, bool shadow,
    const std::array<Pica::TexturingRegs::FullTextureConfig, 3>& textures) {
    if (shadow || !legacy || !legacy->registered || legacy->custom_tex_info ||
        legacy->res_scale != query.res_scale || legacy->size <= query.size ||
        !WholeFramebufferPartition(*legacy, query) || !legacy->CanSubRect(query) ||
        legacy->GetScaledSubRect(query) != color_rect || (depth && color_rect != depth_rect)) return legacy;
    std::array<SurfaceParams, 3> sampler_layouts{};
    if (!DescribeTightFramebufferSamplers(textures, sampler_layouts)) return legacy;
    FramebufferCandidateVisits ignored;
    auto candidate = FindTightFramebufferCandidate(cache, query, pending, ignored);
    if (!candidate || candidate == legacy || candidate->size >= legacy->size || candidate->max_level ||
        !WholeFramebufferPartition(*candidate, query) ||
        candidate->GetScaledSubRect(query) != color_rect) return legacy;
    for (size_t unit = 0; unit < textures.size(); ++unit)
        if (textures[unit].enabled && candidate->ExactMatch(sampler_layouts[unit])) return legacy;
    return candidate;
}

// Runtime-opt-in, fixed-capacity metadata only. This observes fallback calls,
// not GPU completion or definitive invalidation causality.
struct RasterizerCacheOpenGL::SurfaceUploadTrace {
    static constexpr size_t Capacity = 256;
    struct State {
        std::weak_ptr<CachedSurface> surface;
        u64 generation = 0, fallback_calls = 0, invalidation_count = 0;
        u64 cpu_invalidations = 0, gpu_invalidations = 0;
        u32 created_frame = 0, invalidated_frame = 0;
        PAddr invalid_start = 0, invalid_end = 0;
        // 0 unknown, 1 initial allocation, 2 CPU write, 3 other GPU owner, 4 mixed.
        u32 invalidation = 0;
    };
    static constexpr size_t OwnerCapacity = 8;
    struct Owner {
        SurfaceParams params{};
        u64 generation = 0, invalid_bytes = 0;
        PAddr start = 0, end = 0;
        u32 disposition = 0, texture_handle = 0;
        bool registered = false;
    };
    struct OwnerSnapshot {
        std::array<Owner, OwnerCapacity> owners{};
        size_t count = 0;
        u64 covered_bytes = 0, gap_bytes = 0, depth_export_bytes = 0;
        u64 overflow_fragments = 0, overflow_bytes = 0;
        PAddr invalid_start = 0, invalid_end = 0;
        bool Same(const OwnerSnapshot& other) const {
            if (count != other.count || covered_bytes != other.covered_bytes || gap_bytes != other.gap_bytes ||
                depth_export_bytes != other.depth_export_bytes || overflow_fragments != other.overflow_fragments ||
                overflow_bytes != other.overflow_bytes || invalid_start != other.invalid_start || invalid_end != other.invalid_end) return false;
            for (size_t i = 0; i < count; ++i) {
                const auto& a = owners[i]; const auto& b = other.owners[i];
                if (a.generation != b.generation || a.start != b.start || a.end != b.end ||
                    a.invalid_bytes != b.invalid_bytes || a.disposition != b.disposition ||
                    a.registered != b.registered || a.texture_handle != b.texture_handle ||
                    !a.params.ExactMatch(b.params) || a.params.type != b.params.type ||
                    a.params.res_scale != b.params.res_scale) return false;
            }
            return true;
        }
    };
    struct Totals {
        u64 calls = 0, guest_bytes = 0, gl_bytes = 0;
        u64 dirty_owner_bytes = 0, non_dirty_owned_bytes = 0, depth_export_bytes = 0;
        u64 owner_overflow_fragments = 0, owner_overflow_bytes = 0;
        double load_seconds = 0, upload_seconds = 0;
        void Add(u64 guest, u64 gl, double load, double upload, const OwnerSnapshot& owners) {
            ++calls; guest_bytes += guest; gl_bytes += gl;
            load_seconds += load; upload_seconds += upload;
            dirty_owner_bytes += owners.covered_bytes; non_dirty_owned_bytes += owners.gap_bytes;
            depth_export_bytes += owners.depth_export_bytes;
            owner_overflow_fragments += owners.overflow_fragments; owner_overflow_bytes += owners.overflow_bytes;
        }
    };
    struct Entry {
        SurfaceParams params{};
        u64 generation = 0, frame_group = 0, frames_seen = 0;
        u64 observed_invalidations = 0, cpu_invalidations = 0, gpu_invalidations = 0;
        OwnerSnapshot dirty_owners{};
        u32 created_frame = 0, first_frame = 0, last_frame = 0, invalidated_frame = 0;
        PAddr load_start = 0, load_end = 0, invalid_start = 0, invalid_end = 0;
        Common::Rectangle<u32> rect{};
        u32 invalidation = 0, texture_handle = 0;
        bool first_fallback = false, custom_texture = false, texture_context = false;
        Totals totals{};
    };
    std::array<State, Capacity> states{};
    std::array<Entry, Capacity> entries{};
    size_t entry_count = 0;
    u64 allocations = 0, untracked_allocations = 0, unknown_identity_calls = 0;
    u32 start_frame = 300, end_frame = 1200, min_frame = 0, max_frame = 0;
    Totals totals{}, overflow{};
    explicit SurfaceUploadTrace() {
        const auto frame = [](const char* name, u32 fallback) {
            const char* text = std::getenv(name);
            if (!text || !*text || *text == '-') return fallback;
            char* end = nullptr;
            const auto parsed = std::strtoull(text, &end, 10);
            return end && !*end && parsed <= std::numeric_limits<u32>::max()
                ? static_cast<u32>(parsed) : fallback;
        };
        start_frame = frame("CARA_SURFACE_UPLOAD_TRACE_START_FRAME", 300);
        end_frame = frame("CARA_SURFACE_UPLOAD_TRACE_END_FRAME", 1200);
    }
    bool InWindow(u32 frame) const { return frame >= start_frame && frame < end_frame; }
    State* Find(const Surface& surface) {
        for (auto& state : states) {
            if (state.surface.lock() == surface) return &state;
        }
        return nullptr;
    }
    void Created(const Surface& surface) {
        const auto generation = ++allocations;
        for (auto& state : states) {
            if (!state.surface.expired()) continue;
            state = {};
            state.surface = surface; state.generation = generation;
            state.created_frame = VideoCore::GetCurrentFrame();
            state.invalidated_frame = state.created_frame;
            state.invalidation = 1; state.invalidation_count = 1;
            state.invalid_start = surface->addr; state.invalid_end = surface->end;
            return;
        }
        ++untracked_allocations;
    }
    void Invalidated(const Surface& surface, PAddr start, PAddr end, bool gpu_owner) {
        if (auto* state = Find(surface)) {
            const u32 reason = gpu_owner ? 3 : 2;
            if (gpu_owner) ++state->gpu_invalidations; else ++state->cpu_invalidations;
            if (state->invalidation_count) {
                // Multiple observed events, including a still-unconsumed initial
                // allocation. The envelope is metadata, not an exact dirty set.
                state->invalidation = 4;
                state->invalid_start = std::min(state->invalid_start, start);
                state->invalid_end = std::max(state->invalid_end, end);
            } else {
                state->invalidation = reason;
                state->invalid_start = start; state->invalid_end = end;
            }
            ++state->invalidation_count;
            state->invalidated_frame = VideoCore::GetCurrentFrame();
        }
    }
    OwnerSnapshot SnapshotOwners(const SurfaceMap& dirty_regions, const SurfaceInterval& requested,
                                 const SurfaceInterval& invalid) {
        OwnerSnapshot result;
        result.invalid_start = boost::icl::first(invalid);
        result.invalid_end = boost::icl::last_next(invalid);
        for (const auto& pair : RangeFromInterval(dirty_regions, requested)) {
            const auto span = pair.first & requested;
            const auto bytes = boost::icl::length(span);
            result.covered_bytes += bytes;
            const auto& surface = pair.second;
            const bool depth_export = surface && GLES && surface->type != SurfaceType::Fill && surface->pixel_format >= PixelFormat::D16;
            if (depth_export) result.depth_export_bytes += bytes;
            if (result.count == OwnerCapacity) {
                ++result.overflow_fragments; result.overflow_bytes += bytes; continue;
            }
            auto& owner = result.owners[result.count++];
            owner.start = boost::icl::first(span); owner.end = boost::icl::last_next(span);
            if (!surface) continue;
            owner.params = *surface;
            if (auto* state = Find(surface)) owner.generation = state->generation;
            owner.texture_handle = surface->texture.handle; owner.registered = surface->registered;
            owner.disposition = depth_export ? 3 : surface->type == SurfaceType::Fill ? 2 : 1;
            const auto invalid_regions = surface->invalid_regions & span;
            for (const auto& region : invalid_regions) owner.invalid_bytes += boost::icl::length(region);
        }
        const auto requested_bytes = boost::icl::length(requested);
        result.gap_bytes = requested_bytes >= result.covered_bytes ? requested_bytes - result.covered_bytes : 0;
        return result;
    }
    void Record(const Surface& surface, PAddr start, PAddr end,
                const Common::Rectangle<u32>& rect, double load, double upload,
                const OwnerSnapshot& owners) {
        const u32 frame = VideoCore::GetCurrentFrame();
        auto* state = Find(surface);
        const u64 generation = state ? state->generation : 0;
        const bool first = state && state->fallback_calls == 0;
        const bool custom = surface->custom_tex_info != nullptr;
        const bool texture_context = Common::FrameTiming::TextureAcquisitionTracingActive();
        const u32 reason = state ? state->invalidation : 0;
        const u64 invalidations = state ? state->invalidation_count : 0;
        const u64 cpu_invalidations = state ? state->cpu_invalidations : 0;
        const u64 gpu_invalidations = state ? state->gpu_invalidations : 0;
        const u64 guest_bytes = u64(end) - start;
        const u64 gl_bytes = custom
            ? u64(surface->custom_tex_info->width) * surface->custom_tex_info->height * 4
            : u64(rect.GetWidth()) * rect.GetHeight() * CachedSurface::GetGLBytesPerPixel(surface->pixel_format);
        if (state) {
            ++state->fallback_calls;
            state->invalidation = 0; state->invalidation_count = 0;
            state->cpu_invalidations = state->gpu_invalidations = 0;
        }
        if (!InWindow(frame)) return;
        if (!totals.calls) min_frame = max_frame = frame;
        min_frame = std::min(min_frame, frame); max_frame = std::max(max_frame, frame);
        totals.Add(guest_bytes, gl_bytes, load, upload, owners);
        if (!generation) ++unknown_identity_calls;
        const auto same_rect = [&](const Entry& e) {
            return e.rect.left == rect.left && e.rect.right == rect.right &&
                   e.rect.top == rect.top && e.rect.bottom == rect.bottom;
        };
        Entry* entry = nullptr;
        for (size_t i = 0; i < entry_count; ++i) {
            auto& e = entries[i];
            if (e.generation == generation && e.frame_group == frame / 60 &&
                e.params.ExactMatch(*surface) && e.params.type == surface->type &&
                e.params.res_scale == surface->res_scale && e.load_start == start && e.load_end == end &&
                same_rect(e) && e.first_fallback == first && e.custom_texture == custom &&
                e.texture_context == texture_context && e.texture_handle == surface->texture.handle &&
                e.invalidation == reason &&
                e.observed_invalidations == invalidations && e.cpu_invalidations == cpu_invalidations &&
                e.gpu_invalidations == gpu_invalidations && e.dirty_owners.Same(owners) &&
                (!state || (e.invalid_start == state->invalid_start && e.invalid_end == state->invalid_end &&
                            e.invalidated_frame == state->invalidated_frame))) {
                entry = &e; break;
            }
        }
        if (!entry && entry_count < Capacity) {
            entry = &entries[entry_count++];
            entry->params = *surface; entry->generation = generation;
            entry->frame_group = frame / 60; entry->first_frame = entry->last_frame = frame;
            entry->load_start = start; entry->load_end = end; entry->rect = rect;
            entry->first_fallback = first; entry->custom_texture = custom;
            entry->texture_context = texture_context; entry->invalidation = reason;
            entry->observed_invalidations = invalidations; entry->texture_handle = surface->texture.handle;
            entry->cpu_invalidations = cpu_invalidations; entry->gpu_invalidations = gpu_invalidations;
            entry->dirty_owners = owners;
            if (state) {
                entry->created_frame = state->created_frame;
                entry->invalid_start = state->invalid_start; entry->invalid_end = state->invalid_end;
                entry->invalidated_frame = state->invalidated_frame;
            }
        }
        if (!entry) { overflow.Add(guest_bytes, gl_bytes, load, upload, owners); return; }
        entry->first_frame = std::min(entry->first_frame, frame);
        entry->last_frame = std::max(entry->last_frame, frame);
        entry->frames_seen |= u64{1} << (frame % 60);
        entry->totals.Add(guest_bytes, gl_bytes, load, upload, owners);
    }
    void Write() const {
        std::ofstream out(FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "surface-uploads.json");
        const auto write_totals = [&](const Totals& value) {
            out << "{\"calls\":" << value.calls << ",\"requested_guest_bytes\":" << value.guest_bytes
                << ",\"gl_upload_payload_bytes\":" << value.gl_bytes << ",\"load_seconds\":" << value.load_seconds
                << ",\"upload_seconds\":" << value.upload_seconds
                << ",\"preflush_dirty_owner_bytes\":" << value.dirty_owner_bytes
                << ",\"preflush_non_dirty_owned_bytes\":" << value.non_dirty_owned_bytes
                << ",\"preflush_GLES_depth_export_bytes\":" << value.depth_export_bytes
                << ",\"owner_overflow_fragments\":" << value.owner_overflow_fragments
                << ",\"owner_overflow_bytes\":" << value.owner_overflow_bytes << '}';
        };
        out << std::setprecision(12)
            << "{\"kind\":\"validate_surface_guest_ram_fallback_uploads\",\"enabled\":true,\"read_only_diagnostic\":true"
            << ",\"written_frame\":" << VideoCore::GetCurrentFrame()
            << ",\"window_start_inclusive\":" << start_frame << ",\"window_end_exclusive\":" << end_frame
            << ",\"frame_clock\":\"VideoCore::GetCurrentFrame\",\"actual_min_frame\":";
        if (totals.calls) out << min_frame; else out << "null";
        out << ",\"actual_max_frame\":";
        if (totals.calls) out << max_frame; else out << "null";
        out << ",\"aggregate_capacity\":" << Capacity << ",\"identity_capacity\":" << Capacity
            << ",\"observed_surface_allocations_all_frames\":" << allocations
            << ",\"untracked_surface_allocations_all_frames\":" << untracked_allocations
            << ",\"unknown_identity_calls\":" << unknown_identity_calls
            << ",\"invalidation_labels\":[\"unknown\",\"initial_allocation\",\"CPU_write\",\"other_GPU_owner\",\"mixed\"]"
            << ",\"owner_snapshot_capacity\":" << OwnerCapacity
            << ",\"owner_flush_dispositions\":[\"unknown\",\"color_download\",\"fill_CPU_write\",\"GLES_depth_CPU_export\"]"
            << ",\"limitations\":\"Last observed invalidation is context, not proven cause; interval envelopes may contain gaps. Calls and requested bytes do not prove GPU completion, successful RAM load, or GL success. Initial means first fallback for tracked surface lifetime, not first GL use. Frame groups are original VideoCore frame/60, not benchmark refresh IDs.\""
            << ",\"totals\":";
        write_totals(totals); out << ",\"overflow_totals\":"; write_totals(overflow);
        out << ",\"entries\":[";
        for (size_t i = 0; i < entry_count; ++i) {
            const auto& e = entries[i];
            unsigned distinct = 0;
            for (auto mask = e.frames_seen; mask; mask &= mask - 1) ++distinct;
            out << (i ? "," : "") << "{\"allocation_generation\":" << e.generation
                << ",\"identity_known\":" << (e.generation ? "true" : "false")
                << ",\"created_frame\":" << e.created_frame << ",\"texture_handle\":" << e.texture_handle
                << ",\"surface_address\":" << e.params.addr << ",\"surface_end_exclusive\":" << e.params.end
                << ",\"surface_size\":" << e.params.size << ",\"format\":" << unsigned(e.params.pixel_format)
                << ",\"surface_type\":" << unsigned(e.params.type) << ",\"width\":" << e.params.width
                << ",\"height\":" << e.params.height << ",\"stride\":" << e.params.stride
                << ",\"tiled\":" << (e.params.is_tiled ? "true" : "false") << ",\"scale\":" << e.params.res_scale
                << ",\"frame_group_start\":" << e.frame_group * 60 << ",\"first_frame\":" << e.first_frame
                << ",\"last_frame\":" << e.last_frame << ",\"distinct_original_frames\":" << distinct
                << ",\"load_start\":" << e.load_start << ",\"load_end_exclusive\":" << e.load_end
                << ",\"destination_rect\":{\"left\":" << e.rect.left << ",\"right\":" << e.rect.right
                << ",\"bottom\":" << e.rect.bottom << ",\"top\":" << e.rect.top << '}'
                << ",\"first_fallback_for_allocation\":" << (e.first_fallback ? "true" : "false")
                << ",\"custom_texture\":" << (e.custom_texture ? "true" : "false")
                << ",\"inside_texture_acquisition_context\":" << (e.texture_context ? "true" : "false")
                << ",\"last_observed_invalidation\":" << e.invalidation
                << ",\"observed_invalidations_since_previous_fallback\":" << e.observed_invalidations
                << ",\"observed_CPU_invalidation_intervals\":" << e.cpu_invalidations
                << ",\"observed_GPU_invalidation_intervals\":" << e.gpu_invalidations
                << ",\"last_invalidation_frame\":" << e.invalidated_frame
                << ",\"invalidation_envelope_start\":" << e.invalid_start
                << ",\"invalidation_envelope_end_exclusive\":" << e.invalid_end << ",\"totals\":";
            write_totals(e.totals);
            const auto& snapshot = e.dirty_owners;
            out << ",\"preflush_dirty_owners\":{\"covered_bytes\":" << snapshot.covered_bytes
                << ",\"non_dirty_owned_bytes\":" << snapshot.gap_bytes
                << ",\"GLES_depth_export_bytes\":" << snapshot.depth_export_bytes
                << ",\"overflow_fragments\":" << snapshot.overflow_fragments
                << ",\"overflow_bytes\":" << snapshot.overflow_bytes
                << ",\"invalid_interval_start\":" << snapshot.invalid_start
                << ",\"invalid_interval_end_exclusive\":" << snapshot.invalid_end << ",\"owners\":[";
            for (size_t j = 0; j < snapshot.count; ++j) {
                const auto& owner = snapshot.owners[j]; const auto& p = owner.params;
                out << (j ? "," : "") << "{\"allocation_generation\":" << owner.generation
                    << ",\"start\":" << owner.start << ",\"end_exclusive\":" << owner.end
                    << ",\"surface_address\":" << p.addr << ",\"surface_end_exclusive\":" << p.end
                    << ",\"format\":" << unsigned(p.pixel_format) << ",\"surface_type\":" << unsigned(p.type)
                    << ",\"width\":" << p.width << ",\"height\":" << p.height << ",\"stride\":" << p.stride
                    << ",\"tiled\":" << (p.is_tiled ? "true" : "false") << ",\"scale\":" << p.res_scale
                    << ",\"registered\":" << (owner.registered ? "true" : "false")
                    << ",\"owner_invalid_bytes_in_span\":" << owner.invalid_bytes
                    << ",\"flush_disposition\":" << owner.disposition << '}';
            }
            out << "]}}";
        }
        out << "]}\n";
    }
};


// Separate from RAM fallback tracing: only CopySurface calls that returned to
// ValidateSurface. Host enqueue/wait cost, never GPU completion time.
struct RasterizerCacheOpenGL::ValidationCopyTrace {
    using Totals = ValidationCopyProfile::Totals;
    static constexpr size_t DetailCapacity = 512, IdentityCapacity = 256, BucketCapacity = 64;
    // Separate fixed census storage keeps Entry/ValidateSurface's frame unchanged.
    bool quad_uv_plan_enabled=false;
    u64 quad_uv_plan_seen=0;
    size_t quad_uv_plan_count=0;
    struct QuadUVEvent {
        u64 invocation=0,fragment=0;u32 frame=0;
        Cara::GuestGPUTrace::Join::Snapshot join{};
        Cara::QuadUVPlan::Observation observation{};
        Cara::QuadInputCapture::Snapshot inputs{};
        bool full_source_view_geometry_known=false,full_source_view_valid=false;
        Cara::QuadInputCapture::Rect full_source_view_rect{};
    };
    std::array<QuadUVEvent,Cara::QuadUVPlan::SampleCapacity> quad_uv_plan_events{};

    struct Provenance {
        Cara::GuestGPUTrace::Join::Snapshot join{};
        u64 serial = 0, owner_id = 0;
        u32 frame = 0;
        PAddr start = 0, end = 0;
        bool gpu_owner = false, owner_custom = false, owner_registered = false;
        SurfaceInvalidationOrigin origin = SurfaceInvalidationOrigin::Unknown;
        SurfaceParams owner_params{};
        u32 owner_handle = 0;
        SurfaceInvalidationContext draw{};
    };
    struct Identity {
        std::weak_ptr<CachedSurface> surface;
        Provenance last_event{}, own_write{};
        u64 allocation = 0, invalidation = 0;
        u32 created_frame = 0, invalidated_frame = 0;
        PAddr invalid_start = 0, invalid_end = 0;
        // 0 unknown/never observed; 1 CPU, 2 GPU. Observation, not proven cause.
        u32 reason = 0;
    };
    struct Layout {
        SurfaceParams params{};
        u32 handle = 0;
        bool registered = false, custom = false;
        Identity identity{};
    };
    // Raw guest sampler observations only. No GL state/eligibility is inferred.
    struct CopySamplerRaw {
        u32 address = 0, width = 0, height = 0, format = 0;
        u32 type_raw = 0, effective_type = 0, min_filter_raw = 0, mag_filter_raw = 0;
        u32 mip_filter_raw = 0, wrap_s_raw = 0, wrap_t_raw = 0;
        u32 lod_min_raw = 0, lod_max_raw = 0;
        s32 lod_bias_raw_signed = 0;
        bool enabled = false, linear_override_branch_risk = false;
    };
    struct CopySamplerObservation {
        std::array<CopySamplerRaw, 3> units{};
        u32 framebuffer_color_address = 0, framebuffer_depth_address = 0;
        bool known = false, use_linear_filter_setting = false;
    };
    struct View {
        SurfaceParams params{};
        u64 id = 0;
        u32 handle = 0, max_level = 0;
        bool registered = false, custom = false;
    };
    struct DrawAttachments {
        Cara::GuestGPUTrace::Join::Snapshot join{};
        std::weak_ptr<CachedSurface> color, depth;
        View color_view{}, depth_view{};
        bool captured = false, color_present = false, depth_present = false;
    };
    DrawAttachments draw_attachments{};
    struct Entry {
        View intended_color{}, intended_depth{};
        bool attachments_known = false, color_present = false, depth_present = false;
        bool color_alive = false, depth_alive = false;
        bool source_is_intended_color = false, destination_is_intended_color = false;
        bool source_is_intended_depth = false, destination_is_intended_depth = false;
        Layout src{}, dst{};

        CopySamplerObservation sampler_observation{};
        bool source_full_destination_interval_valid = false;
        bool source_contains_full_destination_interval = false;
        bool source_can_subrect_full_destination_view = false;
        u64 invocation = 0, fragment = 0, bytes = 0;
        Cara::GuestGPUTrace::Join::Snapshot join{};
        u32 frame = 0;
        PAddr requested_start = 0, requested_end = 0;
        PAddr invalid_start = 0, invalid_end = 0, actual_start = 0, actual_end = 0;
        Common::Rectangle<u32> src_rect{}, dst_rect{};
        bool fill = false, source_valid = false;
        ValidationCopyProfile::Elapsed wall{}, cpu{};
    };
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((noinline,cold))
#elif defined(_MSC_VER)
    __declspec(noinline)
#endif
    void ObserveQuadUVPlan(const Entry& event,const Surface& source,const Surface& destination) {
        ++quad_uv_plan_seen;
        if(quad_uv_plan_count==quad_uv_plan_events.size())return;
        auto& value=quad_uv_plan_events[quad_uv_plan_count++];
        value.invocation=event.invocation;value.fragment=event.fragment;value.frame=event.frame;value.join=event.join;
        value.observation=Cara::QuadUVPlan::Observe(event.join,Pica::g_state);
        if(Cara::QuadInputCapture::Enabled()) {
            value.inputs=Cara::QuadInputCapture::Current(event.join,value.observation);
            value.full_source_view_valid=event.source_full_destination_interval_valid;
            if(event.source_can_subrect_full_destination_view) {
                const auto rect=source->GetScaledSubRect(*destination);
                value.full_source_view_geometry_known=true;
                value.full_source_view_rect={rect.left,rect.bottom,rect.right,rect.top};
            }
        }
    }
    static void ObserveCopyInputs(Entry& event, const Surface& source,
                                  const Surface& destination) {
        // Surface metadata is already live here; no guest memory or GL query.
        const auto full = destination->GetInterval();
        event.source_full_destination_interval_valid = source->IsRegionValid(full);
        event.source_contains_full_destination_interval =
            source->addr <= destination->addr && source->end >= destination->end;
        event.source_can_subrect_full_destination_view =
            source->CanSubRect(static_cast<const SurfaceParams&>(*destination));
        // A copy outside an actual current Draw scope cannot borrow live regs.
        if (!event.join.gx_valid || !event.join.draw_valid) return;
        auto& observed = event.sampler_observation;
        observed.known = true;
        observed.use_linear_filter_setting = Settings::values.use_linear_filter;
        const auto& regs = Pica::g_state.regs;
        observed.framebuffer_color_address =
            regs.framebuffer.framebuffer.GetColorBufferPhysicalAddress();
        observed.framebuffer_depth_address =
            regs.framebuffer.framebuffer.GetDepthBufferPhysicalAddress();
        const auto textures = regs.texturing.GetTextures();
        for (size_t i = 0; i < observed.units.size(); ++i) {
            const auto& texture = textures[i];
            const auto& config = texture.config;
            auto& unit = observed.units[i];
            unit.enabled = texture.enabled;
            unit.address = config.GetPhysicalAddress();
            unit.width = config.width.Value(); unit.height = config.height.Value();
            unit.format = static_cast<u32>(texture.format);
            unit.type_raw = static_cast<u32>(config.type.Value());
            unit.effective_type = i == 0 ? unit.type_raw :
                static_cast<u32>(Pica::TexturingRegs::TextureConfig::Texture2D);
            unit.min_filter_raw = static_cast<u32>(config.min_filter.Value());
            unit.mag_filter_raw = static_cast<u32>(config.mag_filter.Value());
            unit.mip_filter_raw = static_cast<u32>(config.mip_filter.Value());
            unit.wrap_s_raw = static_cast<u32>(config.wrap_s.Value());
            unit.wrap_t_raw = static_cast<u32>(config.wrap_t.Value());
            unit.lod_min_raw = config.lod.min_level.Value();
            unit.lod_max_raw = config.lod.max_level.Value();
            unit.lod_bias_raw_signed = config.lod.bias.Value();
            // Mirrors only SyncWithConfig's override branch condition. When
            // true that function retains prior sampler filters; actual GL
            // filtering is deliberately NOT invented from these registers.
            unit.linear_override_branch_risk = observed.use_linear_filter_setting &&
                config.mag_filter == Pica::TexturingRegs::TextureConfig::Nearest;
        }
    }
    struct Bucket { Layout src{}, dst{}; bool fill = false; Totals totals{}; };
    struct DamageTotals {
        u64 calls = 0, actual_interval_bytes = 0, hypothetical_interval_bytes = 0;
        u64 hypothetical_reduction_bytes = 0, saturations = 0;
        void Add(u64 actual, u64 proposed) {
            ValidationCopyProfile::Totals checked;
            checked.AddInteger(calls, 1);
            checked.AddInteger(actual_interval_bytes, actual);
            checked.AddInteger(hypothetical_interval_bytes, proposed);
            checked.AddInteger(hypothetical_reduction_bytes, actual - proposed);
            checked.AddInteger(saturations, checked.saturations);
        }
    };
    struct DamageBucket {
        SurfaceParams owner{};
        SurfaceInvalidationOrigin origin = SurfaceInvalidationOrigin::Unknown;
        u32 eligibility = 0;
        bool gpu_owner = false, owner_custom = false;
        DamageTotals totals{};
    };
    std::array<DamageBucket, BucketCapacity> damage_buckets{};
    size_t damage_bucket_count = 0;
    DamageTotals damage_totals{}, damage_overflow{};
    u64 unknown_owner_events = 0;
    u32 damage_min_frame = 0, damage_max_frame = 0;
    std::array<Identity, IdentityCapacity> identities{};
    std::array<Entry, DetailCapacity> details{};
    std::array<Bucket, BucketCapacity> buckets{};
    ValidationCopyProfile::SlotBudget<DetailCapacity> detail_slots;
    size_t bucket_count = 0;
    u64 allocations = 0, untracked_allocations = 0, unknown_identity_uses = 0;
    u64 post_window_allocations = 0;
    u64 invocations = 0, invalidations = 0;
    u32 start = 300, end = 1200, min_frame = 0, max_frame = 0;
    Totals totals{}, detail_overflow{}, bucket_overflow{};
    static constexpr size_t CensusCapacity = 128, FeedbackCapacity = 128;
    struct Sampler {
        SurfaceParams params{};
        u32 raw_type = 0, effective_type = 0, max_level = 0;
        u32 address = 0, width = 0, height = 0, format = 0;
        bool enabled = false, prediction_available = false, exact_proposal_layout = false;
    };
    struct FramebufferEvent {
        SurfaceParams original{}, effective{};
        View legacy{}, proposed{}, depth{};
        std::array<Sampler, 3> samplers{};
        Common::Rectangle<u32> legacy_rect{}, legacy_query_rect{}, proposed_rect{}, depth_rect{};
        u32 frame = 0;
        u64 visits = 0, compatible_visits = 0;
        bool legacy_present = false, proposed_present = false, depth_present = false, depth_requested = false;
        bool changed = false, same_rect = false, depth_compatible = false;
        bool legacy_full_valid = false, legacy_viewport_valid = false;
        bool proposed_full_valid = false, proposed_viewport_valid = false;
        bool feedback_risk = false, mip_or_special_risk = false;
    };
    struct CensusTotals {
        u64 calls = 0, proposal_found = 0, proposal_changed = 0, same_rect_changed = 0;
        u64 same_rect_depth_compatible_changed = 0, guarded_proposal_changed = 0;
        u64 legacy_full_valid = 0, legacy_viewport_valid = 0;
        u64 proposed_full_valid = 0, proposed_viewport_valid = 0;
        u64 feedback_risk = 0, mip_or_special_risk = 0, visits = 0, compatible_visits = 0;
        u64 saturations = 0;
        void Add(const FramebufferEvent& e) {
            ValidationCopyProfile::Totals checked;
            checked.AddInteger(calls, 1);
            checked.AddInteger(proposal_found, e.proposed_present);
            checked.AddInteger(proposal_changed, e.changed);
            checked.AddInteger(same_rect_changed, e.changed && e.same_rect);
            checked.AddInteger(same_rect_depth_compatible_changed, e.changed && e.same_rect && e.depth_compatible);
            checked.AddInteger(guarded_proposal_changed, e.changed && e.same_rect && e.depth_compatible &&
                               !e.feedback_risk && !e.mip_or_special_risk);
            checked.AddInteger(legacy_full_valid, e.legacy_full_valid);
            checked.AddInteger(legacy_viewport_valid, e.legacy_viewport_valid);
            checked.AddInteger(proposed_full_valid, e.proposed_full_valid);
            checked.AddInteger(proposed_viewport_valid, e.proposed_viewport_valid);
            checked.AddInteger(feedback_risk, e.feedback_risk);
            checked.AddInteger(mip_or_special_risk, e.mip_or_special_risk);
            checked.AddInteger(visits, e.visits);
            checked.AddInteger(compatible_visits, e.compatible_visits);
            checked.AddInteger(saturations, checked.saturations);
        }
    };
    struct FeedbackEvent {
        View source{};
        u32 frame = 0, copy_handle = 0;
        u64 texels = 0, bytes = 0;
        bool footprint_valid = false, cold = false;
        ValidationCopyProfile::Elapsed wall{}, cpu{};
    };
    struct FeedbackTotals {
        Totals timing{};
        u64 texels = 0, allocation_attempts = 0, cold_allocations = 0, footprint_failures = 0;
        u64 saturations = 0;
        void Add(const FeedbackEvent& e) {
            timing.Add(e.footprint_valid ? e.bytes : 0, e.wall, e.cpu);
            ValidationCopyProfile::Totals checked;
            checked.AddInteger(texels, e.texels);
            checked.AddInteger(allocation_attempts, e.cold);
            checked.AddInteger(cold_allocations, e.cold && e.copy_handle != 0);
            checked.AddInteger(footprint_failures, !e.footprint_valid);
            checked.AddInteger(saturations, checked.saturations);
        }
    };
    std::array<FramebufferEvent, CensusCapacity> census_details{};
    std::array<FeedbackEvent, FeedbackCapacity> feedback_details{};
    size_t census_count = 0, feedback_count = 0;
    CensusTotals census_totals{}, census_overflow{};
    FeedbackTotals feedback_totals{}, feedback_overflow{};
    std::array<u64, 32> census_classes{};
    u64 census_class_saturations = 0;
    u32 census_min = 0, census_max = 0, feedback_min = 0, feedback_max = 0;
    View Compact(const Surface& surface) {
        View value;
        if (!surface) return value;
        value.params = *surface; value.handle = surface->texture.handle;
        value.registered = surface->registered; value.custom = surface->custom_tex_info != nullptr;
        value.max_level = surface->max_level;
        if (auto* state = Find(surface)) value.id = state->allocation;
        return value;
    }
    void ClearDrawAttachments() { draw_attachments = {}; }
    void RecordDrawAttachments(const Surface& color, const Surface& depth) {
        ClearDrawAttachments();
        if (!InWindow()) return;
        const auto join = Cara::GuestGPUTrace::CurrentValidationCopyJoin();
        if (!join.gx_valid || !join.draw_valid) return;
        draw_attachments.join = join;
        draw_attachments.captured = true;
        draw_attachments.color_present = color != nullptr;
        draw_attachments.depth_present = depth != nullptr;
        // Only two weak control blocks live until the actual Draw scope exits.
        // Neither observation storage nor detail records retain a strong owner.
        if (color) {
            draw_attachments.color = color;
            draw_attachments.color_view = Compact(color);
        }
        if (depth) {
            draw_attachments.depth = depth;
            draw_attachments.depth_view = Compact(depth);
        }
    }
    void ObserveDrawAttachments(Entry& event, const Surface& source,
                                const Surface& destination) const {
        const auto& a = draw_attachments;
        const auto& join = event.join;
        if (!a.captured || !join.gx_valid || !join.draw_valid ||
            a.join.generation != join.generation ||
            a.join.gx.sequence != join.gx.sequence ||
            a.join.anchor.sequence != join.anchor.sequence) return;
        event.attachments_known = true;
        event.color_present = a.color_present; event.depth_present = a.depth_present;
        event.color_alive = a.color_present && !a.color.expired();
        event.depth_alive = a.depth_present && !a.depth.expired();
        event.intended_color = a.color_view; event.intended_depth = a.depth_view;
        const auto same_owner = [](const std::weak_ptr<CachedSurface>& weak,
                                   const Surface& surface) {
            return !weak.expired() && !weak.owner_before(surface) && !surface.owner_before(weak);
        };
        event.source_is_intended_color = event.color_alive && same_owner(a.color, source);
        event.destination_is_intended_color = event.color_alive && same_owner(a.color, destination);
        event.source_is_intended_depth = event.depth_alive && same_owner(a.depth, source);
        event.destination_is_intended_depth = event.depth_alive && same_owner(a.depth, destination);
    }
    void RecordFramebuffer(const FramebufferEvent& e) {
        if (!census_totals.calls) census_min = census_max = e.frame;
        census_min = std::min(census_min, e.frame); census_max = std::max(census_max, e.frame);
        census_totals.Add(e);
        const u32 category = u32(e.changed) | (u32(e.same_rect) << 1) |
            (u32(e.depth_compatible) << 2) | (u32(e.feedback_risk) << 3) |
            (u32(e.mip_or_special_risk) << 4);
        ValidationCopyProfile::Totals checked;
        checked.AddInteger(census_classes[category], 1);
        checked.AddInteger(census_class_saturations, checked.saturations);
        if (census_count < census_details.size()) census_details[census_count++] = e;
        else census_overflow.Add(e);
    }
    void RecordFeedback(const FeedbackEvent& e) {
        if (!feedback_totals.timing.calls) feedback_min = feedback_max = e.frame;
        feedback_min = std::min(feedback_min, e.frame); feedback_max = std::max(feedback_max, e.frame);
        feedback_totals.Add(e);
        if (feedback_count < feedback_details.size()) feedback_details[feedback_count++] = e;
        else feedback_overflow.Add(e);
    }
    static u32 FrameOption(const char* name, u32 fallback) {
        const char* text = std::getenv(name);
        if (!text || !*text || *text == '-') return fallback;
        char* tail = nullptr;
        const auto value = std::strtoull(text, &tail, 10);
        return tail && !*tail && value <= std::numeric_limits<u32>::max()
                   ? static_cast<u32>(value) : fallback;
    }
    ValidationCopyTrace() {
        const char* uv_plan=std::getenv("CARA_QUAD_UV_PLAN_CENSUS");
        quad_uv_plan_enabled=uv_plan && std::string(uv_plan)=="1";
        start = FrameOption("CARA_SURFACE_VALIDATION_COPY_TRACE_START_FRAME", 300);
        end = FrameOption("CARA_SURFACE_VALIDATION_COPY_TRACE_END_FRAME", 1200);
    }
    bool InWindow() const {
        return ValidationCopyProfile::InWindow(VideoCore::GetCurrentFrame(), start, end);
    }
    Identity* Find(const Surface& surface) {
        for (auto& value : identities) {
            if (value.allocation && !value.surface.owner_before(surface) &&
                !surface.owner_before(value.surface)) return &value;
        }
        return nullptr;
    }
    void Created(const Surface& surface) {
        ++allocations;
        if (VideoCore::GetCurrentFrame() >= end) {
            ++post_window_allocations;
            return;
        }
        for (auto& value : identities) {
            if (!value.surface.expired()) continue;
            value = {};
            value.surface = surface;
            value.allocation = allocations;
            value.created_frame = VideoCore::GetCurrentFrame();
            return;
        }
        ++untracked_allocations;
    }
    Provenance BeginInvalidation(const Surface& owner, PAddr first, PAddr last,
                                 SurfaceInvalidationOrigin origin,
                                 const SurfaceInvalidationContext* context) {
        Provenance event;
        event.serial = ++invalidations;
        if (VideoCore::GetCurrentFrame() >= end) return event;
        event.frame = VideoCore::GetCurrentFrame();
        event.join = Cara::GuestGPUTrace::CurrentValidationCopyJoin();
        event.start = first; event.end = last;
        event.gpu_owner = owner != nullptr;
        event.origin = owner ? origin : SurfaceInvalidationOrigin::CPU;
        if (context) event.draw = *context;
        if (owner) {
            event.owner_params = *owner;
            event.owner_handle = owner->texture.handle;
            event.owner_custom = owner->custom_tex_info != nullptr;
            event.owner_registered = owner->registered;
            if (auto* identity = Find(owner)) {
                event.owner_id = identity->allocation;
                identity->own_write = event;
            } else {
                ++unknown_owner_events;
            }
        }
        if (InWindow()) RecordDamage(event);
        return event;
    }
    void RecordDamage(const Provenance& event) {
        if (!damage_totals.calls) damage_min_frame = damage_max_frame = event.frame;
        damage_min_frame = std::min(damage_min_frame, event.frame);
        damage_max_frame = std::max(damage_max_frame, event.frame);
        const u64 actual = u64(event.end) - event.start;
        u64 proposed = actual;
        // 0 no draw, 1 not INCLUDE, 2 shadow, 3 stencil, 4 invalid bounds,
        // 5 actual/proposed interval mismatch, 6 eligible, 7 prototype already active.
        u32 eligibility = 0;
        const auto& c = event.draw;
        const bool is_draw = event.origin == SurfaceInvalidationOrigin::DrawColor ||
                             event.origin == SurfaceInvalidationOrigin::DrawDepth;
        if (event.gpu_owner && is_draw && c.valid && c.damage_narrowing_active) eligibility = 7;
        else if (event.gpu_owner && is_draw && c.valid) {
            eligibility = c.mode != 3 ? 1 : c.shadow ? 2 :
                (c.has_stencil && c.stencil_test && c.stencil_mask != 0) ? 3 : 4;
            const auto result = ScissorDamage::NarrowInclude(c.actual_damage, c.shader_scissor,
                c.mode, c.scale, c.shadow, c.has_stencil && c.stencil_test && c.stencil_mask != 0);
            if (result.eligible) {
                const auto interval_for = [&](ScissorDamage::Rect r) {
                    return event.owner_params.GetSubRectInterval({
                        static_cast<u32>(r.left / c.scale), static_cast<u32>(r.top / c.scale),
                        static_cast<u32>(r.right / c.scale), static_cast<u32>(r.bottom / c.scale)});
                };
                if (u64(c.actual_damage.right) > u64(event.owner_params.width) * c.scale ||
                    u64(c.actual_damage.top) > u64(event.owner_params.height) * c.scale) {
                    eligibility = 5;
                } else {
                    const auto original = interval_for(c.actual_damage);
                    const auto narrowed = interval_for(result.rect);
                    const auto bytes = boost::icl::length(narrowed);
                    const bool subset = !bytes ||
                        (boost::icl::first(narrowed) >= event.start &&
                         boost::icl::last_next(narrowed) <= event.end);
                    if (boost::icl::first(original) == event.start &&
                        boost::icl::last_next(original) == event.end && subset && bytes <= actual) {
                        eligibility = 6;
                        proposed = bytes;
                    } else eligibility = 5;
                }
            }
        }
        damage_totals.Add(actual, proposed);
        for (size_t i = 0; i < damage_bucket_count; ++i) {
            auto& b = damage_buckets[i];
            if (b.origin == event.origin && b.eligibility == eligibility &&
                b.gpu_owner == event.gpu_owner &&
                SameParamsLayout(event.owner_params, event.owner_custom, b.owner, b.owner_custom)) {
                b.totals.Add(actual, proposed);
                return;
            }
        }
        if (damage_bucket_count == damage_buckets.size()) {
            damage_overflow.Add(actual, proposed);
            return;
        }
        auto& b = damage_buckets[damage_bucket_count++];
        b.owner = event.owner_params; b.origin = event.origin;
        b.eligibility = eligibility; b.gpu_owner = event.gpu_owner;
        b.owner_custom = event.owner_custom;
        b.totals.Add(actual, proposed);
    }
    void Invalidated(const Surface& surface, PAddr first, PAddr last, bool gpu,
                     const Provenance& event) {
        if (VideoCore::GetCurrentFrame() >= end) return;
        if (auto* value = Find(surface)) {
            value->invalidation = event.serial;
            value->last_event = event;
            value->invalidated_frame = VideoCore::GetCurrentFrame();
            value->invalid_start = first;
            value->invalid_end = last;
            value->reason = gpu ? 2 : 1;
        }
    }
    Layout Snapshot(const Surface& surface) {
        Layout value;
        value.params = *surface;
        value.handle = surface->texture.handle;
        value.registered = surface->registered;
        value.custom = surface->custom_tex_info != nullptr;
        if (auto* identity = Find(surface)) value.identity = *identity;
        else ++unknown_identity_uses;
        // Records do not even retain a weak control block beyond the identity table.
        value.identity.surface.reset();
        return value;
    }
    static bool CPUTime(u64& ns) {
#if defined(CLOCK_THREAD_CPUTIME_ID)
        timespec value{};
        if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &value) != 0 || value.tv_sec < 0 ||
            value.tv_nsec < 0 || value.tv_nsec >= 1000000000L) return false;
        const auto seconds = static_cast<u64>(value.tv_sec);
        if (seconds > (std::numeric_limits<u64>::max() - value.tv_nsec) / 1000000000ULL)
            return false;
        ns = seconds * 1000000000ULL + value.tv_nsec;
        return true;
#else
        return false;
#endif
    }
    static bool SameParamsLayout(const SurfaceParams& x, bool x_custom,
                                 const SurfaceParams& y, bool y_custom) {
        return x.pixel_format == y.pixel_format && x.type == y.type &&
               x.is_tiled == y.is_tiled && x.stride == y.stride &&
               x.width == y.width && x.height == y.height && x.res_scale == y.res_scale &&
               x_custom == y_custom;
    }
    static bool SameLayout(const Layout& a, const Layout& b) {
        return SameParamsLayout(a.params, a.custom, b.params, b.custom);
    }
    void Record(Entry event) {
        // No payload reads, ownership changes, or lifetime extension.
        if (!totals.calls) min_frame = max_frame = event.frame;
        min_frame = std::min(min_frame, event.frame);
        max_frame = std::max(max_frame, event.frame);
        totals.Add(event.bytes, event.wall, event.cpu);
        if (detail_slots.Take()) details[detail_slots.used - 1] = event;
        else detail_overflow.Add(event.bytes, event.wall, event.cpu);
        for (size_t i = 0; i < bucket_count; ++i) {
            auto& bucket = buckets[i];
            if (bucket.fill == event.fill && SameLayout(bucket.src, event.src) &&
                SameLayout(bucket.dst, event.dst)) {
                bucket.totals.Add(event.bytes, event.wall, event.cpu);
                return;
            }
        }
        if (bucket_count == buckets.size()) {
            bucket_overflow.Add(event.bytes, event.wall, event.cpu);
            return;
        }
        auto& bucket = buckets[bucket_count++];
        bucket.src = event.src; bucket.dst = event.dst; bucket.fill = event.fill;
        bucket.totals.Add(event.bytes, event.wall, event.cpu);
    }
    void Write() const {
        std::ofstream out(FileUtil::GetUserPath(FileUtil::UserPath::UserDir) +
                          "surface-validation-copies.json");
        const auto write_totals = [&](const Totals& value) {
            out << "{\"calls\":" << value.calls << ",\"guest_bytes\":" << value.guest_bytes
                << ",\"wall_ns\":" << value.wall_ns << ",\"thread_cpu_ns\":" << value.thread_cpu_ns
                << ",\"wall_samples\":" << value.wall_samples << ",\"cpu_samples\":" << value.cpu_samples
                << ",\"wall_failures\":" << value.wall_failures << ",\"cpu_failures\":" << value.cpu_failures
                << ",\"integer_saturations\":" << value.saturations << '}';
        };
        const auto signed_rect = [&](ScissorDamage::Rect r) {
            out << '[' << r.left << ',' << r.bottom << ',' << r.right << ',' << r.top << ']';
        };
        const auto provenance = [&](const Provenance& e) {
            if (!e.serial) { out << "null"; return; }
            out << "{\"serial\":" << e.serial << ",\"frame\":" << e.frame;
            if (Cara::GuestGPUTrace::validation_copy_join_enabled) {
                out << ",\"guest_join\":";
                Cara::GuestGPUTrace::Join::WriteJSON(out,e.join);
            }
            out << ",\"range\":[" << e.start << ',' << e.end << "],\"origin\":" << unsigned(e.origin)
                << ",\"gpu_owner\":" << (e.gpu_owner ? "true" : "false") << ",\"owner_allocation_id\":";
            if (e.owner_id) out << e.owner_id; else out << "null";
            out << ",\"owner\":";
            if (!e.gpu_owner) out << "null";
            else {
                const auto& p = e.owner_params;
                out << "{\"address\":" << p.addr << ",\"end\":" << p.end
                    << ",\"format\":" << unsigned(p.pixel_format) << ",\"type\":" << unsigned(p.type)
                    << ",\"width\":" << p.width << ",\"height\":" << p.height << ",\"stride\":" << p.stride
                    << ",\"scale\":" << p.res_scale << ",\"tiled\":" << (p.is_tiled ? "true" : "false")
                    << ",\"handle\":" << e.owner_handle
                    << ",\"custom\":" << (e.owner_custom ? "true" : "false")
                    << ",\"registered\":" << (e.owner_registered ? "true" : "false") << '}';
            }
            const auto& c = e.draw;
            out << ",\"draw\":";
            if (!c.valid) out << "null";
            else {
                out << "{\"mode\":" << c.mode << ",\"scale\":" << c.scale
                    << ",\"shadow\":" << (c.shadow ? "true" : "false")
                    << ",\"color_write\":" << (c.color_write ? "true" : "false")
                    << ",\"depth_write\":" << (c.depth_write ? "true" : "false")
                    << ",\"depth_surface_write\":" << (c.depth_surface_write ? "true" : "false")
                    << ",\"damage_narrowing_active\":" << (c.damage_narrowing_active ? "true" : "false")
                    << ",\"has_stencil\":" << (c.has_stencil ? "true" : "false")
                    << ",\"stencil_test\":" << (c.stencil_test ? "true" : "false")
                    << ",\"depth_test\":" << (c.depth_test ? "true" : "false")
                    << ",\"depth_mask\":" << (c.depth_mask ? "true" : "false")
                    << ",\"color_mask\":" << c.color_mask << ",\"stencil_mask\":" << c.stencil_mask
                    << ",\"viewport_damage\":"; signed_rect(c.viewport);
                out << ",\"actual_damage\":"; signed_rect(c.actual_damage);
                out << ",\"shader_scissor\":"; signed_rect(c.shader_scissor); out << '}';
            }
            out << '}';
        };
        const auto layout = [&](const Layout& value, bool identity) {
            const auto& p = value.params;
            out << "{\"format\":" << static_cast<u32>(p.pixel_format)
                << ",\"type\":" << static_cast<u32>(p.type) << ",\"tiled\":" << (p.is_tiled ? "true" : "false")
                << ",\"width\":" << p.width << ",\"height\":" << p.height << ",\"stride\":" << p.stride
                << ",\"scale\":" << p.res_scale << ",\"custom\":" << (value.custom ? "true" : "false");
            if (identity) {
                const auto& i = value.identity;
                out << ",\"address\":" << p.addr << ",\"end\":" << p.end << ",\"handle\":" << value.handle
                    << ",\"registered\":" << (value.registered ? "true" : "false")
                    << ",\"allocation_id\":";
                if (i.allocation) out << i.allocation; else out << "null";
                out << ",\"created_frame\":";
                if (i.allocation) out << i.created_frame; else out << "null";
                out << ",\"last_observed_invalidation_serial\":";
                if (i.invalidation) out << i.invalidation; else out << "null";
                out << ",\"invalidation_reason\":" << i.reason
                    << ",\"invalidation_frame\":" << i.invalidated_frame
                    << ",\"invalidation_start\":" << i.invalid_start << ",\"invalidation_end\":" << i.invalid_end;
                out << ",\"last_invalidation_event\":"; provenance(i.last_event);
                out << ",\"last_owner_write\":"; provenance(i.own_write);
            }
            out << '}';
        };
        const auto rect = [&](const Common::Rectangle<u32>& r) {
            out << '[' << r.left << ',' << r.top << ',' << r.right << ',' << r.bottom << ']';
        };
        out << "{\"kind\":\"returned_validate_surface_copies\",\"enabled\":true,\"schema_version\":2"
            << ",\"timing_scope\":\"host_CopySurface_return_enqueue_or_wait_not_GPU_completion\""
            << ",\"invalidation_reasons\":{\"0\":\"unknown_or_none_observed\",\"1\":\"CPU_observed\",\"2\":\"GPU_observed\"}"
            << ",\"common_counters_required\":false,\"written_frame\":" << VideoCore::GetCurrentFrame()
            << ",\"window_start_inclusive\":" << start << ",\"window_end_exclusive\":" << end
            << ",\"frame_clock\":\"VideoCore::GetCurrentFrame\",\"actual_min_frame\":";
        if (totals.calls) out << min_frame; else out << "null";
        out << ",\"actual_max_frame\":";
        if (totals.calls) out << max_frame; else out << "null";
        out << ",\"detail_capacity\":" << DetailCapacity << ",\"identity_capacity\":" << IdentityCapacity
            << ",\"bucket_capacity\":" << BucketCapacity << ",\"allocation_events\":" << allocations
            << ",\"post_window_allocation_events\":" << post_window_allocations
            << ",\"untracked_allocations\":" << untracked_allocations
            << ",\"unknown_identity_uses\":" << unknown_identity_uses
            << ",\"validation_invocations_all_frames\":" << invocations
            << ",\"invalidation_calls_all_frames\":" << invalidations << ",\"totals\":";
        write_totals(totals); out << ",\"detail_overflow\":"; write_totals(detail_overflow);
        out << ",\"bucket_overflow\":"; write_totals(bucket_overflow);
        out << ",\"buckets\":[";
        for (size_t n = 0; n < bucket_count; ++n) {
            const auto& b = buckets[n];
            out << (n ? "," : "") << "{\"fill\":" << (b.fill ? "true" : "false") << ",\"src\":";
            layout(b.src, false); out << ",\"dst\":"; layout(b.dst, false);
            out << ",\"totals\":"; write_totals(b.totals); out << '}';
        }
        out << "],\"unknown_gpu_owner_events\":" << unknown_owner_events;
        if(quad_uv_plan_enabled) {
            out<<",\"quad_uv_plan_census\":{\"schema\":1,\"diagnostic_only\":true,\"footprint_certified\":false,\"capacity\":"
               <<quad_uv_plan_events.size()<<",\"seen\":"<<quad_uv_plan_seen<<",\"stored\":"<<quad_uv_plan_count
               <<",\"overflow\":"<<(quad_uv_plan_seen>quad_uv_plan_count?quad_uv_plan_seen-quad_uv_plan_count:0)
               <<",\"source_enum\":\"0:unknown,1:mapped_input_attribute,2:float_uniform_selector\""
               <<",\"lane_unknown_enum\":\"0:none,1:uninitialized,2:arithmetic,3:negated_move,4:missing_semantic\",\"records\":[";
            for(size_t n=0;n<quad_uv_plan_count;++n){const auto& value=quad_uv_plan_events[n];
                out<<(n?",":"")<<"{\"invocation\":"<<value.invocation<<",\"fragment\":"<<value.fragment<<",\"frame\":"<<value.frame<<",\"guest_join\":";
                Cara::GuestGPUTrace::Join::WriteJSON(out,value.join);
                out<<",\"plan\":";Cara::QuadUVPlan::WriteJSON(out,value.observation);
                if(Cara::QuadInputCapture::Enabled()) {
                    out<<",\"inputs\":";Cara::QuadInputCapture::WriteJSON(out,value.inputs);
                    out<<",\"full_source_view\":{\"geometry_known\":"<<(value.full_source_view_geometry_known?"true":"false")
                       <<",\"entire_interval_valid\":"<<(value.full_source_view_valid?"true":"false")<<",\"scaled_GL_rect\":";
                    if(value.full_source_view_geometry_known)Cara::QuadInputCapture::RectJSON(out,value.full_source_view_rect);else out<<"null";out<<'}';
                }
                out<<'}';
            }
            out<<"]}";
        }

        if (Cara::GuestGPUTrace::validation_copy_join_enabled) {
            out << ",\"join_schema\":1,\"join_capture_generation\":"
                << Cara::GuestGPUTrace::owner_generation.load(std::memory_order_relaxed)
                << ",\"join_export_owner_valid\":"
                << (Cara::GuestGPUTrace::IsOwner() ? "true" : "false")
                << ",\"join_context_overflow\":"
                << (Cara::GuestGPUTrace::Join::state.Poisoned() ? "true" : "false")
                << ",\"join_guest_trace_truncated\":"
                << (Cara::GuestGPUTrace::buffer.truncated ? "true" : "false");
        }
        const auto damage = [&](const DamageTotals& t) {
            out << "{\"calls\":" << t.calls << ",\"actual_interval_bytes\":" << t.actual_interval_bytes
                << ",\"hypothetical_interval_bytes\":" << t.hypothetical_interval_bytes
                << ",\"hypothetical_reduction_bytes\":" << t.hypothetical_reduction_bytes
                << ",\"integer_saturations\":" << t.saturations << '}';
        };
        out << ",\"hypothetical_damage\":{\"scope\":\"top_level_invalidation_logical_intervals_not_copy_traffic\",\"totals\":";
        damage(damage_totals); out << ",\"actual_min_frame\":";
        if (damage_totals.calls) out << damage_min_frame; else out << "null";
        out << ",\"actual_max_frame\":";
        if (damage_totals.calls) out << damage_max_frame; else out << "null";
        out << ",\"overflow\":"; damage(damage_overflow);
        out << ",\"buckets\":[";
        for (size_t n = 0; n < damage_bucket_count; ++n) {
            const auto& b = damage_buckets[n]; Layout owner{}; owner.params = b.owner;
            owner.custom = b.owner_custom;
            out << (n ? "," : "") << "{\"origin\":" << unsigned(b.origin)
                << ",\"eligibility\":" << b.eligibility
                << ",\"gpu_owner\":" << (b.gpu_owner ? "true" : "false") << ",\"owner_layout\":";
            if (b.gpu_owner) layout(owner, false); else out << "null";
            out << ",\"totals\":"; damage(b.totals); out << '}';
        }
        out << "]}";
        const auto params_json = [&](const SurfaceParams& p) {
            out << "{\"format\":" << unsigned(p.pixel_format) << ",\"type\":" << unsigned(p.type)
                << ",\"tiled\":" << (p.is_tiled ? "true" : "false") << ",\"width\":" << p.width
                << ",\"height\":" << p.height << ",\"stride\":" << p.stride << ",\"scale\":" << p.res_scale
                << ",\"address\":" << p.addr << ",\"end\":" << p.end << ",\"size\":" << p.size << '}';
        };
        const auto view_json = [&](const View& v) {
            out << "{\"allocation_id\":"; if (v.id) out << v.id; else out << "null";
            out << ",\"handle\":" << v.handle << ",\"max_level\":" << v.max_level
                << ",\"registered\":" << (v.registered ? "true" : "false")
                << ",\"custom\":" << (v.custom ? "true" : "false") << ",\"params\":";
            params_json(v.params); out << '}';
        };
        const auto census_totals_json = [&](const CensusTotals& t) {
            out << "{\"calls\":" << t.calls << ",\"proposal_found\":" << t.proposal_found
                << ",\"proposal_changed\":" << t.proposal_changed << ",\"same_rect_changed\":" << t.same_rect_changed
                << ",\"same_rect_depth_compatible_changed\":" << t.same_rect_depth_compatible_changed
                << ",\"guarded_proposal_changed\":" << t.guarded_proposal_changed
                << ",\"legacy_full_valid\":" << t.legacy_full_valid << ",\"legacy_viewport_valid\":" << t.legacy_viewport_valid
                << ",\"proposed_full_valid\":" << t.proposed_full_valid << ",\"proposed_viewport_valid\":" << t.proposed_viewport_valid
                << ",\"feedback_risk\":" << t.feedback_risk << ",\"mip_or_special_risk\":" << t.mip_or_special_risk
                << ",\"candidate_visits\":" << t.visits << ",\"compatible_visits\":" << t.compatible_visits
                << ",\"integer_saturations\":" << t.saturations << '}';
        };
        out << ",\"framebuffer_census\":{\"version\":1,\"detail_capacity\":" << CensusCapacity
            << ",\"actual_min_frame\":"; if (census_totals.calls) out << census_min; else out << "null";
        out << ",\"actual_max_frame\":"; if (census_totals.calls) out << census_max; else out << "null";
        out << ",\"totals\":"; census_totals_json(census_totals);
        out << ",\"detail_overflow\":"; census_totals_json(census_overflow);
        out << ",\"class_saturations\":" << census_class_saturations << ",\"classes\":[";
        for (size_t n = 0; n < census_classes.size(); ++n) out << (n ? "," : "") << census_classes[n];
        out << "],\"details\":[";
        for (size_t n = 0; n < census_count; ++n) {
            const auto& e = census_details[n];
            out << (n ? "," : "") << "{\"frame\":" << e.frame << ",\"original\":"; params_json(e.original);
            out << ",\"effective\":"; params_json(e.effective);
            out << ",\"legacy\":"; if (e.legacy_present) view_json(e.legacy); else out << "null";
            out << ",\"proposal\":"; if (e.proposed_present) view_json(e.proposed); else out << "null";
            out << ",\"depth\":"; if (e.depth_present) view_json(e.depth); else out << "null";
            out << ",\"legacy_rect\":"; rect(e.legacy_rect);
            out << ",\"legacy_query_rect\":"; rect(e.legacy_query_rect);
            out << ",\"proposal_rect\":"; rect(e.proposed_rect);
            out << ",\"depth_rect\":"; rect(e.depth_rect);
            out << ",\"depth_requested\":" << (e.depth_requested ? "true" : "false")
                << ",\"changed\":" << (e.changed ? "true" : "false")
                << ",\"same_rect\":" << (e.same_rect ? "true" : "false")
                << ",\"depth_compatible\":" << (e.depth_compatible ? "true" : "false")
                << ",\"legacy_full_valid\":" << (e.legacy_full_valid ? "true" : "false")
                << ",\"legacy_viewport_valid\":" << (e.legacy_viewport_valid ? "true" : "false")
                << ",\"proposed_full_valid\":" << (e.proposed_full_valid ? "true" : "false")
                << ",\"proposed_viewport_valid\":" << (e.proposed_viewport_valid ? "true" : "false")
                << ",\"feedback_risk\":" << (e.feedback_risk ? "true" : "false")
                << ",\"mip_or_special_risk\":" << (e.mip_or_special_risk ? "true" : "false")
                << ",\"candidate_visits\":" << e.visits << ",\"compatible_visits\":" << e.compatible_visits << ",\"samplers\":[";
            for (size_t unit = 0; unit < e.samplers.size(); ++unit) {
                const auto& t = e.samplers[unit];
                out << (unit ? "," : "") << "{\"enabled\":" << (t.enabled ? "true" : "false")
                    << ",\"raw_type\":" << t.raw_type << ",\"effective_type\":" << t.effective_type
                    << ",\"max_level\":" << t.max_level << ",\"address\":" << t.address
                    << ",\"width\":" << t.width << ",\"height\":" << t.height << ",\"format\":" << t.format
                    << ",\"prediction_available\":" << (t.prediction_available ? "true" : "false")
                    << ",\"exact_proposal_layout\":" << (t.exact_proposal_layout ? "true" : "false") << ",\"params\":";
                if (t.prediction_available) params_json(t.params); else out << "null"; out << '}';
            }
            out << "]}";
        }
        const auto feedback_totals_json = [&](const FeedbackTotals& t) {
            out << "{\"calls\":" << t.timing.calls << ",\"source_level0_texels\":" << t.texels
                << ",\"source_level0_gl_bytes\":" << t.timing.guest_bytes
                << ",\"allocation_attempts\":" << t.allocation_attempts << ",\"cold_allocations\":" << t.cold_allocations
                << ",\"footprint_failures\":" << t.footprint_failures << ",\"wall_ns\":" << t.timing.wall_ns
                << ",\"thread_cpu_ns\":" << t.timing.thread_cpu_ns << ",\"wall_samples\":" << t.timing.wall_samples
                << ",\"cpu_samples\":" << t.timing.cpu_samples << ",\"wall_failures\":" << t.timing.wall_failures
                << ",\"cpu_failures\":" << t.timing.cpu_failures << ",\"integer_saturations\":" << t.saturations
                << ",\"timing_integer_saturations\":" << t.timing.saturations << '}';
        };
        out << "]},\"feedback\":{\"version\":1,\"detail_capacity\":" << FeedbackCapacity
            << ",\"actual_min_frame\":"; if (feedback_totals.timing.calls) out << feedback_min; else out << "null";
        out << ",\"actual_max_frame\":"; if (feedback_totals.timing.calls) out << feedback_max; else out << "null";
        out << ",\"totals\":"; feedback_totals_json(feedback_totals);
        out << ",\"detail_overflow\":"; feedback_totals_json(feedback_overflow); out << ",\"details\":[";
        for (size_t n = 0; n < feedback_count; ++n) {
            const auto& e = feedback_details[n];
            out << (n ? "," : "") << "{\"frame\":" << e.frame << ",\"source\":"; view_json(e.source);
            out << ",\"copy_handle\":" << e.copy_handle << ",\"source_level0_texels\":" << e.texels
                << ",\"source_level0_gl_bytes\":"; if (e.footprint_valid) out << e.bytes; else out << "null";
            out << ",\"allocation_attempt\":" << (e.cold ? "true" : "false")
                << ",\"wall_ns\":"; if (e.wall.valid) out << e.wall.ns; else out << "null";
            out << ",\"thread_cpu_ns\":"; if (e.cpu.valid) out << e.cpu.ns; else out << "null"; out << '}';
        }
        out << "]},\"details\":[";
        for (size_t n = 0; n < detail_slots.used; ++n) {
            const auto& e = details[n];
            out << (n ? "," : "") << "{\"invocation\":" << e.invocation << ",\"fragment\":" << e.fragment
                << ",\"frame\":" << e.frame << ",\"requested\":[" << e.requested_start << ',' << e.requested_end
                << "],\"invalid\":[" << e.invalid_start << ',' << e.invalid_end << "],\"actual\":["
                << e.actual_start << ',' << e.actual_end << "],\"guest_bytes\":" << e.bytes
                << ",\"fill\":" << (e.fill ? "true" : "false")
                << ",\"source_valid_before_copy\":" << (e.source_valid ? "true" : "false") << ",\"src\":";
            layout(e.src, true); out << ",\"dst\":"; layout(e.dst, true);
            out << ",\"src_scaled_rect\":";
            if (e.fill) out << "null"; else rect(e.src_rect);
            out << ",\"dst_scaled_rect\":"; rect(e.dst_rect);
            out << ",\"source_full_destination_interval_valid_before_copy\":"
                << (e.source_full_destination_interval_valid ? "true" : "false")
                << ",\"source_contains_full_destination_interval\":"
                << (e.source_contains_full_destination_interval ? "true" : "false")
                << ",\"source_can_subrect_full_destination_view\":"
                << (e.source_can_subrect_full_destination_view ? "true" : "false")
                << ",\"sampler_observation\":";
            const auto& observed = e.sampler_observation;
            if (!observed.known) {
                out << "{\"known\":false,\"reason\":\"no_valid_current_draw_join\",\"units\":null}";
            } else {
                out << "{\"known\":true,\"scope\":\"current_guest_registers_not_GL_sampler_state_or_direct_view_eligibility\""
                    << ",\"use_linear_filter_setting\":"
                    << (observed.use_linear_filter_setting ? "true" : "false")
                    << ",\"framebuffer_color_guest_address\":" << observed.framebuffer_color_address
                    << ",\"framebuffer_depth_guest_address\":" << observed.framebuffer_depth_address
                    << ",\"units\":[";
                for (size_t i = 0; i < observed.units.size(); ++i) {
                    const auto& u = observed.units[i];
                    out << (i ? "," : "") << "{\"unit\":" << i
                        << ",\"enabled\":" << (u.enabled ? "true" : "false")
                        << ",\"guest_address\":" << u.address << ",\"width_raw\":" << u.width
                        << ",\"height_raw\":" << u.height << ",\"format_raw\":" << u.format
                        << ",\"type_raw\":" << u.type_raw << ",\"effective_type\":" << u.effective_type
                        << ",\"min_filter_raw\":" << u.min_filter_raw << ",\"mag_filter_raw\":" << u.mag_filter_raw
                        << ",\"mip_filter_raw\":" << u.mip_filter_raw << ",\"wrap_s_raw\":" << u.wrap_s_raw
                        << ",\"wrap_t_raw\":" << u.wrap_t_raw << ",\"lod_min_raw\":" << u.lod_min_raw
                        << ",\"lod_max_raw\":" << u.lod_max_raw << ",\"lod_bias_raw_signed\":" << u.lod_bias_raw_signed
                        << ",\"linear_override_branch_risk\":" << (u.linear_override_branch_risk ? "true" : "false") << '}';
                }
                out << "]}";
            }
            out << ",\"intended_draw_attachments\":";
            if (!e.attachments_known) {
                out << "{\"known\":false,\"reason\":\"no_same_current_draw_attachment_scope\"}";
            } else {
                out << "{\"known\":true,\"scope\":\"intended_before_texture_loop_not_queried_GL_attachments\""
                    << ",\"color_present\":" << (e.color_present ? "true" : "false")
                    << ",\"depth_present\":" << (e.depth_present ? "true" : "false")
                    << ",\"color_alive_at_copy\":" << (e.color_alive ? "true" : "false")
                    << ",\"depth_alive_at_copy\":" << (e.depth_alive ? "true" : "false")
                    << ",\"color\":";
                if (e.color_present) view_json(e.intended_color); else out << "null";
                out << ",\"depth\":";
                if (e.depth_present) view_json(e.intended_depth); else out << "null";
                out << ",\"source_is_intended_color_owner\":" << (e.source_is_intended_color ? "true" : "false")
                    << ",\"destination_is_intended_color_owner\":" << (e.destination_is_intended_color ? "true" : "false")
                    << ",\"source_is_intended_depth_owner\":" << (e.source_is_intended_depth ? "true" : "false")
                    << ",\"destination_is_intended_depth_owner\":" << (e.destination_is_intended_depth ? "true" : "false") << '}';
            }
            out << ",\"wall_ns\":"; if (e.wall.valid) out << e.wall.ns; else out << "null";
            out << ",\"thread_cpu_ns\":"; if (e.cpu.valid) out << e.cpu.ns; else out << "null";
            if (Cara::GuestGPUTrace::validation_copy_join_enabled) {
                out << ",\"guest_join\":";
                Cara::GuestGPUTrace::Join::WriteJSON(out,e.join);
            }
            out << '}';
        }
        out << "]}\n";
    }
};

void RasterizerCacheOpenGL::ClearValidationCopyDrawAttachments() {
    if (validation_copy_trace) validation_copy_trace->ClearDrawAttachments();
}

void RasterizerCacheOpenGL::RecordValidationCopyDrawAttachments(const Surface& color,
                                                               const Surface& depth) {
    if (validation_copy_trace) validation_copy_trace->RecordDrawAttachments(color, depth);
}

RasterizerCacheOpenGL::RasterizerCacheOpenGL() {
    const auto enabled = [](const char* name) {
        const char* value = std::getenv(name);
        return value && std::strcmp(value, "1") == 0;
    };
    texture_lookup_reuse = enabled("CARA_TEXTURE_LOOKUP_REUSE");
    texture_lookup_verify = enabled("CARA_TEXTURE_LOOKUP_VERIFY");
    texture_exact_prefilter = enabled("CARA_TEXTURE_EXACT_PREFILTER");
    trace_flushes = enabled("CARA_SURFACE_FLUSH_TRACE");
    if (enabled("CARA_SURFACE_UPLOAD_TRACE"))
        surface_upload_trace = std::make_unique<SurfaceUploadTrace>();
    if (enabled("CARA_SURFACE_VALIDATION_COPY_TRACE"))
        validation_copy_trace = std::make_unique<ValidationCopyTrace>();
    retain_small_cpu_writes = enabled("CARA_RETAIN_SMALL_CPU_WRITES");
    tight_framebuffer_backing = enabled("CARA_TIGHT_FRAMEBUFFER_BACKING");
    gpu_surface_remap = enabled("CARA_GPU_SURFACE_REMAP");
    resolution_scale_factor = VideoCore::GetResolutionScaleFactor();
    format_reinterpreter = std::make_unique<FormatReinterpreterOpenGL>();

    g_read_framebuffer.Create();
    g_draw_framebuffer.Create();
}

RasterizerCacheOpenGL::~RasterizerCacheOpenGL() {
    if (trace_flushes) WriteFlushTrace();
    if (surface_upload_trace) surface_upload_trace->Write();
    if (validation_copy_trace) validation_copy_trace->Write();
    g_read_framebuffer.Release();
    g_draw_framebuffer.Release();
}

GLuint RasterizerCacheOpenGL::GetTextureCopyHandle(const Surface& surface) {
    namespace Timing = Common::FrameTiming;
    auto& counters = Timing::counters;
    const bool profile = counters.enabled && Timing::RenderBookkeepingProfileEnabled();
    Timing::Scope timing(Timing::Phase::TextureFeedbackCopy, profile);
    if (profile) {
        ++counters.texture_feedback_copies;
        counters.texture_feedback_copy_bytes += u64(surface->GetScaledWidth()) *
            surface->GetScaledHeight() * CachedSurface::GetGLBytesPerPixel(surface->pixel_format);
    }
    if (!validation_copy_trace || !validation_copy_trace->InWindow())
        return surface->GetTextureCopyHandle();
    auto& trace = *validation_copy_trace;
    ValidationCopyTrace::FeedbackEvent e;
    e.frame = VideoCore::GetCurrentFrame(); e.cold = surface->texture_copy.handle == 0;
    e.texels = u64(surface->GetScaledWidth()) * surface->GetScaledHeight();
    const u64 bpp = CachedSurface::GetGLBytesPerPixel(surface->pixel_format);
    e.footprint_valid = bpp && e.texels <= std::numeric_limits<u64>::max() / bpp;
    if (e.footprint_valid) e.bytes = e.texels * bpp;
    if (trace.feedback_count < trace.feedback_details.size()) e.source = trace.Compact(surface);
    u64 before = 0, after = 0;
    const bool before_ok = ValidationCopyTrace::CPUTime(before);
    const auto start = std::chrono::steady_clock::now();
    const GLuint handle = surface->GetTextureCopyHandle(); // Exactly one original call.
    const auto end = std::chrono::steady_clock::now();
    const bool after_ok = ValidationCopyTrace::CPUTime(after);
    e.copy_handle = handle; e.wall.valid = end >= start;
    if (e.wall.valid) e.wall.ns = std::chrono::duration_cast<std::chrono::nanoseconds>(end - start).count();
    e.cpu = ValidationCopyProfile::Delta(before_ok, before, after_ok, after);
    trace.RecordFeedback(e);
    return handle;
}

void RasterizerCacheOpenGL::RecordFlush(const Surface& surface, u32 requested_bytes, u32 width,
                                       u32 height, double seconds) {
    const u32 format = static_cast<u32>(surface->pixel_format);
    auto found = std::find_if(flush_trace.begin(), flush_trace.end(), [&](const auto& item) {
        return item.reason == flush_reason && item.requested_bytes == requested_bytes &&
               item.surface_address == surface->addr && item.pixel_format == format &&
               item.width == width && item.height == height && item.source_params.ExactMatch(*surface) &&
               (flush_reason != FlushReason::Validation || item.destination_params.ExactMatch(validation_destination));
    });
    // Bounded diagnostics only; the last bucket aggregates otherwise unseen cases.
    if (found == flush_trace.end()) {
        if (flush_trace.size() < 128) {
            flush_trace.push_back({flush_reason, requested_bytes, surface->addr, format, width, height});
            found = std::prev(flush_trace.end());
            found->source_params = *surface;
            if (flush_reason == FlushReason::Validation) {
                found->destination_params = validation_destination;
                const auto& dst = validation_destination;
                if (surface->pixel_format != dst.pixel_format) found->copy_reject_bits |= 1;
                if (surface->is_tiled != dst.is_tiled) found->copy_reject_bits |= 2;
                if (dst.stride != surface->stride && dst.height > (surface->is_tiled ? 8u : 1u)) found->copy_reject_bits |= 4;
                if (dst.addr < surface->addr || dst.end > surface->end) found->copy_reject_bits |= 8;
                if (dst.addr >= surface->addr && (dst.addr - surface->addr) % surface->BytesInPixels(surface->is_tiled ? 64 : 1)) found->copy_reject_bits |= 16;
                if (dst.addr >= surface->addr && surface->GetSubRect(dst).right > surface->stride) found->copy_reject_bits |= 32;
                if (boost::icl::length(dst.GetCopyableInterval(surface)) == 0) found->copy_reject_bits |= 64;
            }
#if defined(__APPLE__)
            if (flush_reason == FlushReason::External) {
                void* addresses[16]{};
                const int count = backtrace(addresses, 16);
                for (int i = 0; i < count; ++i) {
                    Dl_info info{};
                    dladdr(addresses[i], &info);
                    found->stack.push_back({reinterpret_cast<std::uintptr_t>(addresses[i]),
                        reinterpret_cast<std::uintptr_t>(info.dli_fbase),
                        info.dli_fname ? info.dli_fname : "",
                        info.dli_sname ? info.dli_sname : ""});
                }
            }
#endif
        } else {
            if (flush_trace.size() == 128) {
                flush_trace.push_back({FlushReason::External, 0, 0, ~0u, 0, 0});
            }
            found = std::prev(flush_trace.end());
        }
    }
    ++found->calls;
    const bool rgba_export = GLES && surface->type != SurfaceType::Fill &&
        ((surface->type == SurfaceType::Color && surface->pixel_format != PixelFormat::RGBA8) ||
         surface->pixel_format >= PixelFormat::D16);
    found->readback_bytes += u64(width) * height * (rgba_export ? 4 : CachedSurface::GetGLBytesPerPixel(surface->pixel_format));
    found->seconds += seconds;
    found->wait_seconds += surface->last_download_wait_seconds;
    found->read_seconds += surface->last_download_read_seconds;
    found->pack_seconds += surface->last_download_pack_seconds;
}

void RasterizerCacheOpenGL::WriteFlushTrace() const {
    std::ofstream file(FileUtil::GetUserPath(FileUtil::UserPath::UserDir) + "surface-flushes.json");
    const char* wait = std::getenv("CARA_READBACK_WAIT_TRACE");
    file << "{\"wait_instrumented\":" << (wait && std::strcmp(wait, "1") == 0 ? "true" : "false")
         << ",\"reasons\":[\"external\",\"validation\",\"small_cpu_write\",\"all\",\"cleanup\"],\"entries\":[";
    for (size_t i = 0; i < flush_trace.size(); ++i) {
        const auto& item = flush_trace[i];
        file << (i ? "," : "") << "{\"reason\":" << unsigned(item.reason)
             << ",\"requested_bytes\":" << item.requested_bytes
             << ",\"surface_address\":" << item.surface_address
             << ",\"format\":" << item.pixel_format << ",\"width\":" << item.width
             << ",\"height\":" << item.height << ",\"calls\":" << item.calls
             << ",\"readback_bytes\":" << item.readback_bytes
             << ",\"seconds\":" << item.seconds
             << ",\"wait_seconds\":" << item.wait_seconds
             << ",\"read_seconds\":" << item.read_seconds
             << ",\"pack_seconds\":" << item.pack_seconds << ",\"stack\":[";
        for (size_t frame = 0; frame < item.stack.size(); ++frame) {
            const auto& entry = item.stack[frame];
            file << (frame ? "," : "") << "{\"address\":" << entry.address
                 << ",\"image_base\":" << entry.image_base
                 << ",\"image\":" << std::quoted(entry.image)
                 << ",\"symbol\":" << std::quoted(entry.symbol) << '}';
        }
        const auto params = [&](const char* name, const SurfaceParams& p) {
            file << ",\"" << name << "\":{\"address\":" << p.addr << ",\"size\":" << p.size
                 << ",\"format\":" << unsigned(p.pixel_format) << ",\"width\":" << p.width
                 << ",\"height\":" << p.height << ",\"stride\":" << p.stride
                 << ",\"tiled\":" << (p.is_tiled ? "true" : "false") << ",\"scale\":" << p.res_scale << '}';
        };
        file << "]";
        params("source", item.source_params);
        if (item.reason == FlushReason::Validation) params("destination", item.destination_params);
        file << ",\"copy_reject_bits\":" << item.copy_reject_bits << '}';
    }
    file << "]}\n";
}

bool RasterizerCacheOpenGL::BlitSurfaces(const Surface& src_surface,
                                         const Common::Rectangle<u32>& src_rect,
                                         const Surface& dst_surface,
                                         const Common::Rectangle<u32>& dst_rect) {
    if (SurfaceParams::CheckFormatsBlittable(src_surface->pixel_format, dst_surface->pixel_format)) {
        dst_surface->InvalidateAllWatcher();
        BlitTextures(src_surface, src_rect, dst_surface, dst_rect);
        return true;
    } else {
        LOG_INFO(Render_OpenGL, "BlitSurfaces failed from: {} to: {}", (u32)src_surface->pixel_format,
                 (u32)dst_surface->pixel_format);
        return false;
    }
}

Surface RasterizerCacheOpenGL::GetSurface(const SurfaceParams& params, ScaleMatch match_res_scale,
                                          bool load_if_create) {
    if (params.addr == 0 || params.height * params.width == 0) {
        return nullptr;
    }
    // Use GetSurfaceSubRect instead
    ASSERT(params.width == params.stride);

    ASSERT(!params.is_tiled || (params.width % 8 == 0 && params.height % 8 == 0));

    // Check for an exact match in existing surfaces
    Surface surface;
    const bool count_lookup = texture_lookup_reuse && Common::FrameTiming::counters.enabled;
    const u64 selection_generation = texture_lookup_generation;
    ExactLookupSelection<const CachedSurface*> selection;
    bool lookup_hit = false;
    bool verification_mismatch = false;
    if (texture_lookup_reuse) {
        if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_checks;
        for (const auto& entry : texture_lookup_entries) {
            if (entry.generation != selection_generation || entry.scale_match != match_res_scale ||
                !SameTextureLookupParams(entry.params, params) || !entry.watcher || !entry.watcher->IsValid()) continue;
            auto candidate = entry.watcher->Get();
            if (!candidate || !candidate->registered || candidate->type == SurfaceType::Fill ||
                candidate->res_scale != entry.selected_scale || !candidate->ExactMatch(params) ||
                !candidate->IsRegionValid(params.GetInterval())) continue;
            if (texture_lookup_verify) {
                auto reference = FindMatch<MatchFlags::Exact | MatchFlags::Invalid>(surface_cache, params, match_res_scale);
                if (reference != candidate) {
                    if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_verify_mismatches;
                    surface = std::move(reference);
                    texture_lookup_entries = {};
                    texture_lookup_next = 0;
                    verification_mismatch = true;
                    break;
                }
                if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_verified_hits;
            }
            surface = std::move(candidate);
            lookup_hit = true;
            if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_hits;
            break;
        }
        if (!lookup_hit && count_lookup) ++Common::FrameTiming::counters.texture_lookup_misses;
    }
    if (!surface)
        surface = FindMatch<MatchFlags::Exact | MatchFlags::Invalid>(surface_cache, params, match_res_scale,
            std::nullopt, texture_lookup_reuse ? &selection : nullptr, texture_exact_prefilter);

    if (surface == nullptr) {
        u16 target_res_scale = params.res_scale;
        if (match_res_scale != ScaleMatch::Exact) {
            // This surface may have a subrect of another surface with a higher res_scale, find
            // it to adjust our params
            Surface expandable = FindMatch<MatchFlags::Expand | MatchFlags::Invalid>(
                surface_cache, params, match_res_scale);
            if (expandable != nullptr) {
                target_res_scale = expandable->res_scale;
            } else if (params.pixel_format == PixelFormat::RGBA8) {
                // Keep res_scale when reinterpreting d24s8 -> rgba8
                SurfaceParams find_params = params;
                find_params.pixel_format = PixelFormat::D24S8;
                expandable = FindMatch<MatchFlags::Expand | MatchFlags::Invalid>(
                    surface_cache, find_params, match_res_scale);
                if (expandable != nullptr) {
                    target_res_scale = expandable->res_scale;
                }
            }
        }
        SurfaceParams new_params = params;
        new_params.res_scale = target_res_scale;
        surface = CreateSurface(new_params);
        RegisterSurface(surface);
    }

    if (load_if_create) {
        ValidateSurface(surface, params.addr, params.size);
    }

    if (texture_lookup_reuse && !lookup_hit && !verification_mismatch) {
        if (selection_generation != texture_lookup_generation) {
            if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_epoch_rejects;
        } else if (!selection.IsUnique(surface.get())) {
            if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_ambiguous_rejects;
        } else if (surface->registered && surface->type != SurfaceType::Fill &&
                   surface->IsRegionValid(params.GetInterval())) {
            auto watcher = surface->GetTextureLookupWatcher();
            watcher->Validate();
            auto& entry = texture_lookup_entries[texture_lookup_next];
            entry = {params, match_res_scale, selection_generation, surface->res_scale, std::move(watcher)};
            texture_lookup_next = (texture_lookup_next + 1) % TextureLookupCapacity;
            if (count_lookup) ++Common::FrameTiming::counters.texture_lookup_stores;
        }
    }
    surface->last_used_frame = VideoCore::GetCurrentFrame();

    return surface;
}

SurfaceRect_Tuple RasterizerCacheOpenGL::GetSurfaceSubRect(const SurfaceParams& params,
                                                           ScaleMatch match_res_scale,
                                                           bool load_if_create) {
    if (params.addr == 0 || params.height == 0 || params.width == 0) {
        return {};
    }

    // Attempt to find encompassing surface
    Surface surface = FindMatch<MatchFlags::SubRect | MatchFlags::Invalid>(surface_cache, params,
                                                                           match_res_scale);

    // Check if FindMatch failed because of res scaling
    // If that's the case create a new surface with
    // the dimensions of the lower res_scale surface
    // to suggest it should not be used again
    if (surface == nullptr && match_res_scale != ScaleMatch::Ignore) {
        surface = FindMatch<MatchFlags::SubRect | MatchFlags::Invalid>(surface_cache, params,
                                                                       ScaleMatch::Ignore);
        if (surface != nullptr) {
            SurfaceParams new_params = *surface;
            new_params.res_scale = params.res_scale;
            surface = CreateSurface(new_params);
            RegisterSurface(surface);
        }
    }

    SurfaceParams aligned_params = params;
    if (params.is_tiled) {
        aligned_params.height = Common::AlignUp(params.height, 8);
        aligned_params.width = Common::AlignUp(params.width, 8);
        aligned_params.stride = Common::AlignUp(params.stride, 8);
        aligned_params.UpdateParams();
    }

    // Check for a surface we can expand before creating a new one
    if (surface == nullptr) {
        if (match_res_scale == ScaleMatch::Exact && aligned_params.height <= 512) {
            SurfaceParams expand_params = aligned_params;
            expand_params.addr -= expand_params.size;
            surface = FindMatch<MatchFlags::Expand | MatchFlags::Invalid>(surface_cache, expand_params,
                                                                          match_res_scale);
        } else {
            surface = FindMatch<MatchFlags::Expand | MatchFlags::Invalid>(surface_cache, aligned_params,
                                                                          match_res_scale);
        }

        if (surface != nullptr) {
            if (aligned_params.width != aligned_params.stride) {
                // Can't have gaps in a surface
                aligned_params.width = aligned_params.stride;
                aligned_params.UpdateParams();
            }

            SurfaceParams new_params = *surface;
            new_params.addr = std::min(aligned_params.addr, surface->addr);
            new_params.end = std::max(aligned_params.end, surface->end);
            new_params.size = new_params.end - new_params.addr;
            new_params.height =
                new_params.size / aligned_params.BytesInPixels(aligned_params.stride);
            ASSERT(new_params.size % aligned_params.BytesInPixels(aligned_params.stride) == 0);

            Surface new_surface = CreateSurface(new_params);
            DuplicateSurface(surface, new_surface);

            // Delete the expanded surface, this can't be done safely yet
            // because it may still be in use
            surface->UnlinkAllWatcher(); // unlink watchers as if this surface is already deleted
            remove_surfaces.emplace(surface);

            surface = new_surface;
            RegisterSurface(new_surface);
        }
    }

    // No subrect found - create and return a new surface
    if (surface == nullptr) {
        if (aligned_params.width != aligned_params.stride) {
            // Can't have gaps in a surface
            aligned_params.width = aligned_params.stride;
            aligned_params.UpdateParams();
        }
        // GetSurface will create the new surface and possibly adjust res_scale if necessary
        surface = GetSurface(aligned_params, match_res_scale, load_if_create);
    } else if (load_if_create) {
        ValidateSurface(surface, aligned_params.addr, aligned_params.size);
    }

    surface->last_used_frame = VideoCore::GetCurrentFrame();

    return std::make_tuple(surface, surface->GetScaledSubRect(params));
}

namespace {
bool SameNearestBorrowParams(const SurfaceParams& a, const SurfaceParams& b) {
    return std::tie(a.addr,a.end,a.size,a.width,a.height,a.stride,a.res_scale,
                    a.is_tiled,a.pixel_format,a.type)==
           std::tie(b.addr,b.end,b.size,b.width,b.height,b.stride,b.res_scale,
                    b.is_tiled,b.pixel_format,b.type);
}
// Bound all existing SurfaceParams u32 BPP/alignment intermediates before calling it.
bool CheckedNearestBorrowOwner(const SurfaceParams& p) {
    if (!p.width || !p.height || p.width!=p.stride || p.width%8 || p.height%8 ||
        p.res_scale!=1 || !p.is_tiled || p.pixel_format!=SurfaceParams::PixelFormat::RGBA8 ||
        p.type!=SurfaceParams::SurfaceType::Color || p.width>65536 || p.height>65536)
        return false;
    const u64 pixels=u64(p.width)*p.height;
    const u64 size=pixels*4;
    return size<=std::numeric_limits<u32>::max()/8 && p.size==size &&
           u64(p.addr)+size<=std::numeric_limits<u32>::max() && p.end==u64(p.addr)+size;
}
}

std::optional<RasterizerCacheOpenGL::NearestBorrowLease>
RasterizerCacheOpenGL::DescribeNearestBorrowState(const Surface& owner,
    const Pica::Texture::TextureInfo& info, u32 max_level, NearestBorrow::Rect logical_read,
    NearestBorrow::Rect write, bool pending_removal, u64 generation) {
    using namespace NearestBorrow;
    if (!owner || !owner->registered || pending_removal || !generation ||
        !owner->texture.handle || owner->custom_tex_info || owner->max_level || max_level ||
        !CheckedNearestBorrowOwner(*owner) ||
        info.format!=Pica::TexturingRegs::TextureFormat::RGBA8 ||
        !PowerOfTwo(info.width) || !PowerOfTwo(info.height) ||
        info.width<8 || info.height<8 || info.width>65536 || info.height>65536 ||
        info.width!=owner->width || info.stride!=std::ptrdiff_t(u64(info.width)*32) ||
        !info.physical_address || !Contains({0,0,info.width,info.height},logical_read) ||
        !Contains({0,0,owner->width,owner->height},write)) return std::nullopt;
    const u64 query_size=u64(info.width)*info.height*4;
    if (query_size>std::numeric_limits<u32>::max()/8 ||
        u64(info.physical_address)+query_size>std::numeric_limits<u32>::max()) return std::nullopt;
    SurfaceParams query;
    query.addr=info.physical_address; query.width=info.width; query.height=info.height;
    query.is_tiled=true; query.pixel_format=SurfaceParams::PixelFormat::RGBA8;
    query.UpdateParams();
    if (query.stride!=owner->stride || !owner->CanSubRect(query)) return std::nullopt;
    const auto full=owner->GetScaledSubRect(query);
    if (full.right<full.left || full.top<full.bottom || full.right>owner->width ||
        full.top>owner->height || full.right-full.left!=info.width ||
        full.top-full.bottom!=info.height) return std::nullopt;
    const u64 left=u64(full.left)+logical_read.left;
    const u64 right=u64(full.left)+logical_read.right;
    const u64 bottom=u64(full.bottom)+logical_read.bottom;
    const u64 top=u64(full.bottom)+logical_read.top;
    if (right>owner->width || top>owner->height || left>=right || bottom>=top) return std::nullopt;
    const Rect read{u32(left),u32(bottom),u32(right),u32(top)};
    if (!Disjoint(read,write)) return std::nullopt; // No same-pixel exception.
    // Native API expects Rectangle(left,top,right,bottom), unscaled coordinates.
    const auto interval=owner->GetSubRectInterval({read.left,read.top,read.right,read.bottom});
    if (boost::icl::first(interval)<owner->addr || boost::icl::last_next(interval)>owner->end ||
        boost::icl::first(interval)>=boost::icl::last_next(interval) ||
        !owner->IsRegionValid(interval)) return std::nullopt;
    NearestBorrowLease lease;
    lease.owner=owner; lease.handle=owner->texture.handle; lease.owner_params=*owner;
    lease.logical_params=query; lease.info=info; lease.read_interval=interval;
    lease.logical_read=logical_read; lease.read_rect=read; lease.write_rect=write;
    lease.view={s32(full.left),s32(full.bottom),s32(info.width),s32(info.height)};
    lease.crop={s32(logical_read.left),s32(logical_read.bottom),s32(logical_read.right),s32(logical_read.top)};
    lease.registration_generation=generation;
    return lease;
}

bool RasterizerCacheOpenGL::RevalidateNearestBorrowState(const NearestBorrowLease& lease,
    const Surface& current_color, GLuint color_attachment, GLuint unit0_binding,
    std::span<const GLuint> other_handles, bool aliases_complete, bool pending_removal,
    u64 generation) {
    if (!aliases_complete || other_handles.size()>32 || !lease.owner ||
        current_color!=lease.owner || color_attachment!=lease.handle ||
        unit0_binding!=lease.handle || generation!=lease.registration_generation ||
        !SameNearestBorrowParams(*lease.owner,lease.owner_params)) return false;
    for (const GLuint handle:other_handles) if (handle && handle==lease.handle) return false;
    const auto fresh=DescribeNearestBorrowState(lease.owner,lease.info,0,lease.logical_read,
                                               lease.write_rect,pending_removal,generation);
    return fresh && fresh->handle==lease.handle && fresh->view==lease.view &&
           fresh->crop==lease.crop && fresh->read_rect==lease.read_rect &&
           fresh->read_interval==lease.read_interval &&
           SameNearestBorrowParams(fresh->logical_params,lease.logical_params);
}

std::optional<RasterizerCacheOpenGL::NearestBorrowLease>
RasterizerCacheOpenGL::DescribeNearestBorrow(const Surface& intended_color,
    const Pica::Texture::TextureInfo& info, u32 max_level, NearestBorrow::Rect logical_read,
    NearestBorrow::Rect write) const {
    return DescribeNearestBorrowState(intended_color,info,max_level,logical_read,write,
        remove_surfaces.count(intended_color)!=0,texture_lookup_generation);
}
bool RasterizerCacheOpenGL::RevalidateNearestBorrow(const NearestBorrowLease& lease,
    const Surface& current_color, GLuint color_attachment, GLuint unit0_binding,
    std::span<const GLuint> other_handles, bool aliases_complete) const {
    return RevalidateNearestBorrowState(lease,current_color,color_attachment,unit0_binding,
        other_handles,aliases_complete,remove_surfaces.count(lease.owner)!=0,
        texture_lookup_generation);
}

Surface RasterizerCacheOpenGL::GetTextureSurface(
    const Pica::TexturingRegs::FullTextureConfig& config) {
    Pica::Texture::TextureInfo info =
        Pica::Texture::TextureInfo::FromPicaRegister(config.config, config.format);
    return GetTextureSurface(info, config.config.lod.max_level);
}

Surface RasterizerCacheOpenGL::GetTextureSurface(const Pica::Texture::TextureInfo& info,
                                                 u32 max_level) {
    Common::FrameTiming::TextureAcquisitionContext context;
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Acquire);
    if (info.physical_address == 0) {
        return nullptr;
    }

    SurfaceParams params;
    params.addr = info.physical_address;
    params.width = info.width;
    params.height = info.height;
    params.is_tiled = true;
    params.pixel_format = SurfaceParams::PixelFormatFromTextureFormat(info.format);
    params.UpdateParams();

    u32 min_width = info.width >> max_level;
    u32 min_height = info.height >> max_level;
    if (min_width % 8 != 0 || min_height % 8 != 0) {
        // LOG_CRITICAL(Render_OpenGL, "Texture size ({}x{}) is not multiple of 8", min_width,
        //             min_height);
        // return nullptr;
        Surface src_surface;
        Common::Rectangle<u32> rect;
        std::tie(src_surface, rect) = GetSurfaceSubRect(params, ScaleMatch::Ignore, true);

        params.res_scale = src_surface->res_scale;
        Surface tmp_surface = CreateSurface(params);
        BlitTextures(src_surface, rect, tmp_surface, tmp_surface->GetScaledRect());

        remove_surfaces.emplace(tmp_surface);
        return tmp_surface;
    }

    auto surface = GetSurface(params, ScaleMatch::Ignore, true);

    // Update mipmap if necessary
    if (max_level != 0) {
        Common::FrameTiming::TextureAcquisitionScope mip_timing(
            Common::FrameTiming::TextureAcquisitionPhase::Mipmap);
        if (info.width != (min_width << max_level) || info.height != (min_height << max_level)) {
            for (u32 i = 1; i < max_level; ++i) {
                if ((info.width >> i) == 8) {
                    if (max_level > i) {
                        max_level = i;
                        break;
                    }
                }
                if ((info.height >> i) == 8) {
                    if (max_level > i) {
                        max_level = i;
                        break;
                    }
                }
            }
            min_width = info.width >> max_level;
            min_height = info.height >> max_level;
            if (info.width != (min_width << max_level) ||
                info.height != (min_height << max_level)) {
                LOG_CRITICAL(Render_OpenGL,
                             "Texture size ({}x{}) does not support required mipmap level ({})",
                             params.width, params.height, max_level);
                return nullptr;
            }
        }

        if (max_level >= 8) {
            // since PICA only supports texture size between 8 and 1024, there are at most eight
            // possible mipmap levels including the base.
            LOG_CRITICAL(Render_OpenGL, "Unsupported mipmap level {}", max_level);
            return nullptr;
        }
        const FormatTuple& format_tuple = GetFormatTuple(params.pixel_format);

        // Allocate more mipmap level if necessary
        if (surface->max_level < max_level) {
            GLuint old_tex = OpenGLState::BindTexture2D(0, surface->texture.handle);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, max_level);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            u32 width;
            u32 height;
            if (surface->custom_tex_info) {
                width = surface->custom_tex_info->width;
                height = surface->custom_tex_info->height;
            } else {
                width = surface->GetScaledWidth();
                height = surface->GetScaledHeight();
            }
            for (u32 level = surface->max_level + 1; level <= max_level; ++level) {
                glTexImage2D(GL_TEXTURE_2D, level, format_tuple.internal_format, width >> level,
                             height >> level, 0, format_tuple.format, format_tuple.type, nullptr);
            }
            surface->max_level = max_level;
            if (surface->custom_tex_info) {
                // TODO: proper mipmap support for custom textures
                glGenerateMipmap(GL_TEXTURE_2D);
                OpenGLState::BindTexture2D(0, old_tex);
                return surface;
            }
            OpenGLState::BindTexture2D(0, old_tex);
        }

        // Blit mipmaps that have been invalidated
        OpenGLState prev_state = OpenGLState::GetCurState();
        OpenGLState state;
        state.draw.read_framebuffer = g_read_framebuffer.handle;
        state.draw.draw_framebuffer = g_draw_framebuffer.handle;
        SurfaceParams params = *surface;
        for (u32 level = 1; level <= max_level; ++level) {
            // In PICA all mipmap levels are stored next to each other
            params.addr += params.width * params.height * params.GetFormatBpp() / 8;
            params.width /= 2;
            params.height /= 2;
            params.stride = 0; // reset stride and let UpdateParams re-initialize it
            params.UpdateParams();
            auto& watcher = surface->level_watchers[level - 1];
            if (!watcher || !watcher->Get()) {
                auto level_surface = GetSurface(params, ScaleMatch::Ignore, true);
                if (level_surface) {
                    watcher = level_surface->CreateWatcher();
                } else {
                    watcher = nullptr;
                }
            }

            if (watcher && !watcher->IsValid()) {
                auto level_surface = watcher->Get();
                if (!level_surface->invalid_regions.empty()) {
                    ValidateSurface(level_surface, level_surface->addr, level_surface->size);
                }
                state.SubApply();
                if (!surface->custom_tex_info) {
                    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                           level_surface->texture.handle, 0);
                    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                           GL_TEXTURE_2D, 0, 0);

                    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                           surface->texture.handle, level);
                    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                                           GL_TEXTURE_2D, 0, 0);

                    auto src_rect = level_surface->GetScaledRect();
                    auto dst_rect = params.GetScaledRect();
                    glBlitFramebuffer(src_rect.left, src_rect.bottom, src_rect.right, src_rect.top,
                                      dst_rect.left, dst_rect.bottom, dst_rect.right, dst_rect.top,
                                      GL_COLOR_BUFFER_BIT, GL_LINEAR);
                }
                watcher->Validate();
            }
        }
        prev_state.SubApply();
    }

    return surface;
}

const CachedTextureCube& RasterizerCacheOpenGL::GetTextureCube(const TextureCubeConfig& config) {
    auto hash_key = Common::ComputeHash64(&config, sizeof(config));
    auto& cube = texture_cube_cache[hash_key];

    struct Face {
        Face(std::shared_ptr<SurfaceWatcher>& watcher, PAddr address, GLenum gl_face)
            : watcher(watcher), address(address), gl_face(gl_face) {}
        std::shared_ptr<SurfaceWatcher>& watcher;
        PAddr address;
        GLenum gl_face;
    };

    const std::array<Face, 6> faces{{
        {cube.px, config.px, GL_TEXTURE_CUBE_MAP_POSITIVE_X},
        {cube.nx, config.nx, GL_TEXTURE_CUBE_MAP_NEGATIVE_X},
        {cube.py, config.py, GL_TEXTURE_CUBE_MAP_POSITIVE_Y},
        {cube.ny, config.ny, GL_TEXTURE_CUBE_MAP_NEGATIVE_Y},
        {cube.pz, config.pz, GL_TEXTURE_CUBE_MAP_POSITIVE_Z},
        {cube.nz, config.nz, GL_TEXTURE_CUBE_MAP_NEGATIVE_Z},
    }};

    Pica::Texture::TextureInfo tex_info;
    for (const Face& face : faces) {
        if (!face.watcher || !face.watcher->Get()) {
            tex_info.physical_address = face.address;
            tex_info.height = tex_info.width = config.width;
            tex_info.format = config.format;
            tex_info.SetDefaultStride();
            auto surface = GetTextureSurface(tex_info);
            if (surface) {
                face.watcher = surface->CreateWatcher();
            } else {
                // Can occur when texture address is invalid. We mark the watcher with nullptr
                // in this case and the content of the face wouldn't get updated. These are
                // usually leftover setup in the texture unit and games are not supposed to draw
                // using them.
                face.watcher = nullptr;
            }
        }
    }

    if (cube.texture.handle == 0) {
        for (const Face& face : faces) {
            if (face.watcher) {
                auto surface = face.watcher->Get();
                cube.res_scale = std::max(cube.res_scale, surface->res_scale);
            }
        }

        cube.texture.Create();
        AllocateTextureCube(
            cube.texture.handle,
            GetFormatTuple(CachedSurface::PixelFormatFromTextureFormat(config.format)),
            cube.res_scale * config.width);
    }

    u32 scaled_size = cube.res_scale * config.width;

    OpenGLState prev_state = OpenGLState::GetCurState();
    OpenGLState state;
    state.draw.read_framebuffer = g_read_framebuffer.handle;
    state.draw.draw_framebuffer = g_draw_framebuffer.handle;
    for (const Face& face : faces) {
        if (face.watcher && !face.watcher->IsValid()) {
            auto surface = face.watcher->Get();
            if (!surface->invalid_regions.empty()) {
                ValidateSurface(surface, surface->addr, surface->size);
            }
            state.SubApply();
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   surface->texture.handle, 0);
            glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                                   0, 0);

            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, face.gl_face,
                                   cube.texture.handle, 0);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D,
                                   0, 0);

            auto src_rect = surface->GetScaledRect();
            glBlitFramebuffer(src_rect.left, src_rect.bottom, src_rect.right, src_rect.top, 0, 0,
                              scaled_size, scaled_size, GL_COLOR_BUFFER_BIT, GL_LINEAR);
            face.watcher->Validate();
        }
    }
    prev_state.SubApply();
    return cube;
}

void RasterizerCacheOpenGL::ObserveFramebufferSelection(const SurfaceParams& original,
    const SurfaceParams& effective, const Surface& legacy, const Surface& depth,
    const Common::Rectangle<u32>& color_rect, const Common::Rectangle<u32>& depth_rect,
    SurfaceInterval viewport, bool depth_requested) {
    if (!validation_copy_trace || !validation_copy_trace->InWindow()) return;
    auto& trace = *validation_copy_trace;
    ValidationCopyTrace::FramebufferEvent e;
    e.frame = VideoCore::GetCurrentFrame(); e.original = original; e.effective = effective;
    e.legacy_present = legacy != nullptr; e.depth_present = depth != nullptr; e.depth_requested = depth_requested;
    e.legacy_rect = color_rect; e.depth_rect = depth_rect;
    FramebufferCandidateVisits visits;
    const auto proposed = FindTightFramebufferCandidate(surface_cache, effective, remove_surfaces, visits);
    e.proposed_present = proposed != nullptr; e.visits = visits.visited; e.compatible_visits = visits.compatible;
    e.changed = proposed && proposed != legacy;
    if (legacy) {
        e.legacy_query_rect = legacy->GetScaledSubRect(effective);
        e.legacy_full_valid = legacy->IsRegionValid(effective.GetInterval());
        e.legacy_viewport_valid = legacy->IsRegionValid(viewport);
    }
    if (proposed) {
        e.proposed_rect = proposed->GetScaledSubRect(effective);
        e.same_rect = e.proposed_rect == color_rect;
        e.depth_compatible = !depth || e.proposed_rect == depth_rect;
        e.proposed_full_valid = proposed->IsRegionValid(effective.GetInterval());
        e.proposed_viewport_valid = proposed->IsRegionValid(viewport);
        e.mip_or_special_risk = proposed->max_level != 0;
    }
    const auto textures = Pica::g_state.regs.texturing.GetTextures();
    for (size_t unit = 0; unit < textures.size(); ++unit) {
        const auto& t = textures[unit]; auto& sample = e.samplers[unit];
        sample.enabled = t.enabled;
        sample.raw_type = static_cast<u32>(t.config.type.Value());
        sample.effective_type = unit == 0 ? sample.raw_type : 0;
        sample.max_level = t.config.lod.max_level;
        sample.address = t.config.GetPhysicalAddress(); sample.width = t.config.width;
        sample.height = t.config.height; sample.format = unsigned(t.format);
        const u32 width = t.config.width, height = t.config.height;
        sample.prediction_available = t.enabled && width && height && !(width % 8) && !(height % 8) &&
            unsigned(t.format) <= 13 && t.config.GetPhysicalAddress() != 0;
        if (sample.prediction_available) {
            sample.params.addr = t.config.GetPhysicalAddress(); sample.params.width = width;
            sample.params.height = height; sample.params.is_tiled = true;
            sample.params.pixel_format = SurfaceParams::PixelFormatFromTextureFormat(t.format);
            sample.params.UpdateParams();
            sample.exact_proposal_layout = proposed && proposed->ExactMatch(sample.params);
        }
        if (t.enabled && (!sample.prediction_available || sample.effective_type != 0 || sample.max_level != 0))
            e.mip_or_special_risk = true;
        e.feedback_risk |= sample.exact_proposal_layout;
    }
    // Weak-ID scans are needed only for retained details, never for aggregate flags.
    if (trace.census_count < trace.census_details.size()) {
        e.legacy = trace.Compact(legacy); e.proposed = trace.Compact(proposed); e.depth = trace.Compact(depth);
    }
    trace.RecordFramebuffer(e);
}

SurfaceSurfaceRect_Tuple RasterizerCacheOpenGL::GetFramebufferSurfaces(
    bool using_color_fb, bool using_depth_fb, const Common::Rectangle<s32>& viewport_rect) {
    const auto& config = Pica::g_state.regs.framebuffer.framebuffer;

    Common::Rectangle<u32> viewport_clamped{
        static_cast<u32>(std::clamp(viewport_rect.left, 0, static_cast<s32>(config.GetWidth()))),
        static_cast<u32>(std::clamp(viewport_rect.top, 0, static_cast<s32>(config.GetHeight()))),
        static_cast<u32>(std::clamp(viewport_rect.right, 0, static_cast<s32>(config.GetWidth()))),
        static_cast<u32>(
            std::clamp(viewport_rect.bottom, 0, static_cast<s32>(config.GetHeight())))};

    // get color and depth surfaces
    SurfaceParams color_params;
    color_params.is_tiled = true;
    color_params.res_scale = resolution_scale_factor;
    color_params.width = config.GetWidth();
    color_params.height = config.GetHeight();

    SurfaceParams effective_color_params = color_params;
    SurfaceParams depth_params = color_params;

    SurfaceInterval color_vp_interval;
    SurfaceInterval depth_vp_interval;

    Common::Rectangle<u32> depth_rect{};
    Surface depth_surface = nullptr;
    if (using_depth_fb) {
        depth_params.addr = config.GetDepthBufferPhysicalAddress();
        depth_params.pixel_format = SurfaceParams::PixelFormatFromDepthFormat(config.depth_format);
        depth_params.UpdateParams();
        depth_vp_interval = depth_params.GetSubRectInterval(viewport_clamped);

        std::tie(depth_surface, depth_rect) =
            GetSurfaceSubRect(depth_params, ScaleMatch::Exact, false);
    }

    Common::Rectangle<u32> color_rect{};
    Surface color_surface = nullptr;
    if (using_color_fb) {
        color_params.addr = config.GetColorBufferPhysicalAddress();
        color_params.pixel_format = SurfaceParams::PixelFormatFromColorFormat(config.color_format);
        color_params.UpdateParams();
        effective_color_params = color_params;
        color_vp_interval = color_params.GetSubRectInterval(viewport_clamped);
        if (depth_surface && depth_rect.bottom > 0) {
            SurfaceParams new_params = color_params;
            new_params.height = depth_rect.top / depth_surface->res_scale;
            new_params.UpdateParams();
            effective_color_params = new_params;
            std::tie(color_surface, color_rect) =
                GetSurfaceSubRect(new_params, ScaleMatch::Exact, false);
            color_rect.bottom += depth_rect.bottom;
        } else {
            std::tie(color_surface, color_rect) =
                GetSurfaceSubRect(color_params, ScaleMatch::Exact, false);
            // adjust depth surface
            if (depth_surface && color_rect.bottom > 0) {
                SurfaceParams new_params = depth_params;
                new_params.height = color_rect.top / color_surface->res_scale;
                new_params.UpdateParams();
                remove_surfaces.emplace(depth_surface);
                std::tie(depth_surface, depth_rect) =
                        GetSurfaceSubRect(new_params, ScaleMatch::Exact, false);
                depth_rect.bottom += color_rect.bottom;
            }
        }
    }

    if (color_surface != nullptr) {
        if (depth_surface != nullptr && color_rect != depth_rect) {
            // Color and Depth surfaces must have the same dimensions and offsets
            auto new_color_surface = GetSurface(color_params, ScaleMatch::Exact, false);
            effective_color_params = color_params;
            if (new_color_surface != color_surface) {
                remove_surfaces.emplace(color_surface);
                color_surface = new_color_surface;
            }
            color_rect = color_surface->GetScaledRect();
            if (color_rect != depth_rect) {
                auto new_depth_surface = GetSurface(depth_params, ScaleMatch::Exact, false);
                if (new_depth_surface != depth_surface) {
                    remove_surfaces.emplace(depth_surface);
                    depth_surface = new_depth_surface;
                }
            }
        }
    } else if (depth_surface != nullptr) {
        color_rect = depth_rect;
    }

    if (validation_copy_trace && using_color_fb && color_params.pixel_format == PixelFormat::RGBA8 &&
        !Pica::g_state.regs.framebuffer.IsShadowRendering())
        ObserveFramebufferSelection(color_params, effective_color_params, color_surface, depth_surface,
                                    color_rect, depth_rect, color_vp_interval, using_depth_fb);

    if (tight_framebuffer_backing && using_color_fb) {
        color_surface = SelectTightFramebufferBacking(
            surface_cache, effective_color_params, remove_surfaces, color_surface, depth_surface,
            color_rect, depth_rect, Pica::g_state.regs.framebuffer.IsShadowRendering(),
            Pica::g_state.regs.texturing.GetTextures());
    }

    if (color_surface != nullptr) {
        ValidateSurface(color_surface, boost::icl::first(color_vp_interval),
                        boost::icl::length(color_vp_interval));
        color_surface->InvalidateAllWatcher();
        color_surface->last_used_frame = VideoCore::GetCurrentFrame();
    }
    if (depth_surface != nullptr) {
        ValidateSurface(depth_surface, boost::icl::first(depth_vp_interval),
                        boost::icl::length(depth_vp_interval));
        depth_surface->InvalidateAllWatcher();
        depth_surface->last_used_frame = VideoCore::GetCurrentFrame();
    }

    return std::make_tuple(color_surface, depth_surface, color_rect);
}

Surface RasterizerCacheOpenGL::GetFillSurface(const GPU::Regs::MemoryFillConfig& config) {
    Surface new_surface = std::make_shared<CachedSurface>();
#if defined(__ANDROID__)
    new_surface->remap_trace_id = RemapLayoutTrace::NewID();
#endif

    new_surface->addr = config.GetStartAddress();
    new_surface->end = config.GetEndAddress();
    new_surface->size = new_surface->end - new_surface->addr;
    new_surface->type = SurfaceType::Fill;
    new_surface->res_scale = std::numeric_limits<u16>::max();

    std::memcpy(&new_surface->fill_data[0], &config.value_32bit, 4);
    if (config.fill_32bit) {
        new_surface->fill_size = 4;
    } else if (config.fill_24bit) {
        new_surface->fill_size = 3;
    } else {
        new_surface->fill_size = 2;
    }

    if (validation_copy_trace) validation_copy_trace->Created(new_surface);
    RegisterSurface(new_surface);
    new_surface->last_used_frame = VideoCore::GetCurrentFrame();
    return new_surface;
}

SurfaceRect_Tuple RasterizerCacheOpenGL::GetTexCopySurface(const SurfaceParams& params) {
    Common::Rectangle<u32> rect{};

    Surface match_surface;
    {
        Cara::TextureCopyTrace::Scope phase(Cara::TextureCopyTrace::Phase::SourceLookup);
        match_surface = FindMatch<MatchFlags::TexCopy | MatchFlags::Invalid>(
            surface_cache, params, ScaleMatch::Ignore);
    }

    if (match_surface != nullptr) {
        Cara::TextureCopyTrace::Source(*match_surface);
        {
            Cara::TextureCopyTrace::Scope phase(Cara::TextureCopyTrace::Phase::SourceValidate);
            ValidateSurface(match_surface, params.addr, params.size);
        }

        SurfaceParams match_subrect;
        if (params.width != params.stride) {
            const u32 tiled_size = match_surface->is_tiled ? 8 : 1;
            match_subrect = params;
            match_subrect.width = match_surface->PixelsInBytes(params.width) / tiled_size;
            match_subrect.stride = match_surface->PixelsInBytes(params.stride) / tiled_size;
            match_subrect.height *= tiled_size;
        } else {
            match_subrect = match_surface->FromInterval(params.GetInterval());
            ASSERT(match_subrect.GetInterval() == params.GetInterval());
        }

        rect = match_surface->GetScaledSubRect(match_subrect);
        match_surface->last_used_frame = VideoCore::GetCurrentFrame();
    }

    return std::make_tuple(match_surface, rect);
}

void RasterizerCacheOpenGL::DuplicateSurface(const Surface& src_surface,
                                             const Surface& dest_surface) {
    ASSERT(dest_surface->addr <= src_surface->addr && dest_surface->end >= src_surface->end);

    BlitSurfaces(src_surface, src_surface->GetScaledRect(), dest_surface,
                 dest_surface->GetScaledSubRect(*src_surface));

    dest_surface->invalid_regions -= src_surface->GetInterval();
    dest_surface->invalid_regions += src_surface->invalid_regions;

    SurfaceRegions regions;
    for (const auto& pair : RangeFromInterval(dirty_regions, src_surface->GetInterval())) {
        if (pair.second == src_surface) {
            regions += pair.first;
        }
    }
    for (const auto& interval : regions) {
        dirty_regions.set({interval, dest_surface});
    }
}

bool RasterizerCacheOpenGL::TryRemapSurface(const Surface& destination, const SurfaceParams& params,
                                               SurfaceInterval* remapped_interval,
                                               const SurfaceInterval* requested_interval) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    OwnerChainTrace::CostScope transfer_cost([&] { return std::array<OwnerChainTrace::U,4>{5,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(destination?destination->remap_trace_id:0); });
#endif
    static const bool native_rgba8 = [] {
        const char* value = std::getenv("CARA_NATIVE_RGBA8_SURFACE_REMAP");
        return value && std::strcmp(value, "1") == 0;
    }();
    const auto native_pair = [&](const Surface& source) {
        return native_rgba8 && source->type == SurfaceType::Color &&
               destination->type == SurfaceType::Color && PlanNativeRGBA8RemapEncoding(
            source->pixel_format == PixelFormat::RGBA8,
            destination->pixel_format == PixelFormat::RGBA8, source->addr, destination->addr,
            source->is_tiled, destination->is_tiled).supported;
    };
    static const bool byte_remap = [] {
        const char* value = std::getenv("CARA_GPU_BYTE_SURFACE_REMAP");
        return !value || std::strcmp(value, "1") == 0;
    }();
    if (!byte_remap) {
        const auto eligible = [](const Surface& surface) {
            return surface->pixel_format == PixelFormat::RGBA8 && surface->res_scale == 1 &&
                   surface->width != 0 && surface->height != 0 && surface->width == surface->stride &&
                   (!surface->is_tiled || ((surface->width | surface->height) & 7) == 0) &&
                   (surface->addr & 3) == 0 && surface->texture.handle != 0 && !surface->custom_tex_info;
        };
        if ((!GLES && !native_pair(destination)) || !eligible(destination)) return false;
        const auto interval = params.GetInterval();
        if (params.addr < destination->addr || params.end > destination->end) return false;
        for (const auto& group : RangeFromInterval(surface_cache, interval)) {
            for (const auto& source : group.second) {
                if (source == destination || !eligible(source) || (!GLES && !native_pair(source)) ||
                    source->texture.handle == destination->texture.handle ||
                    params.addr < source->addr || params.end > source->end ||
                    !source->IsRegionValid(interval) || destination->addr < source->addr ||
                    destination->end > source->end) continue;
                Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::SurfaceRemap);
                if (!surface_remapper) surface_remapper = std::make_unique<SurfaceRemapper>();
                if (!surface_remapper->RemapRGBA8(source->texture.handle, *source,
                                                  destination->texture.handle, *destination,
                                                  destination->GetSubRect(params), !GLES)) continue;
#if defined(__ANDROID__)
                if (RemapOriginProfile::Enabled())
                    RemapOriginProfile::Observe(*source, *destination, boost::icl::first(interval), boost::icl::last_next(interval));
                RemapLayoutTrace::Remap(*source, *destination, params,
                    boost::icl::first(interval), boost::icl::last_next(interval), VideoCore::GetCurrentFrame());
#endif
                destination->InvalidateAllWatcher();
                if (Common::FrameTiming::counters.enabled) {
                    ++Common::FrameTiming::counters.surface_remap_calls;
                    Common::FrameTiming::counters.surface_remap_bytes += params.size;
                }
                if (remapped_interval) *remapped_interval = interval;
                return true;
            }
        }
        return false;
    }
    const auto eligible = [](const Surface& surface) {
        return (surface->pixel_format == PixelFormat::RGBA8 ||
                surface->pixel_format == PixelFormat::RGB8) && surface->res_scale == 1 &&
               surface->width != 0 && surface->height != 0 && surface->width == surface->stride &&
               (!surface->is_tiled || ((surface->width | surface->height) & 7) == 0) &&
               surface->texture.handle != 0 && !surface->custom_tex_info;
    };
    if ((!GLES && !native_pair(destination)) || !eligible(destination)) return false;
    const auto interval = requested_interval ? *requested_interval : params.GetInterval();
    if (params.addr < destination->addr || params.end > destination->end) return false;
    for (const auto& group : RangeFromInterval(surface_cache, interval)) {
        for (const auto& source : group.second) {
            if (source == destination || !eligible(source) || (!GLES && !native_pair(source)) ||
                source->texture.handle == destination->texture.handle) continue;
            // Split at valid source ownership boundaries before selecting a whole
            // pixel/tile rectangle. Never align outwards across CPU-owned bytes.
            const auto valid_regions = SurfaceRegions(interval & source->GetInterval()) -
                                       source->invalid_regions;
            for (const auto& valid : valid_regions) {
                const u64 unit = destination->BytesInPixels(destination->is_tiled ? 64 : 1);
                const u64 row = destination->BytesInPixels(destination->stride *
                                                          (destination->is_tiled ? 8 : 1));
                const auto span = SurfaceRemapLayout::RectangleSpan(destination->addr, row, unit,
                    {boost::icl::first(valid), boost::icl::last_next(valid)});
                if (!span) continue;
                const SurfaceInterval candidate(static_cast<PAddr>(span.begin),
                                                static_cast<PAddr>(span.end));
                if (!remapped_interval && candidate != interval) continue;
                const auto copy_params = destination->FromInterval(candidate);
                if (copy_params.GetInterval() != candidate || !source->IsRegionValid(candidate)) continue;
                Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::SurfaceRemap);
                if (!surface_remapper) surface_remapper = std::make_unique<SurfaceRemapper>();
                if (!surface_remapper->RemapBytes(source->texture.handle, *source,
                                                  destination->texture.handle, *destination,
                                                  destination->GetSubRect(copy_params), !GLES)) continue;
#if defined(__ANDROID__)
                if (RemapOriginProfile::Enabled())
                    RemapOriginProfile::Observe(*source, *destination, span.begin, span.end);
                RemapLayoutTrace::Remap(*source, *destination, copy_params,
                    span.begin, span.end, VideoCore::GetCurrentFrame());
#endif
                destination->InvalidateAllWatcher();
                if (Common::FrameTiming::counters.enabled) {
                    ++Common::FrameTiming::counters.surface_remap_calls;
                    Common::FrameTiming::counters.surface_remap_bytes += span.end - span.begin;
                }
                if (remapped_interval) *remapped_interval = candidate;
                return true;
            }
        }
    }
    return false;
}

void RasterizerCacheOpenGL::ValidateSurface(const Surface& surface, PAddr addr, u32 size) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    OwnerChainTrace::CostScope transfer_cost([&] { return std::array<OwnerChainTrace::U,4>{3,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(surface?surface->remap_trace_id:0); });
#endif
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Validation);
    const u64 copy_invocation = validation_copy_trace ? ++validation_copy_trace->invocations : 0;
    u64 copy_fragment = 0;
    if (size == 0)
        return;

    const SurfaceInterval validate_interval(addr, addr + size);

    if (surface->type == SurfaceType::Fill) {
        // Sanity check, fill surfaces will always be valid when used
        ASSERT(surface->IsRegionValid(validate_interval));
        return;
    }

    // An entirely valid surface has no regions for the validation loop to
    // process. Avoid constructing its empty intersection; retain the timing
    // scope and the size/Fill sanity checks above. The override permits a
    // same-build comparison with the original path.
    static const bool empty_fastpath = [] {
        const char* value = std::getenv("CARA_VALIDATE_EMPTY_FASTPATH");
        return !value || std::strcmp(value, "0") != 0;
    }();
    if (empty_fastpath && surface->invalid_regions.empty()) return;

    auto validate_regions = surface->invalid_regions & validate_interval;
    auto notify_validated = [&](SurfaceInterval interval) {
        surface->invalid_regions.erase(interval);
        validate_regions.erase(interval);
    };

    while (true) {
        const auto it = validate_regions.begin();
        if (it == validate_regions.end())
            break;

        if (validation_copy_trace) ++copy_fragment;
        const auto interval = *it & validate_interval;
        // Look for a valid surface to copy from
        SurfaceParams params = surface->FromInterval(interval);

        SurfaceInterval copy_interval;
        Surface copy_surface = FindMatch<MatchFlags::Copy>(surface_cache, params, ScaleMatch::Ignore,
                                                         interval, nullptr, false, &copy_interval);
        if (copy_surface != nullptr) {
            // params was normalized with FromInterval(interval); reuse the exact
            // winning interval without recomputing its valid-region intersection.
            if (validation_copy_trace && validation_copy_trace->InWindow()) {
                ValidationCopyTrace::Entry event;
                event.join = Cara::GuestGPUTrace::CurrentValidationCopyJoin();
                event.invocation = copy_invocation; event.fragment = copy_fragment;
                event.frame = VideoCore::GetCurrentFrame();

                event.requested_start = addr; event.requested_end = addr + size;
                event.invalid_start = boost::icl::first(interval);
                event.invalid_end = boost::icl::last_next(interval);
                event.actual_start = boost::icl::first(copy_interval);
                event.actual_end = boost::icl::last_next(copy_interval);
                event.bytes = u64(event.actual_end) - event.actual_start;
                event.src = validation_copy_trace->Snapshot(copy_surface);
                event.dst = validation_copy_trace->Snapshot(surface);
                event.fill = copy_surface->type == SurfaceType::Fill;
                event.source_valid = copy_surface->IsRegionValid(copy_interval);
                ValidationCopyTrace::ObserveCopyInputs(event, copy_surface, surface);
                validation_copy_trace->ObserveDrawAttachments(event, copy_surface, surface);
                if(validation_copy_trace->quad_uv_plan_enabled)
                    validation_copy_trace->ObserveQuadUVPlan(event,copy_surface,surface);
                const auto rect_params = surface->FromInterval(copy_interval);
                if (!event.fill) event.src_rect = copy_surface->GetScaledSubRect(rect_params);
                event.dst_rect = surface->GetScaledSubRect(rect_params);
                u64 cpu_start = 0, cpu_end = 0;
                const bool before_ok = ValidationCopyTrace::CPUTime(cpu_start);
                const auto wall_start = std::chrono::steady_clock::now();
                CopySurface(copy_surface, surface, copy_interval);
                const auto wall_end = std::chrono::steady_clock::now();
                const bool after_ok = ValidationCopyTrace::CPUTime(cpu_end);
                event.wall.valid = wall_end >= wall_start;
                if (event.wall.valid)
                    event.wall.ns = static_cast<u64>(std::chrono::duration_cast<
                        std::chrono::nanoseconds>(wall_end - wall_start).count());
                event.cpu = ValidationCopyProfile::Delta(before_ok, cpu_start, after_ok, cpu_end);
                validation_copy_trace->Record(event);
            } else {
                CopySurface(copy_surface, surface, copy_interval);
            }
            notify_validated(copy_interval);
            continue;
        }

        // Preserve guest byte addressing across a tiling/stride alias without
        // synchronously exporting the source render target through CPU memory.
        SurfaceInterval remapped_interval;
        if (gpu_surface_remap && TryRemapSurface(surface, params, &remapped_interval, &interval)) {
            notify_validated(remapped_interval);
            continue;
        }

        // Try to find surface in cache with different format
        // that can can be reinterpreted to the requested format.
        SurfaceInterval reinterpreted_interval;
        if (ValidateByReinterpretation(surface, params, interval, &reinterpreted_interval)) {
            notify_validated(reinterpreted_interval);
            continue;
        }

        // Could not find a matching reinterpreter, check if we need to implement a
        // reinterpreter
        if (NoUnimplementedReinterpretations(surface, params, interval) &&
            !IntervalHasInvalidPixelFormat(params, interval)) {
            // No surfaces were found in the cache that had a matching bit-width.
            // If the region was created entirely on the GPU,
            // assume it was a developer mistake and skip flushing.
            if (boost::icl::contains(dirty_regions, interval)) {
                LOG_DEBUG(Render_OpenGL, "Region created fully on GPU and reinterpretation is "
                                         "invalid. Skipping validation");
                validate_regions.erase(interval);
                continue;
            }
        }

        // Load data from 3DS memory
        if (surface->pixel_format < PixelFormat::D16 || surface->pixel_format == PixelFormat::D16 ||
            surface->pixel_format == PixelFormat::D24 || surface->pixel_format == PixelFormat::D24S8) {
            const auto flush_for_ram = [&] {
                const auto previous_reason = flush_reason;
                const auto previous_destination = validation_destination;
                if (trace_flushes) validation_destination = surface->FromInterval(interval);
                flush_reason = FlushReason::Validation;
                SCOPE_EXIT({ flush_reason = previous_reason; validation_destination = previous_destination; });
                FlushRegion(params.addr, params.size);
                if (!VideoCore::Memory()->GetPhysicalPointer(params.addr) ||
                    !VideoCore::Memory()->GetPhysicalPointer(params.end-1))
                    throw std::runtime_error("Surface RAM validation source unavailable");
                if (GLES && surface->pixel_format >= PixelFormat::D16 && glGetError()!=GL_NO_ERROR)
                    throw std::runtime_error("Depth RAM upload has a preexisting GL error");
            };
            if (surface_upload_trace) {
                const auto owners = surface_upload_trace->SnapshotOwners(dirty_regions,
                    SurfaceInterval(params.addr, params.end), interval);
                flush_for_ram();
                const auto rect = surface->GetSubRect(params);
                const auto started = std::chrono::steady_clock::now();
                surface->LoadGLBuffer(params.addr, params.end);
                const auto loaded = std::chrono::steady_clock::now();
                surface->UploadGLTexture(rect, format_reinterpreter.get());
                const auto uploaded = std::chrono::steady_clock::now();
                surface_upload_trace->Record(surface, params.addr, params.end, rect,
                    std::chrono::duration<double>(loaded - started).count(),
                    std::chrono::duration<double>(uploaded - loaded).count(), owners);
            } else {
                flush_for_ram();
                surface->LoadGLBuffer(params.addr, params.end);
                surface->UploadGLTexture(surface->GetSubRect(params), format_reinterpreter.get());
            }
        } else {
            throw std::runtime_error("Cannot validate unsupported surface format from RAM");
        }
        if (GLES && surface->pixel_format >= PixelFormat::D16 && glGetError()!=GL_NO_ERROR)
            throw std::runtime_error("Depth RAM upload failed; surface remains invalid");
        notify_validated(params.GetInterval());
    }
}

bool RasterizerCacheOpenGL::NoUnimplementedReinterpretations(const Surface& surface,
                                                             SurfaceParams& params,
                                                             const SurfaceInterval& interval) {
    Common::FrameTiming::TextureAcquisitionScope texture_timing(
        Common::FrameTiming::TextureAcquisitionPhase::Reinterpretation);
    const bool profile = Common::FrameTiming::RenderBookkeepingProfileEnabled();
    Common::FrameTiming::Scope timing(Common::FrameTiming::Phase::ReinterpretCheck, profile);
    static const bool reuse = [] {
        const char* value = std::getenv("CARA_RENDER_BOOKKEEPING_REUSE");
        return value && std::strcmp(value, "1") == 0;
    }();
    const bool count_lookups = Common::FrameTiming::counters.enabled && (profile || reuse);
    // RGBA8 is the only repeated entry (nine implicit zero initializers).
    // The first matching format for 32bpp is RGBA8, so one cached slot suffices.
    ReinterpretLookupCache<PixelFormat, Surface, 1> lookup_cache;
    bool seen_rgba8 = false;
    if (count_lookups) ++Common::FrameTiming::counters.render_reinterpret_invocations;
    static constexpr std::array<PixelFormat, 17> all_formats{
        PixelFormat::RGBA8, PixelFormat::RGB8,   PixelFormat::RGB5A1, PixelFormat::RGB565,
        PixelFormat::RGBA4, PixelFormat::D16,    PixelFormat::D24, PixelFormat::D24S8,
    };
    bool implemented = true;
    for (PixelFormat format : all_formats) {
        if (SurfaceParams::GetFormatBpp(format) == surface->GetFormatBpp()) {
            params.pixel_format = format;
            // This could potentially be expensive,
            // although experimentally it hasn't been too bad
            if (count_lookups) {
                if (format == PixelFormat::RGBA8) {
                    if (seen_rgba8) ++Common::FrameTiming::counters.render_reinterpret_repeat_opportunities;
                    seen_rgba8 = true;
                }
            }
            const auto result = lookup_cache.Get(reuse, format, [&] {
                if (count_lookups) ++Common::FrameTiming::counters.render_reinterpret_find_calls;
                return FindMatch<MatchFlags::Copy>(surface_cache, params, ScaleMatch::Ignore, interval);
            });
            if (count_lookups && result.reused)
                ++Common::FrameTiming::counters.render_reinterpret_avoided_calls;
            const Surface& test_surface = result.value;
            if (test_surface != nullptr) {
                LOG_WARNING(Render_OpenGL, "Missing pixel_format reinterpreter: {} -> {}", (u32)format,
                            (u32)surface->pixel_format);
                implemented = false;
            }
        }
    }
    return implemented;
}

bool RasterizerCacheOpenGL::IntervalHasInvalidPixelFormat(SurfaceParams& params,
                                                          const SurfaceInterval& interval) {
    params.pixel_format = PixelFormat::Invalid;
    for (const auto& set : RangeFromInterval(surface_cache, interval))
        for (const auto& surface : set.second)
            if (surface->pixel_format == PixelFormat::Invalid) {
                LOG_WARNING(Render_OpenGL, "Surface found with invalid pixel format");
                return true;
            }
    return false;
}

bool RasterizerCacheOpenGL::ValidateByReinterpretation(const Surface& surface,
                                                       const SurfaceParams& params,
                                                       const SurfaceInterval& interval,
                                                       SurfaceInterval* copied_interval) {
    Common::FrameTiming::TextureAcquisitionScope texture_timing(
        Common::FrameTiming::TextureAcquisitionPhase::Reinterpretation);
    for (const auto& entity : format_reinterpreter->GetReinterpreters()) {
        if (entity.dst_format != surface->pixel_format) continue;
        auto source_params = params;
        source_params.pixel_format = entity.src_format;
        Surface source = FindMatch<MatchFlags::Copy>(surface_cache, source_params,
                                                   ScaleMatch::Ignore, interval);
        if (!source) continue;
        const auto copied = source_params.GetCopyableInterval(source);
        // An invalid byte span need not be a whole texture rectangle. Copying
        // neighboring bytes is safe only when the source is current for the
        // entire actual rectangle; CPU/other GPU writes invalidate that source.
        // Require progress, destination containment and copyability for this
        // actual interval, rather than FindMatch's narrower selection interval.
        if (boost::icl::length(copied) == 0 ||
            boost::icl::length(copied & interval) == 0 ||
            boost::icl::first(copied) < surface->addr ||
            boost::icl::last_next(copied) > surface->end ||
            !source->IsRegionValid(copied) || !source->CanCopy(source_params, copied)) continue;
        const auto copy_params = surface->FromInterval(copied);
        if (copy_params.GetInterval() != copied || !surface->CanSubRect(copy_params)) continue;
        const auto src_rect = source->GetScaledSubRect(copy_params);
        const auto dst_rect = surface->GetScaledSubRect(copy_params);
        if (!entity.reinterpreter->ReinterpretChecked(source->texture.handle, src_rect,
                g_read_framebuffer.handle, surface->texture.handle, dst_rect,
                g_draw_framebuffer.handle, source->GetScaledWidth(), source->GetScaledHeight())) continue;
        if (copied_interval) *copied_interval = copied;
        return true;
    }
    return false;
}

bool RasterizerCacheOpenGL::ExportDepthForCPU(const Surface& surface, const SurfaceInterval& interval) {
    const auto format=surface->pixel_format;
    if (!GLES || (format!=PixelFormat::D16 && format!=PixelFormat::D24 && format!=PixelFormat::D24S8) ||
        !surface->res_scale || !surface->width || !surface->height || surface->width!=surface->stride ||
        boost::icl::length(interval)==0 || boost::icl::first(interval)<surface->addr ||
        boost::icl::last_next(interval)>surface->end) return false;
    const auto start=boost::icl::first(interval), end=boost::icl::last_next(interval);
    const auto* first=VideoCore::Memory()->GetPhysicalPointer(start);
    const auto* last=VideoCore::Memory()->GetPhysicalPointer(end-1);
    if (!first || !last || reinterpret_cast<std::uintptr_t>(last)-reinterpret_cast<std::uintptr_t>(first)!=end-start-1 ||
        !VideoCore::Memory()->GetPhysicalPointer(surface->addr)) return false;
    const auto rect=surface->GetSubRect(surface->FromInterval(interval));
    if (!depth_export_scratch || depth_export_scratch->width!=surface->width ||
        depth_export_scratch->height!=surface->height) {
        SurfaceParams params;
        params.addr=0; params.width=params.stride=surface->width; params.height=surface->height;
        params.res_scale=1; params.is_tiled=false; params.pixel_format=PixelFormat::RGBA8; params.UpdateParams();
        auto staging=std::make_shared<CachedSurface>();
#if defined(__ANDROID__)
        staging->remap_trace_id = RemapLayoutTrace::NewID();
#endif
        static_cast<SurfaceParams&>(*staging)=params;
        staging->texture.Create();
        GLint previous_unpack=0; glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&previous_unpack);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
        AllocateSurfaceTexture(staging->texture.handle,GetFormatTuple(PixelFormat::RGBA8),params.width,params.height);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,previous_unpack);
        depth_export_scratch=std::move(staging);
    }
    // Encode depth and stencil at the raster resolution, then select one matching
    // sample for each guest pixel with the encoder's nearest color blit.
    const auto scaled_rect = surface->GetScaledSubRect(surface->FromInterval(interval));
    if (glGetError() != GL_NO_ERROR ||
        !format_reinterpreter->EncodeDepthChecked(surface->texture.handle, format, scaled_rect,
            depth_export_scratch->texture.handle, rect, surface->GetScaledWidth(),
            surface->GetScaledHeight()))
        return false;
    const auto previous=OpenGLState::GetCurState();
    GLint pack_buffer=0, pack_alignment=4, pack_row=0, pack_skip_rows=0, pack_skip_pixels=0;
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING,&pack_buffer);
    glGetIntegerv(GL_PACK_ALIGNMENT,&pack_alignment); glGetIntegerv(GL_PACK_ROW_LENGTH,&pack_row);
    glGetIntegerv(GL_PACK_SKIP_ROWS,&pack_skip_rows); glGetIntegerv(GL_PACK_SKIP_PIXELS,&pack_skip_pixels);
    OpenGLState::BindReadFramebuffer(g_read_framebuffer.handle);
    GLint read_buffer=0; glGetIntegerv(GL_READ_BUFFER,&read_buffer);
    SCOPE_EXIT({
        OpenGLState::BindReadFramebuffer(g_read_framebuffer.handle); glReadBuffer(read_buffer);
        previous.Apply();
        glBindBuffer(GL_PIXEL_PACK_BUFFER,pack_buffer);
        glPixelStorei(GL_PACK_ALIGNMENT,pack_alignment); glPixelStorei(GL_PACK_ROW_LENGTH,pack_row);
        glPixelStorei(GL_PACK_SKIP_ROWS,pack_skip_rows); glPixelStorei(GL_PACK_SKIP_PIXELS,pack_skip_pixels);
    });
    glBindBuffer(GL_PIXEL_PACK_BUFFER,0); glPixelStorei(GL_PACK_ALIGNMENT,1);
    glPixelStorei(GL_PACK_SKIP_ROWS,0); glPixelStorei(GL_PACK_SKIP_PIXELS,0);
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    // No depth/stencil ReadPixels: only a legal color RGBA/UNSIGNED_BYTE read.
    depth_export_scratch->DownloadGLTexture(rect);
    if (glGetError()!=GL_NO_ERROR) return false;
    surface->last_download_wait_seconds=depth_export_scratch->last_download_wait_seconds;
    surface->last_download_read_seconds=depth_export_scratch->last_download_read_seconds;
    surface->last_download_pack_seconds=0;
    const auto pack_started=trace_flushes ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
    const size_t bpp=CachedSurface::GetGLBytesPerPixel(format);
    surface->gl_buffer.resize(size_t(surface->stride)*surface->height*bpp);
    const auto& rgba=depth_export_scratch->gl_buffer;
    {
    Common::FrameTiming::Scope pack_timing(Common::FrameTiming::Phase::SurfacePack);
    for (u32 y=rect.bottom; y<rect.top; ++y) for (u32 x=rect.left; x<rect.right; ++x) {
        const size_t pixel=size_t(y)*surface->stride+x;
        const u8* source=rgba.data()+pixel*4;
        u8* target=surface->gl_buffer.data()+pixel*bpp;
        if (format==PixelFormat::D24S8) {
            target[0]=source[0]; target[1]=source[3]; target[2]=source[2]; target[3]=source[1];
        } else if (format==PixelFormat::D24) {
            // Match MortonCopy's canonical D24 staging: padding, low, mid, high.
            target[0]=0; target[1]=source[3]; target[2]=source[2]; target[3]=source[1];
        } else {
            target[0]=source[3]; target[1]=source[2];
        }
    }
    }
    if (trace_flushes) surface->last_download_pack_seconds=
        std::chrono::duration<double>(std::chrono::steady_clock::now()-pack_started).count();
    surface->FlushGLBuffer(start,end); // Exact owned bytes only, preserving CPU-written neighbors.
    return true;
}

void RasterizerCacheOpenGL::FlushRegion(PAddr addr, u32 size, const Surface& flush_surface) {
    if (size == 0 || dirty_regions.empty() || dirty_regions.rbegin()->first.upper() < addr) {
        return;
    }

    const SurfaceInterval flush_interval(addr, addr + size);
    SurfaceRegions flushed_intervals;

    for (auto& pair : RangeFromInterval(dirty_regions, flush_interval)) {
        // small sizes imply that this most likely comes from the cpu, flush the entire region
        // the point is to avoid thousands of small writes every frame if the cpu decides to
        // access that region, anything higher than 8 you're guaranteed it comes from a service
        const auto interval = size <= 8 ? pair.first : pair.first & flush_interval;
        auto& surface = pair.second;

        if (flush_surface != nullptr && surface != flush_surface)
            continue;

        Cara::TextureCopyTrace::DirtySurface(*surface, boost::icl::first(interval),
            boost::icl::last_next(interval) - boost::icl::first(interval));
        if (surface->type == SurfaceType::Fill) {
            surface->FlushGLBuffer(boost::icl::first(interval),boost::icl::last_next(interval));
        } else if (GLES && surface->pixel_format >= PixelFormat::D16) {
            const auto started=trace_flushes ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
            if (!ExportDepthForCPU(surface,interval))
                throw std::runtime_error("GPU depth export failed; dirty ownership retained and RAM is not coherent");
            if (trace_flushes) {
                const auto rect=surface->GetSubRect(surface->FromInterval(interval));
                RecordFlush(surface,size,rect.GetWidth(),rect.GetHeight(),
                    std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count());
            }
        } else {
            if (surface->type != SurfaceType::Fill) {
                SurfaceParams params = surface->FromInterval(interval);
                const auto rect = surface->GetSubRect(params);
                if (trace_flushes) {
                    const auto started = std::chrono::steady_clock::now();
                    surface->DownloadGLTexture(rect);
                    RecordFlush(surface, size, rect.GetWidth(), rect.GetHeight(),
                                std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count());
                } else {
                    surface->DownloadGLTexture(rect);
                }
            }
            surface->FlushGLBuffer(boost::icl::first(interval), boost::icl::last_next(interval));
        }
        flushed_intervals += interval;
    }
    // Reset dirty regions
    dirty_regions -= flushed_intervals;
}

void RasterizerCacheOpenGL::FlushAll() {
    const auto previous_reason = flush_reason;
    flush_reason = FlushReason::All;
    SCOPE_EXIT({ flush_reason = previous_reason; });
    FlushRegion(0, 0xFFFFFFFF);
}

void RasterizerCacheOpenGL::CleanUp(u32 deadline_frame) {
    const SurfaceInterval interval(0, 0xFFFFFFFF);
    std::vector<Surface> unused;
    for (const auto& pair : RangeFromInterval(surface_cache, interval)) {
        auto& surfaceSet = pair.second;
        for (const auto& surface : surfaceSet) {
            if (surface->last_used_frame < deadline_frame) {
                unused.push_back(surface);
            }
        }
    }
    static const bool selective = [] {
        const char* value = std::getenv("CARA_SELECTIVE_SURFACE_CLEANUP");
        return !value || std::strcmp(value, "1") == 0;
    }();
    if (selective) {
        // Interval-map segments may list the same surface more than once. Only
        // export bytes owned by each evicted producer; a stale clean alias must
        // not force unrelated live render targets back through guest RAM.
        SurfaceSet evicted(unused.begin(), unused.end());
        // Deferred framebuffer replacement can unregister an old producer while
        // dirty_regions still owns its untouched bytes. These orphan producers
        // no longer appear in surface_cache, but must be drained before their
        // final GPU allocation is released. Registered live owners stay resident.
        for (const auto& entry : dirty_regions)
            if (!entry.second->registered) evicted.insert(entry.second);
        const auto previous_reason = flush_reason;
        flush_reason = FlushReason::Cleanup;
        SCOPE_EXIT({ flush_reason = previous_reason; });
        for (const auto& surface : evicted) {
            FlushRegion(surface->addr, surface->size, surface);
            UnregisterSurface(surface);
        }
        return;
    }
    if (!unused.empty()) {
        FlushAll();
        for (const auto& surface : unused) {
            UnregisterSurface(surface);
        }
    }
}

u16 RasterizerCacheOpenGL::GetScaleFactor() const {
    return resolution_scale_factor;
}

void RasterizerCacheOpenGL::SetScaleFactor(u16 scale) {
    FlushAll();
    while (!surface_cache.empty())
        UnregisterSurface(*surface_cache.begin()->second.begin());
    texture_cube_cache.clear();
    resolution_scale_factor = scale;
}

void RasterizerCacheOpenGL::InvalidateRegion(PAddr addr, u32 size, const Surface& region_owner,
                                              SurfaceInvalidationOrigin origin,
                                              const SurfaceInvalidationContext* context) {
    if (size == 0 || surface_cache.empty() || surface_cache.rbegin()->first.upper() < addr) {
        return;
    }

#if defined(__ANDROID__)
    if (region_owner && RemapOriginProfile::Enabled()) {
        const bool draw = origin == SurfaceInvalidationOrigin::DrawColor ||
                          origin == SurfaceInvalidationOrigin::DrawDepth;
        region_owner->last_remap_owner = {origin,
            draw ? static_cast<int>(Pica::g_state.regs.vs.main_offset.Value()) : -1,
            addr, std::uint64_t(addr) + size};
    }
#endif
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    if (OwnerChainTrace::Enabled() && OwnerChainTrace::Owner(getpid(),gettid())) {
        if(auto* row=OwnerChainTrace::Begin(OwnerChainTrace::Kind::Invalidate,
                VideoCore::GetCurrentFrame(),getpid(),gettid())) {
            OwnerChainTrace::Add(*row,addr);OwnerChainTrace::Add(*row,size);
            OwnerChainTrace::Add(*row,unsigned(origin));
            OwnerChainTrace::AddSurface(*row,region_owner);
            // This is the existing publication path only; absent/pre-window
            // provenance and other early-return paths remain UNKNOWN.
        }
    }
#endif
    const SurfaceInterval invalid_interval(addr, addr + size);
    std::optional<ValidationCopyTrace::Provenance> invalidation_event;
    if (validation_copy_trace)
        invalidation_event = validation_copy_trace->BeginInvalidation(region_owner, addr, addr + size,
                                                                     origin, context);

    if (region_owner != nullptr) {
        ASSERT(region_owner->type != SurfaceType::Texture);
        ASSERT(addr >= region_owner->addr && addr + size <= region_owner->end);
        // Surfaces can't have a gap
        ASSERT(region_owner->width == region_owner->stride);
        region_owner->invalid_regions.erase(invalid_interval);
    }

    for (const auto& pair : RangeFromInterval(surface_cache, invalid_interval)) {
        for (const auto& cached_surface : pair.second) {
            if (cached_surface == region_owner)
                continue;

            // If cpu is invalidating this region we want to remove it
            // to (likely) mark the memory pages as uncached
            const bool retain_small_write = retain_small_cpu_writes && !Settings::values.skip_cpu_write &&
                                            cached_surface->pixel_format == PixelFormat::RGBA8;
            if (region_owner == nullptr && size <= 8 && !retain_small_write) {
                if (Settings::values.skip_cpu_write) {
                    continue;
                }
                {
                    const auto previous_reason = flush_reason;
                    flush_reason = FlushReason::SmallCPUWrite;
                    SCOPE_EXIT({ flush_reason = previous_reason; });
                    FlushRegion(cached_surface->addr, cached_surface->size, cached_surface);
                }
                remove_surfaces.emplace(cached_surface);
                if (Common::FrameTiming::counters.enabled)
                    ++Common::FrameTiming::counters.cpu_surface_invalidations;
                LOG_WARNING(Render_OpenGL, "invalidate region by cpu");
                continue;
            }

            // The retained path uses the same interval ownership as bulk CPU writes:
            // discard only overwritten GPU bytes and preserve every other dirty byte.
            const auto interval = cached_surface->GetInterval() & invalid_interval;
            cached_surface->invalid_regions.insert(interval);
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
            if(OwnerChainTrace::CostsEnabled() && OwnerChainTrace::Owner(getpid(),gettid()) && OwnerChainTrace::capture.current_request) {
                if(auto* row=OwnerChainTrace::Begin(OwnerChainTrace::Kind::AffectedSurface,
                        VideoCore::GetCurrentFrame(),getpid(),gettid())) {
                    OwnerChainTrace::Add(*row,OwnerChainTrace::capture.current_request);
                    OwnerChainTrace::Add(*row,unsigned(origin));
                    OwnerChainTrace::Add(*row,boost::icl::first(interval));
                    OwnerChainTrace::Add(*row,boost::icl::last_next(interval));
                    OwnerChainTrace::AddSurface(*row,cached_surface);
                }
            }
#endif
            if (validation_copy_trace)
                validation_copy_trace->Invalidated(cached_surface, boost::icl::first(interval),
                    boost::icl::last_next(interval), region_owner != nullptr, *invalidation_event);
            if (surface_upload_trace)
                surface_upload_trace->Invalidated(cached_surface, boost::icl::first(interval),
                    boost::icl::last_next(interval), region_owner != nullptr);
            cached_surface->InvalidateAllWatcher();

            // Remove only "empty" fill surfaces to avoid destroying and recreating OGL textures
            if (cached_surface->type == SurfaceType::Fill &&
                cached_surface->IsSurfaceFullyInvalid()) {
                remove_surfaces.emplace(cached_surface);
            }
        }
    }

    if (region_owner != nullptr)
        dirty_regions.set({invalid_interval, region_owner});
    else
        dirty_regions.erase(invalid_interval);

    for (const auto& remove_surface : remove_surfaces) {
        if (remove_surface == region_owner) {
            Surface expanded_surface = FindMatch<MatchFlags::SubRect | MatchFlags::Invalid>(
                surface_cache, *region_owner, ScaleMatch::Ignore);
            ASSERT(expanded_surface);

            if ((region_owner->invalid_regions - expanded_surface->invalid_regions).empty()) {
                DuplicateSurface(region_owner, expanded_surface);
            } else {
                continue;
            }
        }
        UnregisterSurface(remove_surface);
    }
    remove_surfaces.clear();
}

Surface RasterizerCacheOpenGL::CreateSurface(const SurfaceParams& params) {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    OwnerChainTrace::CostScope creation_cost([&] { return std::array<OwnerChainTrace::U,4>{11,VideoCore::GetCurrentFrame(),OwnerChainTrace::U(getpid()),OwnerChainTrace::U(gettid())}; }, [&] { return OwnerChainTrace::U(0); });
#endif
    Common::FrameTiming::TextureAcquisitionScope timing(
        Common::FrameTiming::TextureAcquisitionPhase::Allocation);
    Surface surface = std::make_shared<CachedSurface>();
#if defined(__ANDROID__)
    surface->remap_trace_id = RemapLayoutTrace::NewID();
#endif
    static_cast<SurfaceParams&>(*surface) = params;

    surface->texture.Create();
    surface->invalid_regions.insert(surface->GetInterval());
    AllocateSurfaceTexture(surface->texture.handle, GetFormatTuple(surface->pixel_format),
                           surface->GetScaledWidth(), surface->GetScaledHeight());
    if (surface_upload_trace) surface_upload_trace->Created(surface);
    if (validation_copy_trace) validation_copy_trace->Created(surface);

    return surface;
}

void RasterizerCacheOpenGL::RegisterSurface(const Surface& surface) {
    if (surface->registered) {
        return;
    }
    surface->registered = true;
    AdvanceTextureLookupGeneration();
    surface_cache.add({surface->GetInterval(), SurfaceSet{surface}});
    UpdatePagesCachedCount(surface->addr, surface->size, 1);
}

void RasterizerCacheOpenGL::UnregisterSurface(const Surface& surface) {
    if (!surface->registered) {
        return;
    }
    surface->registered = false;
    AdvanceTextureLookupGeneration();
    UpdatePagesCachedCount(surface->addr, surface->size, -1);
    surface_cache.subtract({surface->GetInterval(), SurfaceSet{surface}});
}

void RasterizerCacheOpenGL::UpdatePagesCachedCount(PAddr addr, u32 size, int delta) {
    const u32 num_pages =
        ((addr + size - 1) >> Memory::PAGE_BITS) - (addr >> Memory::PAGE_BITS) + 1;
    const u32 page_start = addr >> Memory::PAGE_BITS;
    const u32 page_end = page_start + num_pages;

    // Interval maps will erase segments if count reaches 0, so if delta is negative we have to
    // subtract after iterating
    const auto pages_interval = PageMap::interval_type::right_open(page_start, page_end);
    if (delta > 0)
        cached_pages.add({pages_interval, delta});

    for (const auto& pair : RangeFromInterval(cached_pages, pages_interval)) {
        const auto interval = pair.first & pages_interval;
        const int count = pair.second;

        const PAddr interval_start_addr = boost::icl::first(interval) << Memory::PAGE_BITS;
        const PAddr interval_end_addr = boost::icl::last_next(interval) << Memory::PAGE_BITS;
        const u32 interval_size = interval_end_addr - interval_start_addr;

        if (count == delta) {
            VideoCore::Memory()->RasterizerMarkRegionCached(interval_start_addr, interval_size,
                                                            true);
        } else if (count == -delta) {
            // The last registered view is leaving these pages. Orphan GPU
            // producers can still own newer bytes here; CPU fast pointers must
            // not become visible until every such byte is coherent in RAM.
            // Pages covered by another registered alias remain GPU-resident.
            FlushRegion(interval_start_addr, interval_size);
            VideoCore::Memory()->RasterizerMarkRegionCached(interval_start_addr, interval_size,
                                                            false);
        }
    }

    if (delta < 0)
        cached_pages.add({pages_interval, delta});
}

} // namespace OpenGL
