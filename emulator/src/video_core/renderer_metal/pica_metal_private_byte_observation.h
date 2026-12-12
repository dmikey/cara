// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <ostream>
#include <string_view>
#include <time.h>
#if defined(__APPLE__)
#include <pthread.h>
#endif

namespace Cara::PrivateByteObservation {
// Diagnostic host clocks only. Never used by guest scheduling or GPU policy.
inline bool Enabled() {
#if !defined(__APPLE__)
    return false;
#else
    static const bool value = [] {
        const auto* text = std::getenv("CARA_METAL_PRIVATE_BYTE_OBSERVER");
        return text && std::string_view(text) == "1";
    }();
    return value;
#endif
}
enum Metric : std::size_t {
    EligibleOutputs, EligibleBytes, PrivateAllocations, PrivateAllocatedBytes,
    AllocationFailures, ExportCallbacks, ValidationCalls, SharedValidationCalls, PrivateValidationCalls, ValidationPassed, ValidationFailed,
    ValidationWallNs, ValidationCpuNs, ReadbackRequests, RequestedBytes, AlignedBytes,
    CommitAttempts, Commits, Completed, CommandCheckFailures, UnclosedCommands,
    WaitBegins, WaitEnds, WaitWallNs, WaitCpuNs, ExportSucceeded, ExportFailed,
    TransactionWallNs, TransactionCpuNs, ClockReads, ClockFailures, CallerMismatches,
    CounterOverflow, ObserverErrors, MetricCount
};
inline constexpr std::array<std::string_view, MetricCount> Names{
    "eligible_outputs","eligible_bytes","private_allocations","private_allocated_bytes",
    "allocation_failures","export_callbacks","raw_validation_calls","shared_validation_calls","private_validation_calls","validation_passed","validation_failed",
    "validation_wall_ns","validation_cpu_ns","readback_requests","requested_bytes","aligned_bytes",
    "commit_attempts","commits","completed","command_check_failures","unclosed_commands",
    "wait_begins","wait_ends","wait_wall_ns","wait_cpu_ns","export_succeeded","export_failed",
    "transaction_wall_ns","transaction_cpu_ns","clock_reads","clock_failures","caller_mismatches",
    "counter_overflow","observer_errors"
};
inline std::array<std::atomic<std::uint64_t>, MetricCount> Totals{};
inline std::atomic<std::uint64_t> OwnerThread{0};
inline void Add(Metric metric, std::uint64_t value=1) {
    if (!Enabled()) return;
    auto old=Totals[metric].load(std::memory_order_relaxed);
    for (;;) {
        if (value>std::numeric_limits<std::uint64_t>::max()-old) {
            Totals[CounterOverflow].store(1,std::memory_order_relaxed);
            return;
        }
        if (Totals[metric].compare_exchange_weak(old,old+value,std::memory_order_relaxed)) return;
    }
}
inline void CheckCaller() {
    if (!Enabled()) return;
#if defined(__APPLE__)
    std::uint64_t tid=0;
    if (pthread_threadid_np(nullptr,&tid)!=0 || !tid) {Add(ObserverErrors);return;}
    auto expected=std::uint64_t{0};
    if (!OwnerThread.compare_exchange_strong(expected,tid,std::memory_order_relaxed) && expected!=tid)
        Add(CallerMismatches);
#else
    Add(ObserverErrors);
#endif
}
struct Stamp {std::uint64_t wall=0,cpu=0;bool valid=false;};
inline Stamp Now() {
    if(!Enabled())return {};
#if defined(__APPLE__)
    Add(ClockReads);
    timespec wall{},cpu{};
    if (clock_gettime(CLOCK_MONOTONIC_RAW,&wall) ||
        clock_gettime(CLOCK_THREAD_CPUTIME_ID,&cpu) || wall.tv_sec<0 || cpu.tv_sec<0 ||
        wall.tv_nsec<0 || cpu.tv_nsec<0 || wall.tv_nsec>=1000000000 || cpu.tv_nsec>=1000000000 ||
        static_cast<std::uint64_t>(wall.tv_sec)>(std::numeric_limits<std::uint64_t>::max()-std::uint64_t(wall.tv_nsec))/1000000000 ||
        static_cast<std::uint64_t>(cpu.tv_sec)>(std::numeric_limits<std::uint64_t>::max()-std::uint64_t(cpu.tv_nsec))/1000000000) {
        Add(ClockFailures);return {};
    }
    return {std::uint64_t(wall.tv_sec)*1000000000+std::uint64_t(wall.tv_nsec),
            std::uint64_t(cpu.tv_sec)*1000000000+std::uint64_t(cpu.tv_nsec),true};
#else
    return {};
#endif
}
inline void Elapsed(Stamp from, Stamp to, Metric wall, Metric cpu) {
    if (!from.valid || !to.valid || to.wall<from.wall || to.cpu<from.cpu) {Add(ClockFailures);return;}
    Add(wall,to.wall-from.wall);Add(cpu,to.cpu-from.cpu);
}
inline void Eligible(std::uint64_t bytes) {if(Enabled()){CheckCaller();Add(EligibleOutputs);Add(EligibleBytes,bytes);}}
inline void Allocated(std::uint64_t bytes) {if(Enabled()){CheckCaller();Add(PrivateAllocations);Add(PrivateAllocatedBytes,bytes);}}
// Measures ONLY original Covers/size/producer/predecessor admission. End it
// before the exporter; these intervals are separate from readback time.
class Validation {
    bool active=false,finished=false;Stamp begin{};
public:
    explicit Validation(bool observe_raw,bool private_backing) :active(observe_raw && Enabled()) {
        if(active){CheckCaller();Add(ValidationCalls);Add(private_backing?PrivateValidationCalls:SharedValidationCalls);begin=Now();}
    }
    void Passed() {Finish(true);}
    void Finish(bool passed) {
        if(!active || finished)return;
        const auto end=Now();Elapsed(begin,end,ValidationWallNs,ValidationCpuNs);
        Add(passed?ValidationPassed:ValidationFailed);finished=true;
    }
    ~Validation(){Finish(false);}
};
// The exact callback scope. It observes but never waits, signals, reserves,
// retires, changes ownership or repairs an error. GPU commands remain owned
// by the original exporter. Results come from its existing original checks;
// this observer never queries Metal properties or adds GPU work.
class Transaction {
    bool active=Enabled(),success=false,committed=false,waiting=false,result=false;
    Stamp begin{},wait_begin{};
public:
    Transaction(){if(active){CheckCaller();Add(ExportCallbacks);begin=Now();}}
    void Request(std::uint64_t requested,std::uint64_t aligned){if(active){Add(ReadbackRequests);Add(RequestedBytes,requested);Add(AlignedBytes,aligned);}}
    void CommitAttempt(){if(active)Add(CommitAttempts);}
    void Committed(){if(active){committed=true;Add(Commits);}}
    void WaitBegin(){if(active){if(waiting)Add(ObserverErrors);waiting=true;Add(WaitBegins);wait_begin=Now();}}
    void WaitEnd(){if(active){if(!waiting){Add(ObserverErrors);return;}const auto end=Now();Elapsed(wait_begin,end,WaitWallNs,WaitCpuNs);Add(WaitEnds);waiting=false;}}
    // Called at the original readback completion/error check, not a new wait
    // or new Metal property query. Failed includes any failed original check.
    void CommandFailed(){if(active){result=true;Add(CommandCheckFailures);}}
    void CommandCompleted(){if(active){result=true;Add(Completed);}}
    void Succeeded(){success=true;}
    ~Transaction(){
        if(!active)return;
        const auto end=Now();Elapsed(begin,end,TransactionWallNs,TransactionCpuNs);
        if(waiting)Add(ObserverErrors);
        if(committed && !result)Add(UnclosedCommands);
        Add(success?ExportSucceeded:ExportFailed);
    }
};
inline void Append(std::ostream& out) {
    if(!Enabled())return;
    out<<"private_byte_observer_enabled,1,0\n";
    out<<"private_byte_observer_owner_thread,"<<OwnerThread.load(std::memory_order_relaxed)<<",0\n";
    for(std::size_t i=0;i<MetricCount;++i)
        out<<"private_byte_"<<Names[i]<<','<<Totals[i].load(std::memory_order_relaxed)<<",0\n";
}
} // namespace Cara::PrivateByteObservation
