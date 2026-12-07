// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Included inside Cara::MetalCommitCensus after its owner and Find declarations.
// Scalar CPU observations only. Never calls authority, RAM, Metal, clocks or FrameCost.
namespace Boundary {
enum class Op : std::uint32_t { Unknown, Abort, Record, RecordPica, Fill, Copy, Display,
    Decode, Present, Invalidate, Flush, Read, Drain, Color, Depth, UnbackedDepth, SampledBuild, Count };
enum class Kind : std::uint32_t { Enter=1, Exit, Publish, Commit, Plan, Queued, ReadTrue, ReadFalse, ReadThrow, PublishEnd };
struct Range {
    std::uint64_t begin{}, end{}, known{};
    // These are caller-supplied physical addresses, NOT proof of canonical aliases.
    static Range Physical(std::uint64_t begin,std::uint64_t end) noexcept {
        return begin<=end && end<=std::numeric_limits<std::uint32_t>::max()
            ? Range{begin,end,1} : Range{};
    }
    static Range Sized(std::uint64_t begin,std::uint64_t size) noexcept {
        if (begin>std::numeric_limits<std::uint32_t>::max() ||
            size>std::numeric_limits<std::uint32_t>::max()-begin) return {};
        return Physical(begin,begin+size);
    }
};
struct Snapshot { std::uint64_t count{}; std::array<Range,2> dest{}; };
struct Event {
    std::uint64_t id, operation, parent, op, kind, pending, query_begin,query_end,query_known,
        extra_begin,extra_end,extra_known, dest0_begin,dest0_end,dest0_known,
        dest1_begin,dest1_end,dest1_known, overlap, extra_overlap, publication, commit, route,
        following_publication, unwinding;
};
static_assert(std::is_trivially_default_constructible_v<Event>);
static_assert(std::is_trivially_destructible_v<Event>);
static_assert(std::is_standard_layout_v<Event>);
static_assert(sizeof(Event)==25*sizeof(std::uint64_t));
inline constexpr std::size_t EventCapacity=524288, DepthCapacity=64;
struct Data {
    // Intentionally no initializer. Arm uses `new Data` (not Data{} or Data()).
    // Only Add initializes/publishes event slots; never read the unwritten suffix.
    std::array<Event,EventCapacity> events;
    std::array<std::uint64_t,DepthCapacity> operations{},ops{},parents{};
    std::array<Range,DepthCapacity> queries{};
    std::array<Snapshot,DepthCapacity> entry_snapshots{};
    std::array<bool,DepthCapacity> emitted{};
    std::uint64_t size{},attempts{},operation_serial{},depth{},overflow{},invalid{},reentry{},active{},
        current_publication{},await_next{},publications{},linked{};
};
inline Data* data=nullptr;
inline bool Requested() noexcept {
    const int saved=errno;
    static const bool value=ExactOne(std::getenv("CARA_METAL_COPY_BOUNDARY_CENSUS"));
    errno=saved; return value;
}
inline bool Ready() noexcept { return Requested() && Enabled() && Owned() && data; }
inline void Arm() noexcept {
    const int saved=errno;
    if(Requested() && Enabled() && Owned()) data=new(std::nothrow) Data;
    errno=saved;
}
inline std::uint64_t Overlap(Range query,const Snapshot& snapshot) noexcept {
    if(!query.known || snapshot.count>2) return 0; // unknown, never inferred disjoint
    if(query.begin==query.end)return 1; // empty physical intervals do not overlap
    // Unknown footprint dominates nonempty classification regardless of array order.
    for(std::size_t i=0;i<snapshot.count;++i)if(!snapshot.dest[i].known)return 0;
    for(std::size_t i=0;i<snapshot.count;++i) {
        if(snapshot.dest[i].begin!=snapshot.dest[i].end &&
           query.begin<snapshot.dest[i].end && snapshot.dest[i].begin<query.end)return 2;
    }
    return 1; // conservative whole-footprint disjointness; not alias proof
}
inline std::uint64_t Add(Kind kind,Snapshot snapshot={},Range query={},Range extra={},
                         std::uint64_t commit=0,std::uint64_t route=0,bool unwind=false) noexcept {
    const int saved=errno;
    if(!Ready()){errno=saved;return 0;}
    auto& d=*data;
    if(d.active){d.reentry=1;errno=saved;return 0;}
    d.active=1;
    if(d.attempts==std::numeric_limits<std::uint64_t>::max()) d.invalid=1;
    else ++d.attempts;
    if(d.size==EventCapacity){d.overflow=1;d.active=0;errno=saved;return 0;}
    if(snapshot.count>2){d.invalid=1;d.active=0;errno=saved;return 0;}
    const auto id=d.size+1;
    auto& e=d.events[id-1];
    e={}; // one bounded Event value-initialization, before any field read/publication
    e.id=id;e.kind=std::uint32_t(kind);e.pending=snapshot.count;
    if(d.depth){const auto i=d.depth-1;e.operation=d.operations[i];e.parent=d.parents[i];e.op=d.ops[i];}
    e.query_begin=query.begin;e.query_end=query.end;e.query_known=query.known;
    e.extra_begin=extra.begin;e.extra_end=extra.end;e.extra_known=extra.known;
    e.dest0_begin=snapshot.dest[0].begin;e.dest0_end=snapshot.dest[0].end;e.dest0_known=snapshot.dest[0].known;
    e.dest1_begin=snapshot.dest[1].begin;e.dest1_end=snapshot.dest[1].end;e.dest1_known=snapshot.dest[1].known;
    e.overlap=Overlap(query,snapshot);e.extra_overlap=Overlap(extra,snapshot);
    e.publication=d.current_publication;e.commit=commit;e.route=route;e.unwinding=unwind;
    d.size=id; // publish only the fully initialized prefix to later hooks/Dump
    d.active=0;errno=saved;return id;
}
inline std::uint64_t EnsureEnter() noexcept {
    if(!Ready() || !data->depth)return 0;
    auto& d=*data;const auto depth=d.depth;std::uint64_t current=0;
    // Lazily include all still-active ancestors so the postexit reader can verify
    // actual observed nesting without retaining unrelated completed operations.
    for(std::size_t i=0;i<depth;++i)if(!d.emitted[i]) {
        d.emitted[i]=true;d.depth=i+1;
        const auto event=Add(Kind::Enter,d.entry_snapshots[i],d.queries[i]);
        if(i+1==depth)current=event;
    }
    d.depth=depth;return current;
}

class Operation {
    std::uint64_t id{};int exceptions{};
public:
    Operation(Op op,Snapshot pending={},Range query={}) noexcept {
        const int saved=errno;
        if(!Ready()){errno=saved;return;}
        auto& d=*data;
        if(d.depth==DepthCapacity || std::uint32_t(op)>=std::uint32_t(Op::Count) || op==Op::Unknown ||
           d.operation_serial==std::numeric_limits<std::uint64_t>::max()) {
            d.invalid=1;errno=saved;return;
        }
        const auto parent=d.depth?d.operations[d.depth-1]:0;const auto i=d.depth++;
        id=++d.operation_serial;d.operations[i]=id;d.parents[i]=parent;d.ops[i]=std::uint32_t(op);d.queries[i]=query;d.entry_snapshots[i]=pending;d.emitted[i]=false;
        exceptions=std::uncaught_exceptions();
        if(pending.count || d.await_next) {
            const auto following=d.await_next;d.await_next=0;
            const auto event=EnsureEnter();
            if(event && following){d.events[event-1].following_publication=following;++d.linked;}
        }
        errno=saved;
    }
    Operation(const Operation&)=delete;Operation& operator=(const Operation&)=delete;
    ~Operation() noexcept {
        const int saved=errno;
        if(id && Ready()) {
            auto& d=*data;
            if(!d.depth || d.operations[d.depth-1]!=id)d.invalid=1;
            else {
                if(d.emitted[d.depth-1])
                    Add(Kind::Exit,{},d.queries[d.depth-1],{},0,0,std::uncaught_exceptions()>exceptions);
                --d.depth;
            }
        }
        errno=saved;
    }
};
class Publication {
    std::uint64_t previous{},id{};int exceptions{};
public:
    explicit Publication(Snapshot pending) noexcept {
        const int saved=errno;
        if(Ready() && pending.count) {
            EnsureEnter();
            auto& d=*data;previous=d.current_publication;
            const auto query=d.depth?d.queries[d.depth-1]:Range{};
            const auto following=d.await_next;d.await_next=0;
            exceptions=std::uncaught_exceptions();
            id=Add(Kind::Publish,pending,query);
            if(id){
                d.current_publication=id;++d.publications;
                if(following){d.events[id-1].following_publication=following;++d.linked;}
            }
        }
        errno=saved;
    }
    Publication(const Publication&)=delete;Publication& operator=(const Publication&)=delete;
    ~Publication() noexcept {
        const int saved=errno;
        if(id && Ready()) {
            auto& d=*data;
            if(d.current_publication!=id)d.invalid=1;
            Add(Kind::PublishEnd,{}, {},{},0,0,std::uncaught_exceptions()>exceptions);
            d.current_publication=previous;
            // Next entered operation is observation, not a proved batching opportunity.
            // A subsequent entered operation or publication resolves this edge; a final
            // unresolved tail is explicitly reported as unknown, not an inferred next copy.
            if(d.await_next)d.invalid=1;
            d.await_next=id;
        }
        errno=saved;
    }
};
inline void Commit(std::uint64_t id,std::uint32_t route) noexcept {
    if(Ready()){EnsureEnter();Add(Kind::Commit,{}, {},{},id,route);}
}
inline void ObservePlan(Snapshot pending,Range source,Range destination) noexcept {
    if(Ready()){EnsureEnter();Add(Kind::Plan,pending,source,destination);}
}
inline void Queued(Snapshot pending) noexcept { if(Ready()){EnsureEnter();Add(Kind::Queued,pending);} }
inline void ReadOutcome(Kind outcome) noexcept {
    if(Ready() && data->depth && data->emitted[data->depth-1])
        Add(outcome);
}
inline void Dump(std::ostream& out) {
    if(!Requested())return;
    const bool owned=Owned();const auto* d=owned?data:nullptr;
    const bool closure=d && !d->active && !d->depth && !d->current_publication;
    const bool valid=d && closure && !d->overflow && !d->invalid && !d->reentry && d->attempts==d->size;
    out<<"#copy-boundary-v1\nvalid,allocated,capacity,attempts,records,overflow,invalid,reentry,closure,publications,linked,tail_publication,operations\n"
       <<valid<<','<<bool(d)<<','<<EventCapacity<<','<<(d?d->attempts:0)<<','<<(d?d->size:0)<<','
       <<(d?d->overflow:0)<<','<<(d?d->invalid:0)<<','<<(d?d->reentry:0)<<','<<closure<<','
       <<(d?d->publications:0)<<','<<(d?d->linked:0)<<','<<(d?d->await_next:0)<<','<<(d?d->operation_serial:0)<<'\n'
       <<"id,operation,parent,op,kind,pending,query_begin,query_end,query_known,extra_begin,extra_end,extra_known,dest0_begin,dest0_end,dest0_known,dest1_begin,dest1_end,dest1_known,overlap,extra_overlap,publication,commit,route,following_publication,unwinding\n";
    if(d)for(std::size_t i=0;i<d->size;++i) {
        const auto& e=d->events[i];
        out<<e.id<<','<<e.operation<<','<<e.parent<<','<<e.op<<','<<e.kind<<','<<e.pending<<','
           <<e.query_begin<<','<<e.query_end<<','<<e.query_known<<','<<e.extra_begin<<','<<e.extra_end<<','<<e.extra_known<<','
           <<e.dest0_begin<<','<<e.dest0_end<<','<<e.dest0_known<<','<<e.dest1_begin<<','<<e.dest1_end<<','<<e.dest1_known<<','
           <<e.overlap<<','<<e.extra_overlap<<','<<e.publication<<','<<e.commit<<','<<e.route<<','<<e.following_publication<<','<<e.unwinding<<'\n';
    }
    if(owned){delete data;data=nullptr;}
}
} // namespace Boundary
