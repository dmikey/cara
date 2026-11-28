#include "video_core/renderer_metal/pica_metal_guest_authority.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <thread>
using namespace Cara;
constexpr PAddr N=512;
struct Writer final : MetalGuestWriter {
    int tag; bool certificate; mutable unsigned covers=0,status=0,proofs=0; unsigned fail_at=0;
    Writer(int t,bool cert):tag(t),certificate(cert){}
    bool Covers(PAddr a,PAddr b) const override {++covers;return a<b&&b<=N;}
    MetalGuestWriteStatus Status() const override {++status;return fail_at&&status>=fail_at?MetalGuestWriteStatus::Failed:MetalGuestWriteStatus::Complete;}
    std::optional<MetalPublicationCoverage> PublicationCoverage() const override {
        ++proofs;if (!certificate||!Covers(0,N))return {};return MetalPublicationCoverage{0,N};
    }
    bool ExportGuestBytes(PAddr a,PAddr b,std::span<u8> dst)const override {
        if(!Covers(a,b)||dst.size()!=b-a)return false;std::fill(dst.begin(),dst.end(),tag);return true;
    }
};
void Check(MetalGuestAuthority& a,const std::array<int,N>& owners,const std::array<bool,N>& materialized){
    const auto segments=a.NativeSegments(0,N);std::array<int,N> got{};
    PAddr previous=0;
    for(const auto& s:segments){assert(s.begin>=previous&&s.begin<s.end&&s.end<=N);previous=s.end;
        const auto w=dynamic_cast<const Writer*>(s.writer.get());assert(w);
        for(auto i=s.begin;i<s.end;++i)got[i]=w->tag;
        auto missing=a.UnmaterializedSegments(s);std::array<bool,N> dirty{};
        for(const auto& m:missing){assert(m.writer==s.writer&&m.begin>=s.begin&&m.end<=s.end);for(auto i=m.begin;i<m.end;++i)dirty[i]=true;}
        for(auto i=s.begin;i<s.end;++i)assert(dirty[i]==!materialized[i]);
    }
    assert(got==owners);
    // Scratch exports must combine exact native spans and untouched RAM gaps.
    std::array<u8,N> bytes{};assert(a.ReadIntoScratch(0,bytes,[](PAddr,std::span<u8> out){std::fill(out.begin(),out.end(),0);return true;}));
    for(unsigned i=0;i<N;++i)assert(bytes[i]==owners[i]);
}
int main(int argc,char**argv){
    assert(argc==3);const bool coverage=std::atoi(argv[1]),bounds=std::atoi(argv[2]);
    setenv("CARA_METAL_REUSE_PUBLICATION_COVERAGE",coverage?"1":"0",1);
    setenv("CARA_METAL_REPLACE_BOUND_REUSE",bounds?"1":"0",1);
    setenv("CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS","1",1);
    setenv("CARA_METAL_REUSE_SCAN_STATUS","0",1);
    // A certificate saves range calls, never one producer-status call.
    for(bool cert:{false,true}){
        MetalGuestAuthority a;auto w=std::make_shared<Writer>(1,cert);std::vector<MetalGuestWrite> writes;
        for(PAddr x=0;x<N;x+=8)writes.push_back({x,x+4,w});a.Publish(writes);
        assert(w->status==writes.size());assert(w->proofs==(coverage?1u:0u));assert(w->covers==((coverage&&cert)?1u:writes.size()));
        a.Publish(writes);assert(w->status==2*writes.size());assert(w->proofs==(coverage?2u:0u)); // proof never survives the call
    }
    { // A failure after a successful first stripe must still fault the authority.
        MetalGuestAuthority a;auto w=std::make_shared<Writer>(1,true);w->fail_at=2;
        const std::array ws{MetalGuestWrite{0,4,w},MetalGuestWrite{8,12,w},MetalGuestWrite{16,20,w}};
        bool failed=false;try{a.Publish(ws);}catch(const std::runtime_error&){failed=true;}assert(failed&&w->status==2);
        failed=false;try{a.NativeSegments(0,N);}catch(const std::runtime_error&){failed=true;}assert(failed);
    }
    for(int kind=0;kind<4;++kind){
        MetalGuestAuthority a;auto w=std::make_shared<Writer>(1,true);std::vector<MetalGuestWrite> ws;
        if(kind==0)ws={{8,8,w}};if(kind==1)ws={{10,9,w}};if(kind==2)ws={{N,N+1,w}};if(kind==3)ws={{0,1,{}}};
        bool failed=false;try{a.Publish(ws);}catch(const std::runtime_error&){failed=true;}assert(failed);
        failed=false;try{a.Publish({});}catch(const std::runtime_error&){failed=true;}assert(failed);
    }
    MetalGuestAuthority a;std::array<int,N> model{};std::array<bool,N> materialized{};
    std::array<std::shared_ptr<Writer>,6> w;
    for(int i=0;i<6;++i)w[i]=std::make_shared<Writer>(i+1,(i%2)==0);
    auto publish=[&](const std::vector<MetalGuestWrite>& ws){a.Publish(ws);for(const auto&s:ws){int t=static_cast<const Writer*>(s.writer.get())->tag;for(auto i=s.begin;i<s.end;++i){model[i]=t;materialized[i]=false;}}Check(a,model,materialized);};
    // Split both boundaries in one node; erase whole map; empty gaps; both neighbour joins.
    publish({{0,N,w[0]}});publish({{100,400,w[1]}});publish({{0,100,w[1]},{400,N,w[1]}});
    a.MarkMaterialized(0,N);materialized.fill(true);Check(a,model,materialized);
    publish({{0,4,w[2]},{8,12,w[3]},{16,20,w[2]}});publish({{16,20,w[4]},{8,12,w[4]},{0,4,w[4]}});
    a.Invalidate(0,N);model.fill(0);materialized.fill(false);Check(a,model,materialized);
    std::mt19937 rng(0xC4A028);
    for(unsigned k=0;k<6000;++k){
        PAddr first=rng()%N,last=first+(rng()%(N-first+1));
        if(k%11==0){a.MarkMaterialized(first,last);for(auto i=first;i<last;++i)materialized[i]=true;Check(a,model,materialized);}
        else if(k%7==0){a.Invalidate(first,last);for(auto i=first;i<last;++i){model[i]=0;materialized[i]=false;}Check(a,model,materialized);}
        else {std::vector<MetalGuestWrite> ws;for(unsigned j=0,n=rng()%7;j<n;++j){PAddr b=rng()%N,e=b+1+rng()%(N-b);ws.push_back({b,e,w[rng()%w.size()]});}publish(ws);}
    }
    // Maximum physical boundary, including a split ending at UINT32_MAX.
    {MetalGuestAuthority b;struct Wide final:MetalGuestWriter{MetalGuestWriteStatus Status()const override{return MetalGuestWriteStatus::Complete;}bool Covers(PAddr x,PAddr y)const override{return x<y;}bool ExportGuestBytes(PAddr,PAddr,std::span<u8>)const override{return false;}};
     auto wide=std::make_shared<Wide>();const auto end=std::numeric_limits<PAddr>::max();const std::array ws{MetalGuestWrite{end-128,end,wide}};b.Publish(ws);b.Invalidate(end-64,end-32);auto s=b.NativeSegments(end-128,end);assert(s.size()==2&&s[0].end==end-64&&s[1].begin==end-32&&s[1].end==end);}
    bool lane_rejected=false;std::thread thread([&]{try{a.Publish({});}catch(const std::logic_error&){lane_rejected=true;}});thread.join();assert(lane_rejected);Check(a,model,materialized);
    std::cout<<"PASS coverage="<<coverage<<" bounds="<<bounds<<"; 6000 model operations, exact gaps/materialization, proof lifetime, EVERY status, failure poisoning, generic/mixed ranges, max boundary and lane guard\n";
}
