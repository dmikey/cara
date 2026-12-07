// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <limits>
#include <ostream>
#include <string_view>

namespace Cara::MetalApiObserve {
enum class Site : std::size_t { SnapshotBuffer, SnapshotView, CopyAllocateHelper,
    DrawCommand, DrawEncoder, DrawCommit, CopyBatchCommit, Count };
inline constexpr std::array names{"snapshot_buffer", "snapshot_texture_view", "copy_allocate_helper",
    "draw_command", "draw_encoder", "upload_arena_commit", "copy_batch_commit"};
struct Counter { std::uint64_t attempted{}, returned{}, nonnull{}, unwound{}, valid{},
    cpu_ns{}, wall_ns{}, requested_bytes{}; };
struct State {
    std::array<Counter, std::size_t(Site::Count)> counters{};
    std::uint64_t arms{}, clock_errors{}, overflow{}, queue_instances{}, queue_min{}, queue_max{},
        queue_adaptive{}, upload_observations{}, upload_min{}, upload_max{};
};
inline thread_local State state{};
struct Checkpoint { bool seen=false; std::array<Counter,std::size_t(Site::Count)> counters{}; };
inline constexpr std::array<unsigned,4> checkpoint_frames{0,2400,2800,3000};
inline thread_local std::array<Checkpoint,4> checkpoints{};
inline thread_local unsigned char thread_anchor;
inline std::atomic<const void*> owner{nullptr};
inline std::atomic<bool> foreign_thread{false};
inline bool ExactOne(const char* name) noexcept {
    const char* value=std::getenv(name); return value && std::string_view(value)=="1";
}
inline bool Enabled() noexcept {
    static const bool value=ExactOne("CARA_METAL_API_CPU_OBSERVER"); return value;
}
inline bool PolicyEnabled() noexcept {
    static const bool value=ExactOne("CARA_METAL_POLICY_WITNESS"); return value;
}
inline void Add(std::uint64_t& to,std::uint64_t value) noexcept {
    if(value>std::numeric_limits<std::uint64_t>::max()-to){state.overflow=1;return;}
    to+=value;
}
inline bool Owned() noexcept {
    const auto token=owner.load(std::memory_order_acquire);
    if(!token)return false; // Host bootstrap before RunEmulation is outside this observer.
    if(token!=&thread_anchor){foreign_thread.store(true,std::memory_order_release);return false;}
    return true;
}
inline void Arm() noexcept {
    const int saved=errno;
    if(!Enabled()&&!PolicyEnabled()){errno=saved;return;}
    const void* empty=nullptr;
    if(!owner.compare_exchange_strong(empty,&thread_anchor,std::memory_order_acq_rel)){
        foreign_thread.store(true,std::memory_order_release);errno=saved;return;
    }
    Add(state.arms,1);errno=saved;
}
inline bool Cpu(std::uint64_t& result) noexcept {
    timespec value{};
    if(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&value)!=0 || value.tv_sec<0 ||
       value.tv_nsec<0 || value.tv_nsec>=1'000'000'000 ||
       std::uint64_t(value.tv_sec)>(std::numeric_limits<std::uint64_t>::max()-std::uint64_t(value.tv_nsec))/1'000'000'000)
        return false;
    result=std::uint64_t(value.tv_sec)*1'000'000'000+std::uint64_t(value.tv_nsec);return true;
}
// One lexical timer surrounds the original statement. No object-return wrapper,
// Metal property query, extra call, allocation, GPU query or wait is performed.
class Span {
    using Clock=std::chrono::steady_clock;
    Site site; bool active=false, stopped=false, first_valid=false;
    std::uint64_t first_cpu{}; Clock::time_point first_wall{};
public:
    explicit Span(Site which) noexcept : site(which) {
        const int incoming=errno;
        if(!Enabled()||!Owned()){errno=incoming;return;}
        active=true;Add(state.counters[std::size_t(site)].attempted,1);
        first_valid=Cpu(first_cpu);first_wall=Clock::now();errno=incoming;
    }
    Span(const Span&)=delete;Span& operator=(const Span&)=delete;
    void Stop(bool nonnull,std::uint64_t requested=0) noexcept { Finish(true,nonnull,requested); }
    ~Span(){Finish(false,false,0);}
private:
    void Finish(bool returned,bool nonnull,std::uint64_t requested) noexcept {
        if(!active||stopped)return;stopped=true;
        const int saved=errno;const auto last_wall=Clock::now();std::uint64_t last_cpu{};
        const bool valid=Cpu(last_cpu);errno=saved;
        auto& out=state.counters[std::size_t(site)];
        Add(returned?out.returned:out.unwound,1);if(returned&&nonnull)Add(out.nonnull,1);
        Add(out.requested_bytes,requested);
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(last_wall-first_wall).count();
        if(!first_valid||!valid||last_cpu<first_cpu||ns<0){Add(state.clock_errors,1);return;}
        Add(out.valid,1);Add(out.cpu_ns,last_cpu-first_cpu);Add(out.wall_ns,std::uint64_t(ns));
    }
};
inline void QueueConfig(std::size_t slots,bool adaptive) noexcept {
    if((!Enabled()&&!PolicyEnabled())||!Owned())return;
    if(!state.queue_instances)state.queue_min=state.queue_max=slots;
    if(slots<state.queue_min)state.queue_min=slots;if(slots>state.queue_max)state.queue_max=slots;
    Add(state.queue_instances,1);if(adaptive)Add(state.queue_adaptive,1);
}
inline void UploadConfig(std::size_t pages) noexcept {
    if((!Enabled()&&!PolicyEnabled())||!Owned())return;
    if(!state.upload_observations)state.upload_min=state.upload_max=pages;
    if(pages<state.upload_min)state.upload_min=pages;if(pages>state.upload_max)state.upload_max=pages;
    Add(state.upload_observations,1);
}
inline void CaptureCheckpoint(unsigned frame) noexcept {
    if(!Enabled()||!Owned())return;
    for(std::size_t i=0;i<checkpoint_frames.size();++i)
        if(frame==checkpoint_frames[i]&&!checkpoints[i].seen)
            checkpoints[i]={true,state.counters};
}
inline void DumpAndDisarm(std::ostream& out) {
    if(!Enabled()&&!PolicyEnabled())return;
    const bool owned=Owned();
    out<<"schema,observer_enabled,policy_enabled,armed,owner_ok,foreign_thread,clock_errors,overflow,queue_instances,initial_queue_min,initial_queue_max,adaptive_queue_instances,upload_observations,upload_pages_min,upload_pages_max\n"
       <<"1,"<<Enabled()<<','<<PolicyEnabled()<<','<<state.arms<<','<<owned<<','<<foreign_thread.load(std::memory_order_acquire)<<','
       <<state.clock_errors<<','<<state.overflow<<','<<state.queue_instances<<','<<state.queue_min<<','
       <<state.queue_max<<','<<state.queue_adaptive<<','<<state.upload_observations<<','<<state.upload_min<<','<<state.upload_max<<'\n'
       <<"site,attempted,returned,nonnull,unwound,valid_clock_pairs,cpu_ns,host_elapsed_ns,requested_bytes\n";
    for(std::size_t i=0;i<state.counters.size();++i){const auto& c=state.counters[i];
        out<<names[i]<<','<<c.attempted<<','<<c.returned<<','<<c.nonnull<<','<<c.unwound<<','<<c.valid<<','<<c.cpu_ns<<','<<c.wall_ns<<','<<c.requested_bytes<<'\n';}
    out<<"checkpoint,seen,site,attempted,returned,nonnull,unwound,valid_clock_pairs,cpu_ns,host_elapsed_ns,requested_bytes\n";
    for(std::size_t at=0;at<checkpoints.size();++at)
        for(std::size_t i=0;i<state.counters.size();++i){const auto& c=checkpoints[at].counters[i];
            out<<checkpoint_frames[at]<<','<<checkpoints[at].seen<<','<<names[i]<<','<<c.attempted<<','<<c.returned<<','<<c.nonnull<<','<<c.unwound<<','<<c.valid<<','<<c.cpu_ns<<','<<c.wall_ns<<','<<c.requested_bytes<<'\n';}
    if(owned)owner.store(nullptr,std::memory_order_release);
}
} // namespace Cara::MetalApiObserve
