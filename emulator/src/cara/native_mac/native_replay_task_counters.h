// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstdlib>
#include <string_view>
#include <os/signpost.h>
#include <cstdint>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <libproc.h>
#include <sys/resource.h>
#include <unistd.h>
#include <mach/mach_time.h>
namespace Cara::NativeReplay {
// Private observation only: SDK task-wide counters, never guest ticks. Raw CPU
// times are Mach ticks. The offline reader must use this process's timebase.
class TaskCounterLog {
    struct Sample {
        std::uint32_t frame;
        std::uint64_t owner_ns,process_ns;
        std::array<std::uint64_t,10> values;
    };
public:
    explicit TaskCounterLog(bool enabled):enabled_(enabled) {
        if(!enabled_)return;
        static_assert(sizeof(rusage_info_v6)==464);
        static_assert(offsetof(rusage_info_v6,ri_user_time)==16);
        if(mach_timebase_info(&timebase_)!=KERN_SUCCESS || !timebase_.numer || !timebase_.denom)
            throw std::runtime_error("Private task counter timebase unavailable");
        samples_.reserve(3);
    }
    void Observe(std::uint32_t frame,std::uint64_t owner_ns,std::uint64_t process_ns) {
        if(!enabled_ || (frame!=0 && frame!=2400 && frame!=2800))return;
        constexpr std::array<std::uint32_t,3> expected{0,2400,2800};
        if(samples_.size()>=expected.size() || frame!=expected[samples_.size()])
            throw std::runtime_error("Private task counter boundary mismatch");
        rusage_info_v6 value{};
        if(proc_pid_rusage(getpid(),RUSAGE_INFO_V6,reinterpret_cast<rusage_info_t*>(&value)))
            throw std::runtime_error("Private task v6 counters unavailable");
        static const bool signposts=[] {
            const char* flag=std::getenv("CARA_NATIVE_REPLAY_BOUNDARY_SIGNPOSTS");
            return flag && std::string_view(flag)=="1";
        }();
        if(signposts) {
            static os_log_t log=os_log_create("com.dmikey.cara.performance","PointsOfInterest");
            os_signpost_event_emit(log,OS_SIGNPOST_ID_EXCLUSIVE,"CaraReplayBoundary",
                                  "refresh=%{public}u",frame);
        }
        samples_.push_back({frame,owner_ns,process_ns,{value.ri_user_time,value.ri_system_time,
            value.ri_user_ptime,value.ri_system_ptime,value.ri_instructions,value.ri_cycles,
            value.ri_pinstructions,value.ri_pcycles,value.ri_pkg_idle_wkups,value.ri_interrupt_wkups}});
    }
    void Write(const std::string& directory) const {
        if(!enabled_)return;
        if(samples_.size()!=3)throw std::runtime_error("Incomplete private task counter window");
        std::ofstream out(directory+"native-replay-task-counters.csv");
        out<<"refresh,pid,flavor,timebase_numer,timebase_denom,owner_cpu_ns,process_cpu_ns,"
             "user_ticks,system_ticks,user_p_ticks,system_p_ticks,instructions,cycles,p_instructions,p_cycles,package_idle_wakeups,interrupt_wakeups\n";
        for(const auto& sample:samples_) {
            out<<sample.frame<<','<<getpid()<<",6,"<<timebase_.numer<<','<<timebase_.denom<<','
               <<sample.owner_ns<<','<<sample.process_ns;
            for(const auto value:sample.values)out<<','<<value;
            out<<'\n';
        }
        out.close();if(!out)throw std::runtime_error("Could not retain private task counters");
    }
private:
    const bool enabled_;
    mach_timebase_info_data_t timebase_{};
    std::vector<Sample> samples_;
};
} // namespace Cara::NativeReplay
