// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone CPU observer fixture. No GL/context/native game/device involved.
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <vector>
namespace Common::FrameTiming {
inline std::uint64_t fixture_wall_reads=0, fixture_cpu_reads=0;
inline std::chrono::steady_clock::time_point TestPhaseWallClock() {
    return std::chrono::steady_clock::time_point(std::chrono::microseconds(++fixture_wall_reads));
}
inline double TestPhaseCPUClock() { return double(++fixture_cpu_reads)*1e-7; }
}
#define CARA_FRAME_TIMING_TEST_CLOCKS 1
#include "common/frame_work_counts.h"
inline std::uint64_t fixture_category_clock_reads=0;
inline int FixtureCategoryClock(clockid_t, timespec* value) {
    ++fixture_category_clock_reads;value->tv_sec=0;
    value->tv_nsec=static_cast<long>(fixture_category_clock_reads*100);return 0;
}
#define clock_gettime FixtureCategoryClock
#include "common/cpu_category_timing.h"
#undef clock_gettime
namespace F=Common::FrameTiming;
using Values=std::map<std::string,std::uint64_t>;
Values values() {
    Values result;
    for (const auto& f:F::WorkCountFields) assert(result.emplace(f.name,f.read(F::counters)).second);
    return result;
}
void events(bool clocked) {
    F::counters={};F::counters.enabled=true;F::counters.clocked=clocked;
    constexpr std::array phases={F::Phase::SurfaceRemap,F::Phase::SurfacePack,F::Phase::UniformUpload,F::Phase::LUTUpload,F::Phase::StreamMap,F::Phase::StreamUnmap,F::Phase::StateApply,F::Phase::Shader,F::Phase::Readback,F::Phase::Present,F::Phase::GuestCPU,F::Phase::Draw,F::Phase::VertexPrepare,F::Phase::VertexUpload,F::Phase::VertexReuseCheck,F::Phase::VertexOrphanUpload,F::Phase::VertexStorageAllocate,F::Phase::VertexSubImageUpload,F::Phase::DrawSubmit,F::Phase::SurfaceDownload,F::Phase::SurfaceReadPixels,F::Phase::ShaderCompile,F::Phase::GPUWait,F::Phase::DrawFramebufferAcquire,F::Phase::DrawTextureAcquire,F::Phase::TextureFeedbackCopy,F::Phase::DrawShaderSetup,F::Phase::DrawDirtyInvalidate,F::Phase::ReinterpretCheck,F::Phase::LightingFogLUT,F::Phase::ProceduralLUT,F::Phase::LUTTextureSetup,F::Phase::LUTTextureTransfer,F::Phase::LUTTextureRestore,F::Phase::FramebufferAttachment};
    for (unsigned i=0;i<128;++i) {
        for (auto p:phases) {F::Scope scope(p);}
        for (unsigned p=0;p<unsigned(F::TextureAcquisitionPhase::Count);++p) {
            F::TextureAcquisitionContext context;
            F::TextureAcquisitionScope scope(static_cast<F::TextureAcquisitionPhase>(p));
        }
        for (auto bytes:std::array<std::array<std::uint64_t,2>,3>{{{256,0},{0,1024},{256,1024}}}) {
            auto started=clocked ? F::ReadPhaseWallClock() : std::chrono::steady_clock::time_point{};
            F::RecordLightingFogUpload(bytes[0],bytes[1],started,clocked);
        }
    }
    assert(F::counters.shader_compile_calls==128 && F::counters.shader_calls==128);
    assert(F::counters.lut_texture_uploads==128 && F::counters.stream_map_calls==128);
    assert(F::counters.stream_unmap_calls==128 && F::counters.surface_read_pixels_calls==128);
    assert(F::counters.draw_framebuffer_acquire_calls==128 && F::counters.draw_texture_acquire_calls==128);
    assert(F::counters.draw_shader_setup_calls==128 && F::counters.draw_dirty_invalidate_calls==128);
    assert(F::counters.render_reinterpret_check_calls==128);
    for (auto count:F::counters.lut_upload_kinds) assert(count==128);
    assert(F::counters.lighting_lut_bytes==65536 && F::counters.fog_lut_bytes==262144);
    for (auto entry:F::counters.texture_acquisition_samples) assert(entry.calls==128);
}
Values parse(const std::vector<std::string>& rows) {
    Values result;std::set<std::size_t> parts;
    constexpr auto expected=(F::WorkCountFields.size()+3)/4;
    assert(rows.size()==expected);
    for (const auto& row:rows) {
        assert(row.size()<768 && row.find("work_counts schema=1 pid=1 tid=2 end=721 clock_scope=phase clocked=false timings_measured=false timings_present=false ")==0);
        auto begin=row.find(" part=")+6;auto end=row.find(' ',begin);
        assert(parts.insert(std::stoull(row.substr(begin,end-begin))).second);
        auto at=row.find(" values=")+8;auto finish=row.find(" done=1",at);assert(finish!=std::string::npos);
        auto body=row.substr(at,finish-at);
        while(!body.empty()) {
            auto comma=body.find(',');auto pair=body.substr(0,comma);auto colon=pair.find(':');assert(colon!=std::string::npos);
            std::size_t used=0;auto value=std::stoull(pair.substr(colon+1),&used);assert(used==pair.size()-colon-1);
            assert(result.emplace(pair.substr(0,colon),value).second);
            if(comma==std::string::npos) break;body.erase(0,comma+1);
        }
    }
    for (std::size_t i=0;i<expected;++i) assert(parts.count(i)==1);
    assert(result.size()==F::WorkCountFields.size());return result;
}
int main() {
    setenv("CARA_PHASE_CPU_TIMING","1",1);setenv("CARA_TEXTURE_ACQUISITION_PROFILE","1",1);setenv("CARA_CPU_CATEGORY_TIMING","1",1);
    static_assert(F::WorkCountFields.size()==205);
    assert(!F::counters.enabled && F::counters.clocked);
    {F::Scope s(F::Phase::DrawSubmit);}
    assert(F::fixture_wall_reads==0 && F::fixture_cpu_reads==0);
    events(true);auto original=values();assert(F::fixture_wall_reads>0 && F::fixture_cpu_reads>0);
    auto normal_wall=F::fixture_wall_reads,normal_cpu=F::fixture_cpu_reads;
    {Common::CPUCategoryTiming::Scope root(Common::CPUCategoryTiming::Category::Others);
     Common::CPUCategoryTiming::Scope child(Common::CPUCategoryTiming::Category::GPUCommand);}
    assert(fixture_category_clock_reads>0);
    const auto category_reads=fixture_category_clock_reads;
    F::fixture_wall_reads=F::fixture_cpu_reads=0;
    events(false);assert(values()==original);
    {Common::CPUCategoryTiming::Scope root(Common::CPUCategoryTiming::Category::Others);
     Common::CPUCategoryTiming::Scope child(Common::CPUCategoryTiming::Category::GPUCommand);}
    assert(fixture_category_clock_reads==category_reads);
    // Explicit ROI clock access remains available; only category scopes stop.
    std::uint64_t roi_time=0;
    assert(Common::CPUCategoryTiming::ReadThreadCPUTime(nullptr,roi_time));
    assert(fixture_category_clock_reads==category_reads+1);
    assert(F::fixture_wall_reads==0 && F::fixture_cpu_reads==0);
    assert(F::counters.draw_submit_seconds==0 && F::counters.lut_upload_wall_seconds[0]==0);
    // Largest accepted decimal value, long field names, all chunks, exact schema.
    F::counters.vertex_index_upload_bytes=std::numeric_limits<std::uint64_t>::max()-1;
    std::vector<std::string> rows;
    assert(F::WriteWorkCounts(F::counters,1,2,721,[&](const char* row){rows.emplace_back(row);return true;}));
    assert(parse(rows)==values());assert(F::fixture_wall_reads==0 && F::fixture_cpu_reads==0);
    auto reject=[](const char*){return false;};
    assert(!F::WriteWorkCounts(F::counters,1,2,721,reject));
    assert(!F::WriteWorkCounts(F::counters,0,2,721,reject));
    assert(!F::WriteWorkCounts(F::counters,1,0,721,reject));
    assert(!F::WriteWorkCounts(F::counters,1,2,0,reject));
    assert(!F::WriteWorkCounts(F::counters,1,2,12001,reject));
    F::counters.vertex_index_upload_bytes=std::numeric_limits<std::uint64_t>::max();
    unsigned rejected_rows=0;
    assert(!F::WriteWorkCounts(F::counters,1,2,721,[&](const char*){++rejected_rows;return true;}));assert(rejected_rows==0);
    F::ResetWindowCounters(F::counters);assert(F::counters.enabled && !F::counters.clocked);
    for (const auto& f:F::WorkCountFields) assert(f.read(F::counters)==0);
    F::counters.clocked=true;assert(!F::WriteWorkCounts(F::counters,1,2,721,reject));
    F::ResetWindowCounters(F::counters);assert(F::counters.enabled && F::counters.clocked);
    F::counters.enabled=false;F::counters.clocked=false;
    {F::Scope s(F::Phase::LUTTextureTransfer);}
    assert(F::counters.lut_texture_uploads==0);
    std::cout<<"PASS counts-only observer fields=205 event_scopes="<<128*35<<" clocked_wall_reads="<<normal_wall<<" clocked_cpu_reads="<<normal_cpu<<" unclocked_wall_reads=0 unclocked_cpu_reads=0 exact_integer_work=1 bounded_transport=1 reset_policy=1\n";
}
