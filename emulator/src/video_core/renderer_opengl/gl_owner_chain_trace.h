// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Private, default-OFF metadata only. No GL calls, clocks, resolvers or retained
// renderer references. All numeric names are capture-local observations.
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>

namespace OpenGL::OwnerChainTrace {
using U = std::uint64_t;
inline constexpr U Unknown = std::numeric_limits<U>::max();
inline constexpr unsigned Capacity = 8192, Columns = 96;
inline constexpr U MaxExportBytes = 18u*1024u*1024u;
static_assert(U(Capacity)*(U(Columns)*21u+128u)+2048u < MaxExportBytes);
enum class Kind : unsigned { Prepare=1, Texture, Binding, Draw, TransferBegin,
                             TransferResolved, TransferEnd, Invalidate, Unsupported };
enum class Phase : unsigned { Unarmed, Recording, Sealed, Exported };
struct Row { U sequence{}, frame{}; Kind kind{}; unsigned count{}; std::array<U,Columns> values{}; };
static_assert(std::is_trivially_copyable_v<Row>);
// The only cross-thread writable failure bit is separate from owner POD slots.
// Admission/foreign bits linearize independently of all owner-only POD slots.
// Seal exchanges this word to0. A delayed foreign CAS then fails rather than
// mutating an already published immutable capture.
inline std::atomic<unsigned> admission{0};
inline std::atomic<bool> ever_armed{false};
struct Capture {
    U generation{}, pid{}, owner{}, count{}, preparation{}, draw{}, request{}, binding_snapshot_revision{}, binding_handle_mask{};
    U last_frame{}, sample_events{}, transfers_begun{}, transfers_resolved{}, transfers_ended{}, unsupported{}, input_requests{}, input_resolutions{}; bool overflow{}, malformed{}, normal_exit{}, complete{}, foreign_at_seal{};
    Phase phase{}; std::array<U,12> binding{}; std::array<Row,Capacity> rows{};
};
// Process lifetime, not TLS/cache/renderer lifetime. OFF never touches rows.
inline constinit Capture capture;
inline bool Enabled() { return (admission.load(std::memory_order_acquire)&1u)!=0; }
inline bool Configure(bool requested,U pid,U owner) {
    if(!requested) return true;
    if(!pid || !owner || ever_armed.exchange(true,std::memory_order_acq_rel)) return false;
    capture.generation=1;capture.pid=pid;capture.owner=owner;capture.count=0;
    capture.preparation=capture.draw=capture.request=capture.binding_snapshot_revision=capture.binding_handle_mask=0;
    capture.last_frame=capture.sample_events=0;
    capture.transfers_begun=capture.transfers_resolved=capture.transfers_ended=0;
    capture.unsupported=capture.input_requests=capture.input_resolutions=0;capture.overflow=capture.malformed=false;
    capture.normal_exit=capture.complete=capture.foreign_at_seal=false;capture.phase=Phase::Recording;
    capture.binding.fill(Unknown);
    admission.store(1,std::memory_order_release);return true;
}
inline bool Owner(U pid,U tid) {
    auto bits=admission.load(std::memory_order_acquire);
    if(!(bits&1u))return false;
    if(pid!=capture.pid || tid!=capture.owner){
        if(!(bits&2u))admission.compare_exchange_strong(bits,bits|2u,std::memory_order_acq_rel);
        return false;
    }
    return capture.phase==Phase::Recording;
}
inline bool Sample(U frame,U pid,U tid) {
    if(!Owner(pid,tid))return false;
    if(frame<capture.last_frame)capture.malformed=true;
    capture.last_frame=frame;
    return frame==120;
}
inline Row* Begin(Kind kind,U frame,U pid,U tid) {
    if(!Sample(frame,pid,tid))return nullptr;
    if(capture.count==Capacity){capture.overflow=true;return nullptr;}
    auto& row=capture.rows[capture.count++];row.sequence=capture.count;row.frame=frame;
    row.kind=kind;row.count=0;++capture.sample_events;
    if(kind==Kind::TransferBegin)++capture.transfers_begun;
    if(kind==Kind::TransferResolved)++capture.transfers_resolved;
    if(kind==Kind::TransferEnd)++capture.transfers_ended;
    if(kind==Kind::Unsupported)++capture.unsupported;
    return &row;
}
inline void Add(Row& row,U value) {
    if(row.count==Columns){capture.malformed=true;return;}
    row.values[row.count++]=value;
}
template<class Rect> inline void AddRect(Row& row,const Rect& r) {
    constexpr bool signed_values=std::is_signed_v<decltype(r.left)>;
    Add(row,signed_values);
    const auto encode=[](auto value)->U {
        if constexpr(std::is_signed_v<decltype(value)>) {
            const auto n=static_cast<std::int64_t>(value);
            return (static_cast<U>(n)<<1) ^ (n<0?Unknown:0);
        } else return static_cast<U>(value);
    };
    Add(row,encode(r.left));Add(row,encode(r.bottom));Add(row,encode(r.right));Add(row,encode(r.top));
}
// Surface layout (19 copied scalars): present, creationID, GLtexture, guest begin,
// end,bytes,width,height,stride,scale,format,type,tiled,registered,owner-origin,
// owner-entry,owner-begin,owner-end,owner-range-nonempty. Nonempty is NOT
// validated coverage/current ownership. No validity scan occurs.
template<class Surface> inline void AddSurface(Row& row,const Surface& s) {
    if(!s){Add(row,0);for(unsigned i=1;i<19;++i)Add(row,Unknown);return;}
    Add(row,1);Add(row,s->remap_trace_id);Add(row,s->texture.handle);Add(row,s->addr);
    Add(row,s->end);Add(row,s->size);Add(row,s->width);Add(row,s->height);Add(row,s->stride);
    Add(row,s->res_scale);Add(row,unsigned(s->pixel_format));Add(row,unsigned(s->type));
    Add(row,s->is_tiled);Add(row,s->registered);const auto& owner=s->last_remap_owner;
    Add(row,unsigned(owner.origin));Add(row,owner.vertex_entry<0?Unknown:U(owner.vertex_entry));
    Add(row,owner.begin);Add(row,owner.end);Add(row,owner.begin<owner.end);
    if(!s->remap_trace_id)capture.malformed=true;
}
// A binding_snapshot_revision only tracks changed selected values. It is NOT
// object lifetime/generation. Every cross-event lifetime edge remains UNKNOWN.
// Binding values: delivery,mono,pipeline,VS/GS/FS handles,VS/GS/FS cache keys,
// VS/GS/FS source digests. Keys/digests are NOT full compiled GLSL identity.
inline void CoverageUnknown(U frame,U pid,U tid,U reason,U detail=0);
inline void Binding(U frame,U pid,U tid,const std::array<U,12>& values,U handles_known_mask) {
    if(!Owner(pid,tid))return;
    if(capture.binding!=values || capture.binding_handle_mask!=handles_known_mask){capture.binding=values;capture.binding_handle_mask=handles_known_mask;++capture.binding_snapshot_revision;}
    if(auto* row=Begin(Kind::Binding,frame,pid,tid)){
        Add(*row,capture.binding_snapshot_revision);Add(*row,handles_known_mask);for(auto v:values)Add(*row,v);
        if(handles_known_mask!=7)CoverageUnknown(frame,pid,tid,9);
    }
}
// Reasons:1software output,2shadow output,3feedback selected texture,
// 4cube/shadow input,5null input,6feedback vertex delivery,7binding override,
// 8declined transfer/fallback,9unavailable selected stage handles.
inline void CoverageUnknown(U frame,U pid,U tid,U reason,U detail) {
    if(auto* row=Begin(Kind::Unsupported,frame,pid,tid)){
        Add(*row,capture.preparation);Add(*row,reason);Add(*row,detail);
    }
}
inline void TransferFinished(U frame,U pid,U tid,U request,bool success,U reason) {
    if(auto* row=Begin(Kind::TransferEnd,frame,pid,tid)){
        Add(*row,request);Add(*row,success);Add(*row,reason);
        if(!success || reason!=0)CoverageUnknown(frame,pid,tid,8,reason);
    }
}
inline void Draw(U frame,U pid,U tid,U mode,U vertices,U program,U pipeline,U entry,U lit,U fog,U lists,U irqs) {
    if(auto* row=Begin(Kind::Draw,frame,pid,tid)){
        Add(*row,++capture.draw);Add(*row,capture.preparation);Add(*row,mode);Add(*row,vertices);
        Add(*row,program);Add(*row,pipeline);Add(*row,entry);Add(*row,lit);Add(*row,fog);
        Add(*row,lists);Add(*row,irqs);Add(*row,capture.binding_snapshot_revision);
        const bool matches=capture.binding[1]==program && capture.binding[2]==pipeline;
        Add(*row,matches); // false means an override/unknown delivery, not stale source proof.
        Add(*row,matches?capture.binding_handle_mask:0);
        for(auto v:capture.binding)Add(*row,matches?v:Unknown);
        Add(*row,0); // Cross-event GL object lifetime is UNKNOWN, not a resource generation.
        if(!matches)CoverageUnknown(frame,pid,tid,7);
    }
}
inline bool Seal(U pid,U tid,bool normal_exit) {
    if(!Owner(pid,tid))return false;
    const auto closed_bits=admission.exchange(0,std::memory_order_acq_rel);
    capture.foreign_at_seal=(closed_bits&2u)!=0;
    capture.normal_exit=normal_exit;
    capture.complete=normal_exit && capture.sample_events && capture.last_frame>120 &&
                     capture.transfers_begun==capture.transfers_resolved &&
                     capture.transfers_begun==capture.transfers_ended &&
                     capture.input_requests==capture.input_resolutions && !capture.unsupported &&
                     !capture.overflow && !capture.malformed && !capture.foreign_at_seal;
    capture.phase=Phase::Sealed;return true;
}
// Same actual owner, after RunLoop/Seal and before CoreShutdown. The host reads
// only the completed file after native return; no live-object dereference here.
inline bool Export(const char* path,U pid,U tid) {
    if(!ever_armed.load(std::memory_order_acquire))return true;
    if(pid!=capture.pid || tid!=capture.owner || capture.phase!=Phase::Sealed)return false;
    auto* f=std::fopen(path,"wx");if(!f)return false;
    bool ok=std::fprintf(f,"{\"schema\":1,\"generation\":%llu,\"pid\":%llu,\"owner\":%llu,\"begin\":120,\"end_exclusive\":121,\"count\":%llu,\"overflow\":%d,\"malformed\":%d,\"foreign\":%d,\"normal_exit\":%d,\"complete\":%d,\"unsupported\":%llu,\"input_requests\":%llu,\"input_resolutions\":%llu,\"cross_event_resource_lifetime_known\":0}\n",
        (unsigned long long)capture.generation,(unsigned long long)pid,(unsigned long long)tid,
        (unsigned long long)capture.count,int(capture.overflow),int(capture.malformed),
        int(capture.foreign_at_seal),int(capture.normal_exit),int(capture.complete),
        (unsigned long long)capture.unsupported,(unsigned long long)capture.input_requests,
        (unsigned long long)capture.input_resolutions)>0;
    for(U i=0;ok && i<capture.count;++i){const auto& row=capture.rows[i];
        ok=std::fprintf(f,"{\"seq\":%llu,\"frame\":%llu,\"kind\":%u,\"values\":[",(unsigned long long)row.sequence,(unsigned long long)row.frame,unsigned(row.kind))>0;
        for(unsigned j=0;ok && j<row.count;++j)ok=std::fprintf(f,"%s%llu",j?",":"",(unsigned long long)row.values[j])>0;
        if(ok)ok=std::fprintf(f,"]}\n")>0;
    }
    if(ok)ok=std::fprintf(f,"{\"closed\":true,\"count\":%llu,\"complete\":%d}\n",(unsigned long long)capture.count,int(capture.complete))>0;
    if(std::fflush(f)!=0)ok=false;if(std::fclose(f)!=0)ok=false;
    capture.phase=Phase::Exported;return ok && capture.complete;
}
} // namespace OpenGL::OwnerChainTrace
