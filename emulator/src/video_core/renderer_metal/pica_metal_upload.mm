// SPDX-License-Identifier: GPL-2.0-or-later
#include "pica_metal_upload.h"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include "common/common_types.h"
#include "video_core/video_core.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>
#include <string_view>
#include <memory>
#include <functional>
#include <unordered_map>
#include <mach/mach_time.h>

namespace Cara {
namespace {
bool PackUploadRanges() {
    static const bool value=[] {const auto* v=std::getenv("CARA_METAL_PACK_UPLOAD_RANGES");return v && std::string_view(v)=="1";}();
    return value;
}
bool UploadArenaTraceEnabled() {
    static const bool value=[] {const auto* v=std::getenv("CARA_METAL_UPLOAD_ARENA_TRACE");return v && std::string_view(v)=="1";}();
    return value;
}
struct UploadArenaTrace {
    struct Wait {u32 refresh=0;u64 ns=0,used=0;double gpu_ms=0,after_gpu_ms=0;unsigned draws=0;};
    std::array<Wait,16> worst{};
    u64 submits=0,bytes=0,peak=0,waits=0,wait_ns=0,small=0,begin=0,appends=0;
    ~UploadArenaTrace() {
        if(!UploadArenaTraceEnabled())return;
        std::fprintf(stderr,"UPLOAD_ARENA_TRACE begins=%llu submits=%llu used_bytes=%llu peak=%llu small64k=%llu waits=%llu wait_ns=%llu appends=%llu\n",
            (unsigned long long)begin,(unsigned long long)submits,(unsigned long long)bytes,(unsigned long long)peak,
            (unsigned long long)small,(unsigned long long)waits,(unsigned long long)wait_ns,(unsigned long long)appends);
        for(const auto& x:worst)if(x.ns)std::fprintf(stderr,"UPLOAD_ARENA_WAIT refresh=%u ns=%llu used=%llu draws=%u gpu_ms=%.6f after_gpu_ms=%.6f\n",x.refresh,(unsigned long long)x.ns,(unsigned long long)x.used,x.draws,x.gpu_ms,x.after_gpu_ms);
    }
};
thread_local UploadArenaTrace upload_trace;
bool UploadTraceWindow() {const auto f=VideoCore::GetCurrentFrame();return f>2400 && f<=2800;}
}
// Usage metadata is strongly retained independently from cache nodes. A lease
// may outlive eviction/device-cache replacement: touching a detached stamp is
// harmless and never certifies data or dereferences a dead node.
struct VertexUseClock {
    struct Hint { std::size_t hash{}; u64 identity{}; };
    u64 time=0,cancel_epoch=0;bool ordinal_enabled=false;
    std::array<std::array<Hint,1024>,3> ordinal{};
    std::array<std::size_t,3> next{};
    std::optional<u32> frame;
    Hint* NextOrdinal(unsigned slot,u32 now,u64 epoch) {
        if(!ordinal_enabled)return nullptr;
        if(cancel_epoch!=epoch) {ordinal={};frame.reset();cancel_epoch=epoch;}
        if(frame!=now) {
            if(frame && now<*frame)ordinal={};
            frame=now;next={};
        }
        auto& n=next[slot];
        return n<ordinal[slot].size()?&ordinal[slot][n++]:nullptr;
    }
};
struct VertexUseStamp {
    std::shared_ptr<VertexUseClock> clock;
    u64 value;std::size_t hash;u64 identity;
    void Touch(unsigned slot,u32 frame,u64 epoch) {
        value=++clock->time;
        if(auto* hint=clock->NextOrdinal(slot,frame,epoch))*hint={hash,identity};
    }
};
struct CapturedVertexGpuUpload {
    id<MTLTexture> texture;
    id<MTLDevice> device;
    MTLPixelFormat format;
    NSUInteger width,height,source_pitch;
    std::shared_ptr<VertexUseStamp> usage;
};
namespace {

// Only candidate-order metadata is invalidated here. Immutable input textures
// remain independent snapshots and keep their existing resource lifetime.
thread_local std::uint64_t vertex_ordinal_cancel_epoch = 0;

bool UntrackedUploadSources() {
    static const bool enabled = [] {
        const auto* value = std::getenv("CARA_METAL_UNTRACKED_UPLOAD_SOURCES");
        return value && std::string_view(value) == "1";
    }();
    return enabled;
}

MTLResourceOptions UploadSourceOptions() {
    // Only CPU-written/GPU-read sources. Page completion still protects CPU
    // reuse; this does not change dependencies of any GPU-written resource.
    return MTLResourceStorageModeShared | (UntrackedUploadSources() ?
        MTLResourceHazardTrackingModeUntracked : MTLResourceHazardTrackingModeDefault);
}

bool PowerOfTwo(NSUInteger value) {
    return value && (value & (value - 1)) == 0;
}

std::optional<NSUInteger> Align(NSUInteger bytes, NSUInteger alignment) {
    if (!PowerOfTwo(alignment) || bytes > std::numeric_limits<NSUInteger>::max() - alignment + 1) {
        return std::nullopt;
    }
    return (bytes + alignment - 1) & ~(alignment - 1);
}

// Device capability queries are immutable for a retained Metal device. Keep
// separate answers for the three formats Copy2D admits, including zero or
// unusual answers: Align retains all existing validation/failure behavior.
NSUInteger LinearTextureAlignment(id<MTLDevice> device, MTLPixelFormat format) {
    static const bool reuse = [] {
        const auto* value = std::getenv("CARA_METAL_CACHE_LINEAR_TEXTURE_ALIGNMENT");
        return value && std::string_view(value) == "1";
    }();
    const auto query = [&] {
        NativeMetalCost::Count(NativeMetalCost::LinearTextureAlignmentQueries, 1);
        return [device minimumLinearTextureAlignmentForPixelFormat:format];
    };
    if (!reuse)
        return query();
    const unsigned slot = format == MTLPixelFormatR16Uint ? 0u :
        format == MTLPixelFormatRGBA32Uint ? 1u :
        format == MTLPixelFormatRGBA32Float ? 2u : 3u;
    if (slot == 3u)
        return query();
    struct Cache {
        id<MTLDevice> owner = nil;
        std::array<NSUInteger,3> values{};
        std::array<bool,3> valid{};
    };
    // Retaining owner prevents pointer recycling from impersonating a device.
    // A device change discards all answers, with no unbounded registry.
    static thread_local Cache cache;
    if (cache.owner != device)
        cache = Cache{device};
    if (cache.valid[slot]) {
        NativeMetalCost::Count(NativeMetalCost::LinearTextureAlignmentHits, 1);
        return cache.values[slot];
    }
    const auto alignment = query();
    cache.values[slot] = alignment;
    cache.valid[slot] = true;
    return alignment;
}

// Input textures are snapshots, independent of the command's arena page.
// Equality covers every consumed source byte before a texture can be reused.
id<MTLTexture> ImmutableVertexTexture(id<MTLDevice> device, std::span<const std::byte> source,
                                    MTLPixelFormat format, NSUInteger width, NSUInteger height,
                                    NSUInteger source_pitch, NSUInteger pitch,
                                    std::shared_ptr<VertexUseStamp>* capture_usage=nullptr) {
    struct Entry {
        id<MTLTexture> texture;
        std::vector<std::byte> data;
        MTLPixelFormat format;
        NSUInteger width, height, source_pitch, allocation;
        std::uint64_t use;
        std::size_t hash;
        std::uint64_t identity;
        std::shared_ptr<VertexUseStamp> lease_use;
        u64 RecentUse() const { return lease_use ? lease_use->value : use; }
    };
    struct Cache {

        id<MTLDevice> device;
        std::unordered_multimap<std::size_t, Entry> entries;
        // References survive unordered-map rehash. Erasing their entry must
        // clear the hints first; a device change replaces the whole cache.
        std::array<Entry*, 3> recent{};
        // Ordinal ordering and use clocks are retained value metadata,
        // independent from nodes; old leases cannot dereference evicted nodes.
        std::uint64_t next_identity = 0;
        NSUInteger used = 0;
        std::shared_ptr<VertexUseClock> clock=std::make_shared<VertexUseClock>();
    };
    constexpr NSUInteger budget = 24 * 1024 * 1024;
    const NSUInteger allocation = height * pitch;
    // Check each term before adding: a malformed oversized request must not
    // wrap below the cache budget and reach a Metal allocation.
    if (allocation > budget || source.size_bytes() > budget - allocation)
        return nil;
    const NSUInteger cost = allocation + source.size_bytes();
    thread_local std::unique_ptr<Cache> cache;
    if (!cache || cache->device != device) {
        cache = std::make_unique<Cache>();
        cache->device = device;
    }
    const auto remember_usage=[&](Entry& entry) {
        if(entry.lease_use) entry.lease_use->value=entry.use;
        if(capture_usage) {
            if(!entry.lease_use)
                entry.lease_use=std::make_shared<VertexUseStamp>(VertexUseStamp{cache->clock,entry.use,entry.hash,entry.identity});
            *capture_usage=entry.lease_use;
        }
    };
    static const bool reuse_recent = [] {
        const auto* option = std::getenv("CARA_METAL_VERTEX_TEXTURE_RECENT_LOOKUP");
        return option && std::string_view(option) == "1";
    }();
    static const bool reuse_ordinal = [] {
        const auto* option = std::getenv("CARA_METAL_VERTEX_TEXTURE_ORDINAL_LOOKUP");
        return option && std::string_view(option) == "1";
    }();
    const unsigned recent_slot = format == MTLPixelFormatR16Uint ? 0
                                  : format == MTLPixelFormatRGBA32Uint ? 1 : 2;
    cache->clock->ordinal_enabled=reuse_ordinal;
    auto* ordinal_hint=cache->clock->NextOrdinal(recent_slot,VideoCore::GetCurrentFrame(),vertex_ordinal_cancel_epoch);
    const auto matches_shape = [&](const Entry& entry) {
        return entry.format == format && entry.width == width && entry.height == height &&
               entry.source_pitch == source_pitch && entry.data.size() == source.size();
    };
    const auto matches_bytes = [&](const Entry& entry) {
        NativeMetalCost::Scope cost(NativeMetalCost::VertexCacheCompare);
        NativeMetalCost::Count(NativeMetalCost::VertexCacheCompareBytes, source.size_bytes());
        return std::memcmp(entry.data.data(), source.data(), source.size()) == 0;
    };
    const auto remember_ordinal = [&](const Entry& entry) {
        if (ordinal_hint)
            *ordinal_hint = {entry.hash, entry.identity};
    };
    Entry* ordinal_candidate = nullptr;
    if (ordinal_hint && ordinal_hint->identity) {
        // The saved hash only selects an existing bucket. A live node identity,
        // every shape field and the full original bytes still have to agree.
        const auto candidates = cache->entries.equal_range(ordinal_hint->hash);
        for (auto it = candidates.first; it != candidates.second; ++it) {
            auto& entry = it->second;
            if (entry.identity != ordinal_hint->identity)
                continue;
            ordinal_candidate = &entry;
            if (matches_shape(entry) && matches_bytes(entry)) {
                entry.use = ++cache->clock->time;
                remember_usage(entry);
                if (reuse_recent)
                    cache->recent[recent_slot] = &entry;
                NativeMetalCost::Count(NativeMetalCost::VertexUploadHits, 1);
                return entry.texture;
            }
            break;
        }
    }
    if (reuse_recent) {
        if (auto* candidate = cache->recent[recent_slot]) {
            NativeMetalCost::Count(NativeMetalCost::VertexCacheRecentProbes, 1);
            // This is only a candidate-order hint. Every consumed byte, even
            // source-row padding, must match before bypassing the hash lookup.
            if (candidate != ordinal_candidate && matches_shape(*candidate) && matches_bytes(*candidate)) {
                candidate->use = ++cache->clock->time;
                remember_usage(*candidate);
                remember_ordinal(*candidate);
                NativeMetalCost::Count(NativeMetalCost::VertexCacheRecentHits, 1);
                NativeMetalCost::Count(NativeMetalCost::VertexUploadHits, 1);
                return candidate->texture;
            }
        }
    }
    const auto hash = [&] {
        NativeMetalCost::Scope cost(NativeMetalCost::VertexCacheHash);
        NativeMetalCost::Count(NativeMetalCost::VertexCacheHashBytes, source.size_bytes());
        return std::hash<std::string_view>{}(
            {reinterpret_cast<const char*>(source.data()), source.size()});
    }();
    const auto candidates = cache->entries.equal_range(hash);
    for (auto it = candidates.first; it != candidates.second; ++it) {
        auto& entry = it->second;
        if (matches_shape(entry)) {
            if (!matches_bytes(entry))
                continue;
            entry.use = ++cache->clock->time;
            remember_usage(entry);
            remember_ordinal(entry);
            if (reuse_recent)
                cache->recent[recent_slot] = &entry;
            NativeMetalCost::Count(NativeMetalCost::VertexUploadHits, 1);
            return entry.texture;
        }
    }
    NativeMetalCost::Count(NativeMetalCost::VertexUploadMisses, 1);
    const auto buffer = [device newBufferWithLength:allocation options:UploadSourceOptions()];
    if (!buffer)
        return nil;
    const auto descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                    width:width height:height mipmapped:NO];
    descriptor.storageMode = MTLStorageModeShared;
    if (UntrackedUploadSources())
        descriptor.hazardTrackingMode = MTLHazardTrackingModeUntracked;
    descriptor.usage = MTLTextureUsageShaderRead;
    const auto texture = [buffer newTextureWithDescriptor:descriptor offset:0 bytesPerRow:pitch];
    if (!texture)
        return nil;
    auto* dest = static_cast<std::byte*>(buffer.contents);
    const NSUInteger bytes = format == MTLPixelFormatR16Uint ? width * 2 : width * 16;
    {
        NativeMetalCost::Scope copy_cost(NativeMetalCost::VertexCacheTransport);
        NativeMetalCost::Count(NativeMetalCost::VertexCacheTransportBytes, bytes * height);
        for (NSUInteger row = 0; row < height; ++row)
            std::memcpy(dest + row * pitch, source.data() + row * source_pitch, bytes);
    }

    constexpr std::size_t entry_limit = 384;
    while (cache->entries.size() >= entry_limit || cost > budget - cache->used) {
        const auto victim = std::min_element(cache->entries.begin(), cache->entries.end(),
            [](const auto& a, const auto& b) { return a.second.RecentUse() < b.second.RecentUse(); });
        NativeMetalCost::Count(NativeMetalCost::VertexCacheEvictions, 1);
        NativeMetalCost::Count(NativeMetalCost::VertexCacheEvictedBytes, victim->second.allocation);
        cache->used -= victim->second.allocation;
        for (auto*& hint : cache->recent)
            if (hint == &victim->second)
                hint = nullptr;
        cache->entries.erase(victim);
    }
    if (cache->next_identity == std::numeric_limits<std::uint64_t>::max()) {
        // Invalidate all hints before recycling IDs; existing entries cannot
        // accidentally acquire the identity of a future insertion.
        cache->clock->ordinal = {};
        std::uint64_t identity = 0;
        for (auto& [key, entry] : cache->entries) {
            entry.identity = ++identity;
            if(entry.lease_use)entry.lease_use->identity=entry.identity;
        }
        cache->next_identity = identity;
    }
    const auto inserted = cache->entries.emplace(hash, Entry{texture, {source.begin(), source.end()}, format,
        width, height, source_pitch, cost, ++cache->clock->time, hash, ++cache->next_identity, {}});
    remember_usage(inserted->second);
    remember_ordinal(inserted->second);
    if (reuse_recent)
        cache->recent[recent_slot] = &inserted->second;
    cache->used += cost;
    if(single_pass_vertex_witness.enabled) {
        ++single_pass_vertex_witness.texture_uploads;
        single_pass_vertex_witness.upload_bytes+=source.size_bytes();
    }
    return texture;
}

} // namespace

PicaMetalUploadArena::PicaMetalUploadArena(id<MTLDevice> device_, NSUInteger page_bytes_)
    : device(device_), page_bytes(page_bytes_) {}

bool PicaMetalUploadArena::Begin(id<MTLCommandBuffer> command) {
    if (!device || !command || command.device != device || active || range_command || failed || !page_bytes ||
        page_bytes > device.maxBufferLength ||
        command.status != MTLCommandBufferStatusNotEnqueued) {
        return false;
    }
    if(UploadArenaTraceEnabled() && UploadTraceWindow())++upload_trace.begin;
    if(PackUploadRanges()) {
        for(auto& page:pages)if(!PollRangeReaders(page))return false;
        range_command=command;
        return true;
    }
    // The control uses the original three pages. The private native Metal
    // arm can use all eight while retaining the same completion checks.
    static const bool wide = [] {
        const auto* env = std::getenv("CARA_METAL_EIGHT_UPLOAD_PAGES");
        return env && std::string_view(env) == "1";
    }();
    const auto page_count = wide ? pages.size() : std::size_t{3};
    for (std::size_t offset = 0; offset < page_count; ++offset) {
        const std::size_t index = (next_page + offset) % page_count;
        auto& page = pages[index];
        if (page.command) {
            const auto status = page.command.status;
            if (status == MTLCommandBufferStatusError) {
                failed = true;
                return false;
            }
            if (status != MTLCommandBufferStatusCompleted) {
                continue;
            }
        }
        if (!page.buffer) {
            page.buffer = [device newBufferWithLength:page_bytes options:UploadSourceOptions()];
            if (!page.buffer) {
                return false;
            }
        }
        page.command = command;
        page.next = 0;
        active = &page;
        next_page = (index + 1) % page_count;
        return true;
    }
    // All pages are in flight. Keep the batch intact and wait for the
    // next reusable page, whose producer was submitted before this batch.
    auto& oldest = pages[next_page];
    if (!oldest.command || oldest.command.status < MTLCommandBufferStatusCommitted)
        return false;
    {
        using Clock = std::chrono::steady_clock;
        NativeMetalCost::Scope cost(NativeMetalCost::ArenaWait);
        const auto start = Clock::now();
        [oldest.command waitUntilCompleted];
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
        wait_ns += elapsed;
        if(UploadArenaTraceEnabled() && UploadTraceWindow()) {
            auto& trace=upload_trace;++trace.waits;trace.wait_ns+=elapsed;
            auto slot=std::min_element(trace.worst.begin(),trace.worst.end(),[](const auto& a,const auto& b){return a.ns<b.ns;});
            if(u64(elapsed)>slot->ns) {
                mach_timebase_info_data_t base{};mach_timebase_info(&base);
                const double now=double(mach_absolute_time())*double(base.numer)/double(base.denom)*1e-9;
                const double first=oldest.command.GPUStartTime,last=oldest.command.GPUEndTime;
                *slot={VideoCore::GetCurrentFrame(),u64(elapsed),oldest.next,
                    first>0 && last>=first?(last-first)*1000:-1,
                    last>0 && last<=now?(now-last)*1000:-1,
                    oldest.command.label?static_cast<unsigned>([oldest.command.label intValue]):0U};
            }
        }
    }
    if (oldest.command.status != MTLCommandBufferStatusCompleted || oldest.command.error) {
        failed = true;
        return false;
    }
    return Begin(command);
}

// CPU writes append to disjoint ranges only. A page is reset only after ALL
// retained readers complete successfully; the source bytes are never rewritten
// while any command can read them. Eight original buffers, bounded reader slots.
bool PicaMetalUploadArena::PollRangeReaders(Page& page) {
    std::size_t keep=0;
    for(std::size_t i=0;i<page.reader_count;++i) {
        const auto reader=page.readers[i];const auto status=reader.status;
        if(!reader || status<MTLCommandBufferStatusCommitted || status==MTLCommandBufferStatusError ||
            (status==MTLCommandBufferStatusCompleted && reader.error)) {failed=true;return false;}
        if(status!=MTLCommandBufferStatusCompleted)page.readers[keep++]=reader;
    }
    for(auto i=keep;i<page.reader_count;++i)page.readers[i]=nil;
    page.reader_count=keep;
    const auto index=std::size_t(&page-pages.data());
    if(!keep && !range_starts[index]) {page.next=0;page.command=nil;}
    return true;
}
std::optional<PicaMetalUploadArena::Range> PicaMetalUploadArena::ReservePacked(
    NSUInteger bytes,NSUInteger alignment) {
    if(!range_command || failed || !bytes || bytes>page_bytes || !PowerOfTwo(alignment))return std::nullopt;
    static const std::size_t page_count=[] {const auto* v=std::getenv("CARA_METAL_EIGHT_UPLOAD_PAGES");return v && std::string_view(v)=="1"?std::size_t{8}:std::size_t{3};}();
    const auto reserve=[&](std::size_t index)->std::optional<Range> {
        auto& page=pages[index];
        if(page.reader_count==page.readers.size())return std::nullopt;
        // Separate commands start on disjoint4KiB boundaries; never share
        // a partial upload cache line with a still-reading command.
        const auto begin=range_starts[index]?std::optional<NSUInteger>(page.next):Align(page.next,4096);
        const auto offset=begin?Align(*begin,alignment):std::nullopt;
        if(!offset || *offset>page_bytes || bytes>page_bytes-*offset)return std::nullopt;
        if(!page.buffer) {
            page.buffer=[device newBufferWithLength:page_bytes options:UploadSourceOptions()];
            if(!page.buffer)return std::nullopt;
        }
        if(!range_starts[index]) {
            if(page.reader_count && UploadArenaTraceEnabled() && UploadTraceWindow())++upload_trace.appends;
            range_starts[index]=page.next;
        }
        page.next=*offset+bytes;active=&page;next_page=index;
        return Range{page.buffer,*offset,bytes};
    };
    if(active)if(auto result=reserve(std::size_t(active-pages.data())))return result;
    for(std::size_t j=0;j<page_count;++j) {
        const auto i=(next_page+j)%page_count;
        if(!PollRangeReaders(pages[i]))return std::nullopt;
        if(auto result=reserve(i))return result;
    }
    // Do not wait for our own uncommitted ranges. If every byte belongs to
    // this command, it exceeded the original bounded arena capacity.
    Page* earliest=nullptr;
    for(std::size_t i=0;i<page_count;++i)if(!range_starts[i] && pages[i].reader_count &&
        (!earliest || pages[i].serial<earliest->serial))earliest=&pages[i];
    if(!earliest)return std::nullopt;
    const auto last=earliest->readers[earliest->reader_count-1];
    if(!last || last.status<MTLCommandBufferStatusCommitted) {failed=true;return std::nullopt;}
    {
        NativeMetalCost::Scope cost(NativeMetalCost::ArenaWait);
        const auto start=std::chrono::steady_clock::now();[last waitUntilCompleted];
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        wait_ns+=elapsed;
        if(UploadArenaTraceEnabled() && UploadTraceWindow()) {++upload_trace.waits;upload_trace.wait_ns+=elapsed;}
    }
    if(!PollRangeReaders(*earliest) || earliest->reader_count)return std::nullopt;
    return reserve(std::size_t(earliest-pages.data()));
}

std::optional<PicaMetalUploadArena::Range> PicaMetalUploadArena::Reserve(NSUInteger bytes,
                                                                        NSUInteger alignment) {
    if(PackUploadRanges())return ReservePacked(bytes,alignment);
    if (!active || !bytes) {
        return std::nullopt;
    }
    const auto offset = Align(active->next, alignment);
    if (!offset || *offset > page_bytes || bytes > page_bytes - *offset) {
        return std::nullopt;
    }
    active->next = *offset + bytes;
    return Range{active->buffer, *offset, bytes};
}

std::optional<PicaMetalUploadArena::Range> PicaMetalUploadArena::Copy(
    std::span<const std::byte> source, NSUInteger alignment) {
    const auto range = Reserve(source.size_bytes(), alignment);
    if (range) {
        std::memcpy(static_cast<std::byte*>(range->buffer.contents) + range->offset, source.data(),
                    source.size_bytes());
    }
    return range;
}

id<MTLTexture> PicaMetalUploadArena::Copy2D(std::span<const std::byte> source, MTLPixelFormat format,
                                           NSUInteger width, NSUInteger height,
                                           NSUInteger source_row_bytes,
                                           const CapturedVertexInput* captured) {
    if(captured && (captured->Bytes().data()!=source.data() || captured->Bytes().size()!=source.size()))
        return nil;
    if ((!active && !range_command) || !width || !height) {
        return nil;
    }
    const NSUInteger texel_bytes = (format == MTLPixelFormatRGBA32Uint ||
                                    format == MTLPixelFormatRGBA32Float) ? 16 :
                                   format == MTLPixelFormatR16Uint ? 2 : 0;
    if (!texel_bytes || width > std::numeric_limits<NSUInteger>::max() / texel_bytes ||
        source_row_bytes < width * texel_bytes ||
        height > std::numeric_limits<NSUInteger>::max() / source_row_bytes ||
        source.size_bytes() != height * source_row_bytes) {
        return nil;
    }
    const NSUInteger alignment = LinearTextureAlignment(device, format);
    const auto row_bytes = Align(width * texel_bytes, alignment);
    if (!row_bytes || height > std::numeric_limits<NSUInteger>::max() / *row_bytes) {
        return nil;
    }
    if (NativeMetalCost::ReuseDrawInputs() && (range_command ? range_command : active->command).retainedReferences) {
        if(captured && captured->image->uploaded) {
            const auto& lease=*captured->image->uploaded;
            if(lease.device==device && lease.format==format && lease.width==width &&
                lease.height==height && lease.source_pitch==source_row_bytes) {
                const unsigned slot=format==MTLPixelFormatR16Uint?0:
                    format==MTLPixelFormatRGBA32Uint?1:2;
                lease.usage->Touch(slot,VideoCore::GetCurrentFrame(),vertex_ordinal_cancel_epoch);
                if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.gpu_hits;
                return lease.texture;
            }
        }

        std::shared_ptr<VertexUseStamp> usage;
        if (const auto resident = ImmutableVertexTexture(device, source, format, width, height,
                                                        source_row_bytes, *row_bytes, captured ? &usage : nullptr)) {
            // This branch alone proves independent immutable backing. Arena
            // fallbacks below can rotate, so MUST NOT become capture leases.
            if(captured && usage && *row_bytes==source_row_bytes &&
                resident.device==device && resident.pixelFormat==format &&
                resident.width==width && resident.height==height && resident.buffer &&
                resident.buffer.length==source.size_bytes() && resident.bufferOffset==0 &&
                resident.buffer.storageMode==MTLStorageModeShared &&
                resident.hazardTrackingMode==MTLHazardTrackingModeTracked &&
                resident.buffer.hazardTrackingMode==MTLHazardTrackingModeTracked &&
                resident.usage==MTLTextureUsageShaderRead && !resident.buffer.heap) {
                captured->image->uploaded=std::make_shared<CapturedVertexGpuUpload>(
                    CapturedVertexGpuUpload{resident,device,format,width,height,source_row_bytes,std::move(usage)});
                static const bool shared_shadow=[] {
                    const auto* v=std::getenv("CARA_METAL_CAPTURE_SHARED_SHADOW");
                    return v && std::string_view(v)=="1";
                }();
                // All source bytes were just checked/copied by the independent
                // immutable cache. Strong texture ownership retains its Shared
                // read-only buffer after cache eviction and command completion.
                // Keep the CPU output shadow too; no borrowed guest RAM survives.
                if(shared_shadow && resident.buffer.contents)
                    captured->image->comparison_bytes={
                        static_cast<const u8*>(resident.buffer.contents),source.size_bytes()};
                if(single_pass_vertex_witness.enabled) ++single_pass_vertex_witness.gpu_binds;
            }
            return resident;
        }
    }
    auto* previous_page=active;
    const auto previous = active ? active->next : 0;
    const auto range = Reserve(height * *row_bytes, alignment);
    if (!range) {
        return nil;
    }
    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor
        texture2DDescriptorWithPixelFormat:format width:width height:height mipmapped:NO];
    descriptor.storageMode = MTLStorageModeShared;
    if (UntrackedUploadSources())
        descriptor.hazardTrackingMode = MTLHazardTrackingModeUntracked;
    descriptor.usage = MTLTextureUsageShaderRead;
    id<MTLTexture> view = [range->buffer newTextureWithDescriptor:descriptor
                                                        offset:range->offset bytesPerRow:*row_bytes];
    if (!view) {
        active->next = previous_page==active ? previous : range->offset;
        return nil;
    }
    const auto meaningful = width * texel_bytes;
    auto* destination = static_cast<std::byte*>(range->buffer.contents) + range->offset;
    {
        NativeMetalCost::Scope copy_cost(NativeMetalCost::VertexArenaTransport);
        NativeMetalCost::Count(NativeMetalCost::VertexArenaTransportBytes, meaningful * height);
        for (NSUInteger row = 0; row < height; ++row) {
            std::memcpy(destination + row * *row_bytes, source.data() + row * source_row_bytes,
                        meaningful);
        }
    }
    if(single_pass_vertex_witness.enabled) {
        ++single_pass_vertex_witness.texture_uploads;
        single_pass_vertex_witness.upload_bytes+=meaningful*height;
    }
    return view;
}

bool PicaMetalUploadArena::Submit() {
    if(PackUploadRanges()) {
        if(!range_command || range_command.status!=MTLCommandBufferStatusNotEnqueued || failed)return false;
        for(std::size_t i=0;i<pages.size();++i)
            if(range_starts[i] && pages[i].reader_count==pages[i].readers.size()) {failed=true;return false;}
        u64 used=0;
        for(std::size_t i=0;i<pages.size();++i)if(range_starts[i]) {
            auto& page=pages[i];used+=page.next-*range_starts[i];
            page.readers[page.reader_count++]=range_command;page.command=range_command;page.serial=++range_serial;
        }
        if(UploadArenaTraceEnabled() && UploadTraceWindow()) {
            ++upload_trace.submits;upload_trace.bytes+=used;
            upload_trace.peak=std::max(upload_trace.peak,used);upload_trace.small+=used<=65536;
        }
        [range_command commit];range_command=nil;range_starts={};active=nullptr;return true;
    }
    if (!active || active->command.status != MTLCommandBufferStatusNotEnqueued) {
        return false;
    }
    if(UploadArenaTraceEnabled() && UploadTraceWindow()) {
        ++upload_trace.submits;upload_trace.bytes+=active->next;
        upload_trace.peak=std::max<u64>(upload_trace.peak,active->next);
        upload_trace.small+=active->next<=65536;
    }
    [active->command commit];
    active = nullptr;
    return true;
}

void PicaMetalUploadArena::Cancel() {
    ++vertex_ordinal_cancel_epoch;
    if(PackUploadRanges()) {
        if(!range_command)return;
        if(range_command.status!=MTLCommandBufferStatusNotEnqueued)failed=true;
        else for(std::size_t i=0;i<pages.size();++i)if(range_starts[i])pages[i].next=*range_starts[i];
        range_command=nil;range_starts={};active=nullptr;return;
    }
    if (!active) {
        return;
    }
    // An externally committed command still owns its page. Treat that contract violation as a fault.
    if (active->command.status == MTLCommandBufferStatusNotEnqueued) {
        active->command = nil;
        active->next = 0;
    } else {
        failed = true;
    }
    active = nullptr;
}

} // namespace Cara
