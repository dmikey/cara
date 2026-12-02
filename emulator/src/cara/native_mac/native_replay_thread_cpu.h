// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <mach/mach.h>
#include <mach/thread_info.h>
#include <pthread.h>
#include <unistd.h>
namespace Cara::NativeReplay {
// Diagnostic snapshots of this process only. THREAD_BASIC_INFO times are
// explicit seconds/microseconds, not Mach ticks. They never drive guest time.
class ThreadCPULog {
public:
    struct Thread {
        std::uint64_t id{},user_ns{},system_ns{};
        bool available{};
        std::string name;
    };
    struct Sample {
        std::uint32_t frame{};
        std::uint64_t owner_id{},owner_cpu_ns{},process_cpu_ns{};
        std::vector<Thread> threads;
    };
    explicit ThreadCPULog(bool enabled):enabled_(enabled) {if(enabled_)samples_.reserve(3);}
    static std::uint64_t Nanoseconds(time_value_t value) {
        if(value.seconds<0 || value.microseconds<0 || value.microseconds>=1000000)
            throw std::runtime_error("Invalid thread CPU time value");
        return std::uint64_t(value.seconds)*1000000000ULL+
               std::uint64_t(value.microseconds)*1000ULL;
    }
    void Observe(std::uint32_t frame,std::uint64_t owner_cpu_ns,std::uint64_t process_cpu_ns) {
        if(!enabled_ || (frame!=0 && frame!=2400 && frame!=2800))return;
        constexpr std::array<std::uint32_t,3> expected{0,2400,2800};
        if(samples_.size()>=3 || frame!=expected[samples_.size()])
            throw std::runtime_error("Thread CPU boundary mismatch");
        struct Ports {
            thread_act_array_t values=nullptr;mach_msg_type_number_t count=0;
            ~Ports() {
                if(!values)return;
                for(mach_msg_type_number_t i=0;i<count;++i)
                    mach_port_deallocate(mach_task_self(),values[i]);
                vm_deallocate(mach_task_self(),reinterpret_cast<vm_address_t>(values),
                              count*sizeof(thread_t));
            }
        } ports;
        if(task_threads(mach_task_self(),&ports.values,&ports.count)!=KERN_SUCCESS)
            throw std::runtime_error("Cannot enumerate own process threads");
        if(!ports.count || ports.count>128)
            throw std::runtime_error("Thread CPU snapshot exceeds bounded inventory");
        Sample sample;sample.frame=frame;sample.owner_cpu_ns=owner_cpu_ns;
        sample.process_cpu_ns=process_cpu_ns;
        if(pthread_threadid_np(nullptr,&sample.owner_id)!=0)
            throw std::runtime_error("Cannot identify replay owner thread");
        sample.threads.reserve(ports.count);
        for(mach_msg_type_number_t i=0;i<ports.count;++i) {
            Thread row;
            thread_identifier_info_data_t identity{};
            auto n=THREAD_IDENTIFIER_INFO_COUNT;
            auto status=thread_info(ports.values[i],THREAD_IDENTIFIER_INFO,
                                    reinterpret_cast<thread_info_t>(&identity),&n);
            if(status!=KERN_SUCCESS) {
                // A thread may exit during the non-atomic inventory. Preserve
                // that fact; it is unavailable, never zero measured CPU.
                row.name="unavailable_identity";sample.threads.push_back(row);continue;
            }
            if(n!=THREAD_IDENTIFIER_INFO_COUNT || !identity.thread_id)
                throw std::runtime_error("Invalid own thread identity");
            row.id=identity.thread_id;
            thread_basic_info_data_t basic{};n=THREAD_BASIC_INFO_COUNT;
            status=thread_info(ports.values[i],THREAD_BASIC_INFO,
                               reinterpret_cast<thread_info_t>(&basic),&n);
            if(status==KERN_SUCCESS) {
                if(n!=THREAD_BASIC_INFO_COUNT)throw std::runtime_error("Invalid thread CPU schema");
                row.user_ns=Nanoseconds(basic.user_time);row.system_ns=Nanoseconds(basic.system_time);
                row.available=true;
            }
            thread_extended_info_data_t extended{};n=THREAD_EXTENDED_INFO_COUNT;
            if(thread_info(ports.values[i],THREAD_EXTENDED_INFO,
                           reinterpret_cast<thread_info_t>(&extended),&n)==KERN_SUCCESS &&
               n==THREAD_EXTENDED_INFO_COUNT)
                row.name.assign(extended.pth_name,std::find(extended.pth_name,
                    extended.pth_name+MAXTHREADNAMESIZE,'\0'));
            if(row.name.empty())row.name="unnamed";
            for(char& c:row.name)
                if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'||c=='-'||c=='.'||c==' '))c='_';
            sample.threads.push_back(std::move(row));
        }
        samples_.push_back(std::move(sample));
    }
    const std::vector<Sample>& Samples() const {return samples_;}
    void Write(const std::string& directory) const {
        if(!enabled_)return;
        if(samples_.size()!=3)throw std::runtime_error("Incomplete own thread CPU window");
        std::ofstream out(directory+"native-replay-thread-cpu.csv");
        out<<"refresh,pid,owner_id,owner_cpu_ns,process_cpu_ns,thread_id,available,user_ns,system_ns,name\n";
        for(const auto& sample:samples_)for(const auto& thread:sample.threads)
            out<<sample.frame<<','<<getpid()<<','<<sample.owner_id<<','<<sample.owner_cpu_ns<<','
               <<sample.process_cpu_ns<<','<<thread.id<<','<<thread.available<<','<<thread.user_ns<<','
               <<thread.system_ns<<','<<thread.name<<'\n';
        out.close();if(!out)throw std::runtime_error("Cannot retain own thread CPU snapshots");
    }
private:
    bool enabled_;
    std::vector<Sample> samples_;
};
} // namespace Cara::NativeReplay
