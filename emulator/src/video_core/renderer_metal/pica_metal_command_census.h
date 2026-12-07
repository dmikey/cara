// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// CPU-only diagnostic. No Metal types, object identities or GPU observations.
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <exception>
#include <limits>
#include <new>
#include <ostream>
#include <string_view>
#include <type_traits>

namespace VideoCore { std::uint32_t GetCurrentFrame(); }
namespace Cara::MetalCommitCensus {
enum class Route : std::uint32_t { DrawUpload, PrivateMip, PublishBytes,
    PreservedPadding, TextureDecode, StandaloneColor, ClearDepth, CheckedDepth,
    PendingColor, CopyBatch, LCDCoalesced, LCDPresent, SynchronousMip,
    VisibilityExport, Count };
inline constexpr std::array names{"draw_upload", "private_mip", "publish_bytes",
    "preserved_padding", "texture_decode", "standalone_color", "clear_depth",
    "checked_depth", "pending_color", "copy_batch", "lcd_coalesced", "lcd_present",
    "synchronous_mip", "visibility_export"};
enum class Terminal : std::uint32_t { Unknown, Retired, Aborted };
enum class Admission : std::uint32_t { Pending, Admitted, Unadmitted, NotApplicable };
inline constexpr std::size_t Capacity = 262144;
struct Row {
    std::uint64_t id{}, refresh{}, context{}, logical_count{}, cpu_start{}, cpu_end{},
        wall_start{}, wall_end{}, serial{}, slot{};
    Route route{};
    Admission admission{};
    Terminal terminal{};
    bool returned{}, unwound{};
};
struct State {
    std::array<Row, Capacity> rows{};
    std::uint64_t size{}, attempts{}, active{}, overflow{}, reentry{}, invalid{}, clock_errors{},
        arms{1}, queue_instances{};
};
namespace Boundary { void Arm() noexcept; void Dump(std::ostream&); }
inline State* state = nullptr; // owner-only after Arm; no renderer object is retained
inline thread_local unsigned char anchor;
inline std::atomic<const void*> owner{nullptr};
inline std::atomic<bool> foreign{false};
inline bool ExactOne(const char* value) noexcept { return value && std::string_view(value)=="1"; }
inline bool Enabled() noexcept {
    const int saved=errno;
    static const bool value=ExactOne(std::getenv("CARA_METAL_COMMAND_CENSUS"));
    errno=saved; return value;
}
inline bool Owned() noexcept {
    const auto value=owner.load(std::memory_order_acquire);
    if (!value) return false; // bootstrap before explicit owner Arm is outside coverage
    if (value!=&anchor) { foreign.store(true,std::memory_order_release); return false; }
    return true;
}
inline void Arm() noexcept {
    const int saved=errno;
    if (!Enabled()) { errno=saved; return; }
    if (owner.load(std::memory_order_acquire)) {
        foreign.store(true,std::memory_order_release); errno=saved; return;
    }
    // One fixed allocation before guest execution. Failure invalidates only the diagnostic.
    state=new(std::nothrow) State;
    foreign.store(false,std::memory_order_release);
    owner.store(&anchor,std::memory_order_release);
    Boundary::Arm();
    errno=saved;
}
inline void QueueSeen() noexcept {
    const int saved=errno;
    if(Enabled() && Owned() && state) ++state->queue_instances;
    errno=saved;
}
inline bool ReadClock(clockid_t kind, std::uint64_t& result) noexcept {
    timespec value{};
    if (clock_gettime(kind,&value)!=0 || value.tv_sec<0 || value.tv_nsec<0 ||
        value.tv_nsec>=1000000000 || std::uint64_t(value.tv_sec)>
        (std::numeric_limits<std::uint64_t>::max()-std::uint64_t(value.tv_nsec))/1000000000)
        return false;
    result=std::uint64_t(value.tv_sec)*1000000000+std::uint64_t(value.tv_nsec);return true;
}
inline bool Tracked(Route route) noexcept {
    return route!=Route::SynchronousMip && route!=Route::VisibilityExport;
}
inline Row* Find(std::uint64_t id) noexcept {
    if (!id) return nullptr;
    if (!state || id>state->size || state->rows[id-1].id!=id) {
        if(state) state->invalid=1; return nullptr;
    }
    return &state->rows[id-1];
}
#include "pica_metal_copy_boundary_census.h"
class Span {
    std::uint64_t id=0;
    bool ended=false;
    void End(bool returned) noexcept {
        const int saved=errno;
        if (!id || ended) { errno=saved; return; }
        ended=true;
        if (!Owned() || !state) { errno=saved;return; }
        if (auto* row=Find(id)) {
            const bool cpu=ReadClock(CLOCK_THREAD_CPUTIME_ID,row->cpu_end);
            const bool wall=ReadClock(CLOCK_MONOTONIC,row->wall_end);
            if(!cpu || !wall || row->cpu_end<row->cpu_start || row->wall_end<row->wall_start)
                state->clock_errors=1;
            row->returned=returned; row->unwound=!returned;
            if (!returned && Tracked(row->route)) row->admission=Admission::Unadmitted;
        }
        if(state->active!=1)state->invalid=1;
        state->active=0;
        errno=saved;
    }
public:
    Span(Route route,std::uint64_t logical_count=0,std::uint64_t context=0) noexcept {
        const int saved=errno;
        if(!Enabled() || !Owned() || !state) { errno=saved;return; }
        ++state->attempts;
        if(state->active) { state->reentry=1;errno=saved;return; }
        if(state->size==Capacity) { state->overflow=1;errno=saved;return; }
        if(std::uint32_t(route)>=std::uint32_t(Route::Count)) { state->invalid=1;errno=saved;return; }
        id=++state->size;state->active=1;
        Boundary::Commit(id, std::uint32_t(route));
        auto& row=state->rows[id-1];row.id=id;row.route=route;
        row.refresh=VideoCore::GetCurrentFrame();row.logical_count=logical_count;row.context=context;
        row.admission=Tracked(route)?Admission::Pending:Admission::NotApplicable;
        const bool cpu=ReadClock(CLOCK_THREAD_CPUTIME_ID,row.cpu_start);
        const bool wall=ReadClock(CLOCK_MONOTONIC,row.wall_start);
        if(!cpu || !wall)state->clock_errors=1;
        errno=saved;
    }
    Span(const Span&)=delete;Span& operator=(const Span&)=delete;
    ~Span() noexcept { End(false); }
    void Returned() noexcept { End(true); }
    std::uint64_t Id() const noexcept { return id; }
};
inline void Admitted(std::uint64_t id,std::uint64_t native_serial,std::uint64_t slot) noexcept {
    const int saved=errno;
    if(Enabled() && Owned()) if(auto* row=Find(id)) {
        if(!row->returned || row->admission!=Admission::Pending) state->invalid=1;
        else {row->admission=Admission::Admitted;row->serial=native_serial;row->slot=slot;}
    }
    errno=saved;
}
inline void Unadmitted(std::uint64_t id) noexcept {
    const int saved=errno;
    if(Enabled() && Owned()) if(auto* row=Find(id)) {
        if(row->admission!=Admission::Pending) state->invalid=1;
        else row->admission=Admission::Unadmitted;
    }
    errno=saved;
}
inline void Released(std::uint64_t id,Terminal outcome) noexcept {
    const int saved=errno;
    if(Enabled() && Owned()) if(auto* row=Find(id)) {
        if(row->admission!=Admission::Admitted || row->terminal!=Terminal::Unknown ||
            (outcome!=Terminal::Retired && outcome!=Terminal::Aborted)) state->invalid=1;
        else row->terminal=outcome;
    }
    errno=saved;
}
inline void DumpAndDisarm(std::ostream& out) {
    if(!Enabled())return;
    const bool owned=Owned();const auto* current=owned?state:nullptr;
    bool closure=current && !current->active;
    if(current)for(std::size_t i=0;i<current->size;++i) {
        const auto& row=current->rows[i];
        closure &= row.returned!=row.unwound &&
            row.admission!=Admission::Pending &&
            (row.admission!=Admission::Admitted || row.terminal!=Terminal::Unknown);
    }
    const bool valid=owned && current && closure && !foreign.load(std::memory_order_acquire) &&
        current->queue_instances==1 && !current->overflow && !current->reentry && !current->invalid && !current->clock_errors &&
        current->attempts==current->size;
    out<<"schema,valid,owner_ok,foreign_thread,allocated,capacity,attempts,records,overflow,reentry,invalid,clock_errors,closure,queue_instances\n"
       <<"1,"<<valid<<','<<owned<<','<<foreign.load(std::memory_order_acquire)<<','<<bool(current)
       <<','<<Capacity<<','<<(current?current->attempts:0)<<','<<(current?current->size:0)<<','
       <<(current?current->overflow:0)<<','<<(current?current->reentry:0)<<','<<(current?current->invalid:0)
       <<','<<(current?current->clock_errors:0)<<','<<closure<<','<<(current?current->queue_instances:0)<<'\n'
       <<"id,route,refresh,context,logical_count,cpu_start,cpu_end,wall_start,wall_end,admission,native_serial_or_zero_unknown,slot,terminal,returned,unwound\n";
    if(current)for(std::size_t i=0;i<current->size;++i) {
        const auto& r=current->rows[i];
        out<<r.id<<','<<names[std::size_t(r.route)]<<','<<r.refresh<<','<<r.context<<','<<r.logical_count
           <<','<<r.cpu_start<<','<<r.cpu_end<<','<<r.wall_start<<','<<r.wall_end<<','
           <<std::uint32_t(r.admission)<<','<<r.serial<<','<<r.slot<<','<<std::uint32_t(r.terminal)
           <<','<<r.returned<<','<<r.unwound<<'\n';
    }
    Boundary::Dump(out);
    if(owned){owner.store(nullptr,std::memory_order_release);delete state;state=nullptr;}
}
} // namespace Cara::MetalCommitCensus
