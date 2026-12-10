// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
#include <cstdlib>
#include <string_view>
#include <time.h>
#include <mach/mach_time.h>
#include "common/logging/log.h"
#include "video_core/video_core.h"
namespace Cara {
// Diagnostic only. No wait, ownership, validation, queue or timing policy changes.
// Keep only >=25us owner spans at2703..2709, capped4096 per owner thread.
class LateMetalOwnerSpan {
    const char* tag;
    // Caller retains the command throughout this nested diagnostic scope.
    // No ARC retain/release overhead when tracing is disabled.
    __unsafe_unretained id<MTLCommandBuffer> command;
    std::uint64_t frame=0,begin=0;
    std::int64_t cpu=-1;
    unsigned before=0;
    static std::int64_t CPU() {
        timespec t{};
        return clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)==0 ?
            std::int64_t(t.tv_sec)*1000000000+t.tv_nsec : -1;
    }
    static double Seconds(std::uint64_t ticks) {
        static const double scale=[] {mach_timebase_info_data_t t{};
            return mach_timebase_info(&t)==KERN_SUCCESS && t.denom ?
                1e-9*double(t.numer)/t.denom : 0.;}();
        return ticks*scale;
    }
public:
    explicit LateMetalOwnerSpan(const char* tag_,id<MTLCommandBuffer> command_=nil)
        :tag(tag_),command(command_) {
        static const bool enabled=[] {const auto* v=std::getenv("CARA_METAL_LATE_OWNER_TRACE");
            return v && std::string_view(v)=="1";}();
        if(!enabled)return;
        frame=VideoCore::GetCurrentFrame();
        if(frame<2703 || frame>2709)return;
        before=command?unsigned(command.status):0;cpu=CPU();begin=mach_absolute_time();
    }
    ~LateMetalOwnerSpan() {
        if(!begin)return;
        const auto end=mach_absolute_time();const auto cpu_end=CPU();
        const auto ns=static_cast<std::uint64_t>((Seconds(end)-Seconds(begin))*1e9);
        if(ns<25000)return;
        static thread_local unsigned count=0;
        if(count==4096){++count;LOG_INFO(Render_OpenGL,"LATE_METAL_TRACE_CAP reached");return;}
        if(count>4096)return;++count;
        LOG_INFO(Render_OpenGL,"LATE_METAL tag={} frame={} command_id={} wall_ns={} cpu_ns={} before={} after={} start={} end={} gpu_start={} gpu_end={}",
            tag,frame,reinterpret_cast<std::uintptr_t>((__bridge void*)command),ns,cpu>=0&&cpu_end>=cpu?cpu_end-cpu:-1,before,
            command?unsigned(command.status):0,Seconds(begin),Seconds(end),
            command?command.GPUStartTime:0.,command?command.GPUEndTime:0.);
    }
};
}
