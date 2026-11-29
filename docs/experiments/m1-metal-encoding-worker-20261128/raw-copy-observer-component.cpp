// SOURCE-ONLY: not compiled or run. Independent byte-set oracle for new observer.
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>
#include <algorithm>
#include "video_core/renderer_metal/pica_metal_raw_copy_observer.h"
using namespace Cara::RawCopyObserver;
using Bits = std::array<bool, 256>;
Bits Written(const Rows& r) {
    Bits b{};
    // Deliberately independent of helper Stripe/coverage/overlap algorithms.
    for (std::uint32_t row = 0; row < r.count; ++row)
        for (std::uint32_t byte = 0; byte < r.width_bytes; ++byte) {
            const auto address = std::uint64_t(r.footprint.begin) + std::uint64_t(row)*r.stride_bytes + byte;
            assert(address < b.size()); b[address] = true;
        }
    return b;
}
bool OracleOverlap(const Bits& a,const Bits& b) {
    for(std::size_t i=0;i<a.size();++i) if(a[i]&&b[i]) return true;
    return false;
}
bool OracleCover(const Bits& target,const Bits& source) {
    for(std::size_t i=0;i<target.size();++i) if(source[i]&&!target[i]) return false;
    return true;
}
Rows Make(std::uint32_t begin,std::uint32_t width,std::uint32_t gap,std::uint32_t count) {
    return {{begin,begin+(count-1)*(width+gap)+width},width,width+gap,count};
}
Snapshot Base() {
    Snapshot p; p.had_batch=p.may_batch=p.defer=p.owner_matches=p.command_on_queue=
        p.command_unsubmitted=p.command_retains_references=true;
    p.command_identity=77;p.count=1;p.targets[0]={Make(16,4,4,4),28,101,true};return p;
}

Rows WideMake(std::uint32_t begin,std::uint32_t width,std::uint32_t gap,std::uint32_t count) {
    assert(width&&count);
    const auto stride=std::uint64_t(width)+gap;
    const auto end=std::uint64_t(begin)+std::uint64_t(count-1)*stride+width;
    assert(stride<=0xffffffffull&&end<=0xffffffffull);
    return {{begin,static_cast<std::uint32_t>(end)},width,static_cast<std::uint32_t>(stride),count};
}
struct OracleWide {
    bool overlaps=false,covered=true;
};
OracleWide Wide(const Rows& target,const Rows& source) {
    const auto base=std::min(target.footprint.begin,source.footprint.begin);
    const auto end=std::max(target.footprint.end,source.footprint.end);
    assert(std::uint64_t(end)-base<=524288);
    std::vector<std::uint8_t> t(std::uint64_t(end)-base),s(t.size());
    const auto fill=[&](const Rows& r,std::vector<std::uint8_t>& out) {
        for(std::uint32_t row=0;row<r.count;++row)
            for(std::uint32_t byte=0;byte<r.width_bytes;++byte) {
                const auto at=std::uint64_t(r.footprint.begin)+std::uint64_t(row)*r.stride_bytes+byte-base;
                assert(at<out.size());out[at]=1;
            }
    };
    fill(target,t);fill(source,s);
    OracleWide out;
    for(std::size_t i=0;i<t.size();++i){out.overlaps|=t[i]&&s[i];out.covered&=!s[i]||t[i];}
    return out;
}
void ExtendedSourceChecks() {
    // Demonstrated source-only counterexample, not alleged captured game data.
    const auto target=WideMake(8,16,16,2000),source=WideMake(48008,16,32,100);
    auto truth=Wide(target,source);assert(truth.overlaps&&!truth.covered);
    assert(PayloadOverlap(target,source)==Answer::Yes);
    assert(PayloadOverlap(source,target)==Answer::Yes); // symmetric deep-prefix jump
    assert(FullSourceRows(target,source)==Answer::No);
    const auto hi=0xffffffffu-100000u;
    const auto high_target=WideMake(hi,16,16,2000),high_source=WideMake(hi+48000,16,32,100);
    truth=Wide(high_target,high_source);assert(truth.overlaps&&!truth.covered);
    assert(PayloadOverlap(high_target,high_source)==Answer::Yes);
    assert(PayloadOverlap(high_source,high_target)==Answer::Yes);
    // Last source byte at UINT32_MAX-1; index-end math cannot wrap.
    const auto edge_target=WideMake(0xffffffc7u,8,8,4),edge_source=WideMake(0xfffffff7u,8,0,1);
    truth=Wide(edge_target,edge_source);assert(truth.overlaps&&truth.covered);
    assert(PayloadOverlap(edge_target,edge_source)==Answer::Yes);
    assert(FullSourceRows(edge_target,edge_source)==Answer::Yes);
    assert(!Valid(Rows{{0xfffffff0u,0xffffffffu},16,16,1}));
    assert(!Valid(Rows{{8,16},1,0xffffffffu,0xffffffffu}));
    // Unequal-stride disjoint sparse rows can remain unresolved within128steps.
    const auto sparse_a=WideMake(1,1,3,1000),sparse_b=WideMake(3,1,7,500);
    truth=Wide(sparse_a,sparse_b);assert(!truth.overlaps&&!truth.covered);
    assert(PayloadOverlap(sparse_a,sparse_b)==Answer::Incomplete);
    // Coverage itself can exceed128 metadata steps: unknown must not become No/Yes.
    const auto wide_target=WideMake(8,1000,24,3),wide_source=WideMake(8,1,0,1500);
    truth=Wide(wide_target,wide_source);assert(truth.overlaps&&!truth.covered);
    assert(FullSourceRows(wide_target,wide_source)==Answer::Incomplete);
    auto p=Base();const auto normal_source=Make(16,4,4,4),destination=Make(96,4,4,4);
    Destination fresh{28,202,88,true};
    const auto has=[](const Observation& o,IncompleteReason reason){return(o.bad.reasons&ReasonBit(reason))!=0;};
    {auto bad=normal_source;bad.stride_bytes=0;const auto o=Analyze(p,bad,destination,fresh);
        assert(o.incomplete&&has(o,IncompleteReason::InvalidSource)&&o.bad.source.stride_bytes==0);}
    {auto bad=destination;bad.width_bytes=0;const auto o=Analyze(p,normal_source,bad,fresh);
        assert(o.incomplete&&has(o,IncompleteReason::InvalidDestination));}
    {auto q=p;q.count=0;const auto o=Analyze(q,normal_source,destination,fresh);
        assert(o.incomplete&&has(o,IncompleteReason::InvalidPendingCount)&&o.bad.pending_count==0);}
    {auto q=p;q.count=3;const auto o=Analyze(q,normal_source,destination,fresh);
        assert(o.incomplete&&has(o,IncompleteReason::InvalidPendingCount)&&o.bad.pending_count==3);}
    {auto q=p;q.targets[0].written.count=0;const auto o=Analyze(q,normal_source,destination,fresh);
        assert(o.incomplete&&has(o,IncompleteReason::InvalidTarget)&&o.bad.invalid_target_mask==1);}
    {auto q=p;q.targets[0]={sparse_a,sparse_a.footprint.Size(),101,true};
        const auto o=Analyze(q,sparse_b,WideMake(10000,1,0,1),Destination{1,202,88,true});
        assert(o.incomplete&&has(o,IncompleteReason::RAWBound));}
    {auto q=p;q.targets[0]={sparse_a,sparse_a.footprint.Size(),101,true};
        const auto o=Analyze(q,WideMake(10000,1,0,1),sparse_b,Destination{sparse_b.footprint.Size(),202,88,true});
        assert(o.incomplete&&has(o,IncompleteReason::WAWBound));}
    {auto q=p;q.targets[0]={wide_target,wide_target.footprint.Size(),101,true};
        const auto o=Analyze(q,wide_source,WideMake(10000,1,0,1),Destination{1,202,88,true});
        assert(o.incomplete&&has(o,IncompleteReason::CoverageBound));}
    Counts c;
    auto early=normal_source;early.width_bytes=0;
    auto roi_bad=destination;roi_bad.count=0;
    c.Record(Analyze(p,early,destination,fresh),100);
    c.Record(Analyze(p,normal_source,roi_bad,fresh),2401);
    c.Record(Analyze(p,early,destination,fresh),2402);
    assert(!c.Complete()&&!c.overflow&&!c.saturated);
    assert(c.first_bad_whole.present&&c.first_bad_whole.frame==100&&c.first_bad_whole.source.width_bytes==0);
    assert(c.first_bad_roi.present&&c.first_bad_roi.frame==2401&&c.first_bad_roi.destination.count==0);
    assert(c.total[Counts::InvalidSourceRows]==2&&c.roi[Counts::InvalidSourceRows]==1);
    assert(c.total[Counts::InvalidDestinationRows]==1&&c.roi[Counts::InvalidDestinationRows]==1);
    Counts sat;sat.total[Counts::Events]=std::numeric_limits<std::uint64_t>::max();
    sat.Record(Analyze(p,normal_source,destination,fresh),2400);
    assert(!sat.Complete()&&sat.overflow&&sat.saturated&&sat.total[Counts::AnalysisIncomplete]==0);
    Counts unspecified;Observation unknown;unknown.incomplete=true;unspecified.Record(unknown,2400);
    assert(!unspecified.Complete()&&unspecified.total[Counts::UnspecifiedIncomplete]==1&&
        unspecified.first_bad_roi.reasons==ReasonBit(IncompleteReason::Unspecified));
}

void EqualStrideSourceChecks() {
    const auto check=[](const Rows& a,const Rows& b) {
        const auto truth=Wide(a,b);
        const auto ab=PayloadOverlap(a,b),ba=PayloadOverlap(b,a);
        assert(ab!=Answer::Incomplete && ab==ba);
        assert((ab==Answer::Yes)==truth.overlaps);
    };
    // Actual first metadata specimens only; not a claim about all5553events.
    const auto prior=WideMake(402653184,32,480,416);
    const auto destination=WideMake(402653216,480,32,416);
    assert(prior.footprint.end==402865696 && destination.footprint.end==402866176);
    check(prior,destination);assert(PayloadOverlap(prior,destination)==Answer::No);
    const auto source=WideMake(405798912,480,32,416);
    assert(source.footprint.end==406011872);
    assert(PayloadOverlap(prior,source)==Answer::No);
    auto p=Base();p.targets[0]={prior,prior.footprint.Size(),101,true};
    const auto observed=Analyze(p,source,destination,Destination{destination.footprint.Size(),202,88,true});
    assert(!observed.incomplete && observed.legacy_waw && !observed.payload_waw && !observed.payload_raw);
    // Same phase, deep unequal prefixes/counts, touching endpoints, both directions.
    check(WideMake(8,16,496,416),WideMake(8+300*512,16,496,3));
    check(WideMake(8,16,496,2),WideMake(8+2*512,16,496,416));
    check(WideMake(8,32,480,416),WideMake(8+32,480,32,3));
    check(WideMake(8,32,480,416),WideMake(8+31,480,32,3));
    check(WideMake(8,32,480,416),WideMake(8+33,480,32,3));
    check(WideMake(8,8,8,1),WideMake(17,8,8,416));
    check(WideMake(8,8,8,2),WideMake(17,8,8,416));
    check(WideMake(0xffffffffu-65535u,32,480,100),WideMake(0xffffffffu-65503u,480,32,100));
    // Source-staged independent byte-set oracle: all small phases/widths/counts.
    for(unsigned stride=1;stride<=9;++stride)
      for(unsigned wa=1;wa<=stride;++wa)for(unsigned wb=1;wb<=stride;++wb)
       for(unsigned offset=0;offset<=2*stride;++offset)
        for(unsigned ca=1;ca<=4;++ca)for(unsigned cb=1;cb<=4;++cb)
          check(WideMake(1,wa,stride-wa,ca),WideMake(1+offset,wb,stride-wb,cb));
    std::mt19937 rng(531416);
    for(unsigned n=0;n<500;++n) {
      const unsigned stride=2+rng()%127,wa=1+rng()%stride,wb=1+rng()%stride;
      const auto a=WideMake(1,wa,stride-wa,1+rng()%416);
      const auto b=WideMake(1+rng()%2048,wb,stride-wb,1+rng()%416);
      check(a,b);
    }
}

int main() {
    EqualStrideSourceChecks();
    ExtendedSourceChecks();
    std::mt19937 rng(20261129);
    for(unsigned n=0;n<8000;++n) {
        auto row=[&]{return Make(1+rng()%64,1+rng()%12,rng()%12,1+rng()%6);};
        const auto a=row(),b=row();const auto x=Written(a),y=Written(b);
        const auto overlap=PayloadOverlap(a,b),cover=FullSourceRows(a,b);
        assert(overlap!=Answer::Incomplete&&cover!=Answer::Incomplete);
        assert((overlap==Answer::Yes)==OracleOverlap(x,y));
        assert((cover==Answer::Yes)==OracleCover(x,y));
    }
    auto p=Base();const auto source=Make(16,4,4,4),destination=Make(96,4,4,4);
    Destination fresh{28,202,88,true};auto o=Analyze(p,source,destination,fresh);
    assert(!o.incomplete&&o.payload_raw&&!o.payload_waw&&o.single_buffer_full_source&&o.future_source_shape);
    assert(!o.actual_consumer_shared_command); // Shape is NOT actual same-command forwarding.
    assert(FullSourceRows(p.targets[0].written,Make(20,4,4,3))==Answer::No); // footprint padding isn't written
    assert(PayloadOverlap(p.targets[0].written,Make(20,4,4,3))==Answer::No);
    auto holes=Analyze(p,Make(20,4,4,3),destination,fresh);
    assert(holes.legacy_raw&&!holes.payload_raw&&!holes.single_buffer_full_source&&!holes.future_source_shape);
    auto check_no=[&](Snapshot q,Destination d){assert(!Analyze(q,source,destination,d).future_source_shape);};
    {auto q=p;q.owner_matches=false;check_no(q,fresh);}
    {auto q=p;q.command_on_queue=false;check_no(q,fresh);}
    {auto q=p;q.command_unsubmitted=false;check_no(q,fresh);}
    {auto q=p;q.command_retains_references=false;check_no(q,fresh);}
    {auto q=p;q.command_identity=0;check_no(q,fresh);}
    {auto q=p;q.defer=false;const auto z=Analyze(q,source,destination,fresh);
        assert(z.command_adoptable&&z.source_geometry_shape&&z.future_source_shape&&!z.new_destination_defer);}
    {auto q=p;q.may_batch=false;const auto z=Analyze(q,source,destination,fresh);
        assert(z.command_adoptable&&z.source_geometry_shape&&z.future_source_shape);}
    {auto q=p;q.command_on_queue=false;const auto z=Analyze(q,source,destination,fresh);
        assert(!z.command_adoptable&&z.source_geometry_shape&&!z.future_source_shape);}
    {auto q=p;q.targets[0].compatible=false;check_no(q,fresh);}
    {auto q=p;q.targets[0].length=27;check_no(q,fresh);}
    {auto d=fresh;d.identity=101;check_no(p,d);}
    {auto d=fresh;d.compatible=false;check_no(p,d);}
    {auto d=fresh;d.length=27;check_no(p,d);}
    {auto q=p;q.count=2;q.targets[1]=q.targets[0];q.targets[1].identity=303;
        const auto z=Analyze(q,source,destination,fresh);assert(z.full_source_mask==3&&!z.single_buffer_full_source&&!z.future_source_shape);}
    {auto q=p;q.count=2;q.targets[0]={Make(16,4,0,1),4,101,true};q.targets[1]={Make(20,4,0,1),4,303,true};
        const auto z=Analyze(q,Make(16,8,0,1),destination,fresh);assert(z.payload_raw&&!z.single_buffer_full_source&&!z.future_source_shape);}
    {const auto z=Analyze(p,source,Make(24,4,4,2),fresh);assert(z.payload_waw&&!z.future_source_shape);}
    {const auto z=Analyze(p,source,Make(20,4,4,2),fresh);assert(!z.payload_waw&&!z.footprint_dest_disjoint&&!z.future_source_shape);}
    {auto q=p;q.count=3;assert(Analyze(q,source,destination,fresh).incomplete);}
    {auto q=p;q.targets[0].written.stride_bytes=0;assert(Analyze(q,source,destination,fresh).incomplete);}
    {Rows bad{{1,8},1,0xffffffffu,0xffffffffu};assert(!Valid(bad));}
    {const auto a=Make(1,1,3,1000),b=Make(3,1,7,500);assert(PayloadOverlap(a,b)==Answer::Incomplete);}
    Counts counts;counts.Record(o,2400);assert(counts.Complete()&&counts.total[Counts::Events]==1&&counts.roi[Counts::Events]==1);
    {auto q=p;q.defer=false;counts.Record(Analyze(q,source,destination,fresh),2401);
        assert(counts.total[Counts::FutureSourceShape]==2&&counts.total[Counts::SourceShapeDeferTrue]==1&&
               counts.total[Counts::SourceShapeDeferFalse]==1&&counts.Complete());}
    Observation unknown;unknown.incomplete=true;counts.Record(unknown,2402);assert(!counts.Complete());
    Counts saturation;saturation.total[Counts::Events]=std::numeric_limits<std::uint64_t>::max();saturation.Record(o,2400);assert(!saturation.Complete());
    std::puts("PASS observer source3 equal-stride and corrected independent byte sets: original8000small cases plus deepoffset/largecount/near-u32/sparse-unknown/reason/firstbad/saturation guards; no GPU or forwarding proof");
}
