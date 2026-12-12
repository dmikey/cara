// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Private default-OFF metadata. Optional transfer-cost mode reads host clocks only;
// no GL calls/resolvers or retained renderer references. Names are capture-local.
#include <algorithm>
#include <array>
#include <initializer_list>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <time.h>

namespace OpenGL::OwnerChainTrace {
using U = std::uint64_t;
inline constexpr U Unknown = std::numeric_limits<U>::max();
inline constexpr unsigned Capacity = 8192, Columns = 96;
inline constexpr U MaxExportBytes = 18u*1024u*1024u;
static_assert(U(Capacity)*(U(Columns)*21u+128u)+2048u < MaxExportBytes);
enum class Kind : unsigned { Prepare=1, Texture, Binding, Draw, TransferBegin,
                             TransferResolved, TransferEnd, Invalidate, Unsupported, CostPhase, AffectedSurface, Watchers, LookupDecision, LargeDraw, LargePhase, LargeSnapshot, LargeBytes, LargeDecision };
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
    bool large_draws{}; U large_id{}, active_large{}, large_phase_count{}, large_phase_open{};
    bool costs{}; U current_request{}, next_cost_scope{}, cost_depth{}, clock_failures{};
    struct CostFrame { U id{}, child_wall{}, child_cpu{}; };
    std::array<CostFrame,16> cost_stack{};
    Phase phase{}; std::array<U,12> binding{}; std::array<Row,Capacity> rows{};
};
// Process lifetime, not TLS/cache/renderer lifetime. OFF never touches rows.
inline constinit Capture capture;
inline bool Enabled() { return (admission.load(std::memory_order_acquire)&1u)!=0; }
inline bool Configure(bool requested,U pid,U owner,bool costs=false,bool large_draws=false) {
    if(!requested) return true;
    if(!pid || !owner || ever_armed.exchange(true,std::memory_order_acq_rel)) return false;
    capture.large_draws=large_draws;capture.large_id=capture.active_large=capture.large_phase_count=capture.large_phase_open=0;
    capture.costs=costs;capture.current_request=capture.next_cost_scope=capture.cost_depth=capture.clock_failures=0;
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
// Cost phases nest on the actual owner only. Inclusive and self intervals are
// both exported; never add an inclusive resolve to its nested Validate/Copy.
// 1 SourceResolve,2 DestinationResolve,3 Validate,4 CopySurface,5 Remap,
// 6 LoadGLBuffer,7 Blit,8 Publish,9 Watchers,10 WholeTransfer,11 CreateSurface,12 DriverBlit.
inline bool CostsEnabled() { return Enabled() && capture.costs; }
inline bool ReadCosts(U& wall,U& cpu) {
    #if defined(CLOCK_THREAD_CPUTIME_ID)
    timespec w{},c{};
    if(clock_gettime(CLOCK_MONOTONIC,&w) || clock_gettime(CLOCK_THREAD_CPUTIME_ID,&c) ||
       w.tv_sec<0 || c.tv_sec<0 || w.tv_nsec<0 || c.tv_nsec<0 ||
       w.tv_nsec>=1000000000 || c.tv_nsec>=1000000000)return false;
    const auto convert=[](const timespec& x,U& out) {
        const U seconds=U(x.tv_sec),nanos=U(x.tv_nsec);
        if(seconds>(Unknown-nanos)/1000000000)return false;
        out=seconds*1000000000+nanos;return true;
    };
    return convert(w,wall) && convert(c,cpu);
#else
    (void)wall;(void)cpu;return false;
#endif
}
// Schema3: bounded generic large-lit observations, never shader/reuse policy.
// Frame anchors are fixed; entry offsets and program IDs do not select samples.
inline bool LargeEnabled() { return Enabled() && capture.large_draws; }
inline bool LargeFrame(U f) { return f==120 || f==240 || f==480 || f==720; }
inline Row* LargeRow(Kind kind,U frame,U pid,U tid) {
    if(!Owner(pid,tid) || !LargeFrame(frame))return nullptr;
    if(capture.count==Capacity){capture.overflow=true;return nullptr;}
    auto& row=capture.rows[capture.count++];row.sequence=capture.count;row.frame=frame;
    row.kind=kind;row.count=0;return &row;
}
struct LargeContext { U frame{},pid{},tid{},lit{},count{}; };
struct LargeScope {
    LargeContext c{}; U id{},phase{},wall{},cpu{};bool clocks{},whole{};
    template<class Context> explicit LargeScope(U phase,Context context,bool whole=false):phase(phase),whole(whole) {
        if(!LargeEnabled())return;
        c=context();
        if(!Owner(c.pid,c.tid) || !LargeFrame(c.frame))return;
        if(whole){
            if(!c.lit || c.count<16384)return;
            if(capture.active_large){capture.malformed=true;return;}
            capture.active_large=++capture.large_id;
            if(auto* r=LargeRow(Kind::LargeDraw,c.frame,c.pid,c.tid)){
                Add(*r,capture.active_large);Add(*r,c.count);Add(*r,c.lit);
            }
        } else if(!capture.active_large)return;
        id=capture.active_large;++capture.large_phase_open;clocks=ReadCosts(wall,cpu);
    }
    void Finish() {
        if(!id || !Owner(c.pid,c.tid))return;
        U w{},cput{};bool valid=clocks && ReadCosts(w,cput) && w>=wall && cput>=cpu;
        if(!valid)++capture.clock_failures;
        if(auto* r=LargeRow(Kind::LargePhase,c.frame,c.pid,c.tid)){
            Add(*r,id);Add(*r,phase);Add(*r,valid);Add(*r,valid?w-wall:0);Add(*r,valid?cput-cpu:0);
        }
        --capture.large_phase_open;++capture.large_phase_count;
        if(whole)capture.active_large=0;id=0;
    }
    ~LargeScope(){Finish();}
    LargeScope(const LargeScope&)=delete;LargeScope& operator=(const LargeScope&)=delete;
};
inline void LargeDecision(U frame,U pid,U tid,U tag,std::initializer_list<U> values) {
    if(!Owner(pid,tid) || !capture.active_large)return;
    if(auto* row=LargeRow(Kind::LargeDecision,frame,pid,tid)){
        Add(*row,capture.active_large);Add(*row,tag);for(auto v:values)Add(*row,v);
    }
}
// Copied scalar/byte snapshots only. Hashes are diagnostics, never validity tokens.
inline U LargeHash(const void* data,U bytes) {
    if(bytes>8u*1024u*1024u || (!data && bytes)){capture.malformed=true;return Unknown;}
    U hash=1469598103934665603ull;
    const auto* p=static_cast<const unsigned char*>(data);
    for(U i=0;i<bytes;++i){hash^=p[i];hash*=1099511628211ull;}return hash;
}
inline void LargeBytes(U frame,U pid,U tid,U tag,const void* data,U bytes) {
    if(!Owner(pid,tid) || !capture.active_large)return;
    if(bytes>8192 || (!data && bytes)){capture.malformed=true;return;}
    const auto* p=static_cast<const unsigned char*>(data);
    for(U offset=0;offset<bytes;){
        auto* r=LargeRow(Kind::LargeBytes,frame,pid,tid);if(!r)return;
        Add(*r,capture.active_large);Add(*r,tag);Add(*r,bytes);Add(*r,offset);
        const U end=std::min(bytes,offset+U(Columns-4)*8);
        while(offset<end){U word=0;for(unsigned j=0;j<8 && offset<end;++j,++offset)word|=U(p[offset])<<(8*j);Add(*r,word);}
    }
}
struct CostScope {
    U frame{},pid{},tid{},phase{},detail{},request{},id{},parent{},start_wall{},start_cpu{};
    unsigned depth{};bool active{},clocks{};
    // Caller supplies a lazy context: OFF must not evaluate frame/PID/TID or
    // Surface details on hot lookup/validation paths.
    template<class Context,class Detail> explicit CostScope(Context context,Detail get_detail) {
        if(!CostsEnabled())return;
        const auto values=context();phase=values[0];frame=values[1];pid=values[2];tid=values[3];
        if(!Sample(frame,pid,tid) || !capture.current_request)return;
        detail=get_detail(); // Only after actual owner/frame/request admission.
        if(capture.cost_depth==capture.cost_stack.size()){capture.malformed=true;return;}
        request=capture.current_request;depth=unsigned(capture.cost_depth++);id=++capture.next_cost_scope;
        parent=depth?capture.cost_stack[depth-1].id:0;capture.cost_stack[depth]={id,0,0};
        clocks=ReadCosts(start_wall,start_cpu);active=true;
    }
    CostScope(const CostScope&)=delete;CostScope& operator=(const CostScope&)=delete;
    ~CostScope() {
        if(!active || !Owner(pid,tid))return;
        if(capture.cost_depth!=depth+1 || capture.cost_stack[depth].id!=id){capture.malformed=true;return;}
        U wall{},cpu{};bool valid=clocks && ReadCosts(wall,cpu) && wall>=start_wall && cpu>=start_cpu;
        wall=valid?wall-start_wall:0;cpu=valid?cpu-start_cpu:0;
        const auto child=capture.cost_stack[depth];--capture.cost_depth;
        valid=valid && wall>=child.child_wall && cpu>=child.child_cpu;
        if(!valid)++capture.clock_failures;
        if(depth){
            auto& parent_frame=capture.cost_stack[depth-1];
            const auto add=[](U& value,U amount) {
                if(Unknown-value<amount){value=Unknown;++capture.clock_failures;}
                else value+=amount;
            };
            add(parent_frame.child_wall,wall);add(parent_frame.child_cpu,cpu);
        }
        if(auto* row=Begin(Kind::CostPhase,frame,pid,tid)){
            for(U v:{id,parent,request,phase,U(valid),wall,cpu,
                     valid?wall-child.child_wall:0,valid?cpu-child.child_cpu:0,detail})Add(*row,v);
        }
    }
};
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
                     capture.input_requests==capture.input_resolutions && !capture.unsupported && !capture.cost_depth && !capture.large_phase_open && !capture.active_large && !capture.clock_failures &&
                     !capture.overflow && !capture.malformed && !capture.foreign_at_seal;
    capture.phase=Phase::Sealed;return true;
}
// Same actual owner, after RunLoop/Seal and before CoreShutdown. The host reads
// only the completed file after native return; no live-object dereference here.
inline bool Export(const char* path,U pid,U tid) {
    if(!ever_armed.load(std::memory_order_acquire))return true;
    if(pid!=capture.pid || tid!=capture.owner || capture.phase!=Phase::Sealed)return false;
    auto* f=std::fopen(path,"wx");if(!f)return false;
    bool ok=std::fprintf(f,"{\"schema\":%u,\"generation\":%llu,\"pid\":%llu,\"owner\":%llu,\"begin\":120,\"end_exclusive\":121,\"count\":%llu,\"overflow\":%d,\"malformed\":%d,\"foreign\":%d,\"normal_exit\":%d,\"complete\":%d,\"unsupported\":%llu,\"input_requests\":%llu,\"input_resolutions\":%llu,\"cross_event_resource_lifetime_known\":0,\"cost_clocked\":%d,\"clock_failures\":%llu,\"large_draws\":%d,\"large_phase_count\":%llu}\n",
        capture.large_draws?3u:capture.costs?2u:1u,(unsigned long long)capture.generation,(unsigned long long)pid,(unsigned long long)tid,
        (unsigned long long)capture.count,int(capture.overflow),int(capture.malformed),
        int(capture.foreign_at_seal),int(capture.normal_exit),int(capture.complete),
        (unsigned long long)capture.unsupported,(unsigned long long)capture.input_requests,
        (unsigned long long)capture.input_resolutions,int(capture.costs),(unsigned long long)capture.clock_failures,int(capture.large_draws),(unsigned long long)capture.large_phase_count)>0;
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
