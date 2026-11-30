// NEW SOURCE-ONLY fixture: links ACTUAL Authority::NativeSegments.
// All writers, statuses and injected seals here are SYNTHETIC. The Queue-named
// friend shim exists only in this TU, never with the real Queue header/engine.
// It tests scan control flow, NOT real Metal producer/factory provenance.
#ifdef NDEBUG
#error Assertions must remain enabled
#endif
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
namespace Cara {
class PicaMetalSubmissionQueue {
public:
 static void Seal(const MetalGuestWriter& w,std::shared_ptr<const std::uint8_t> q,
                  unsigned serial,const void* command,const void* pred=nullptr,
                  const void* validation=nullptr,const void* self=nullptr) {
  w.native_publish_proof={q,serial,command,self?self:&w,nullptr,pred,validation};
 }
};
}
using namespace Cara;
struct State { bool failed=false; };
struct Writer final:MetalGuestWriter {
 std::shared_ptr<State> state=std::make_shared<State>();
 mutable unsigned statuses=0,covers=0,exports=0;
 bool pending=false;
 unsigned fail_cover=0,bad_cover=0;
 std::function<void(unsigned)> callback;
 MetalGuestWriteStatus Status()const override {
  ++statuses;return state->failed?MetalGuestWriteStatus::Failed:
      pending?MetalGuestWriteStatus::Pending:MetalGuestWriteStatus::Complete;
 }
 bool Covers(PAddr b,PAddr e)const override {
  ++covers;if(callback)callback(covers);
  if(fail_cover && covers==fail_cover)state->failed=true;
  return covers!=bad_cover && b>=128 && b<e && e<=65536;
 }
 bool ExportGuestBytes(PAddr,PAddr,std::span<u8>)const override {
  ++exports;assert(false && "NativeSegments must never export or wait");return false;
 }
 void Reset(){statuses=covers=exports=0;}
};
using W=std::shared_ptr<Writer>;
const void* Key(unsigned n){return reinterpret_cast<const void*>(std::uintptr_t(n));}
void Seal(const W& w,const std::shared_ptr<const std::uint8_t>& q,unsigned serial=1,
          unsigned command=100,unsigned pred=200,unsigned validation=300) {
 PicaMetalSubmissionQueue::Seal(*w,q,serial,Key(command),Key(pred),Key(validation));
}
std::vector<MetalGuestWrite> Pieces(const std::vector<W>& roots,unsigned count=12) {
 std::vector<MetalGuestWrite> out;
 for(unsigned i=0;i<count;++i)out.push_back({128+16*i,136+16*i,roots[i%roots.size()]});
 return out;
}
void Publish(MetalGuestAuthority& a,const std::vector<MetalGuestWrite>& pieces,
             const std::vector<W>& roots) {
 a.Publish(pieces);for(auto& w:roots)w->Reset();
}
void Exact(const std::vector<MetalGuestWrite>& got,const std::vector<MetalGuestWrite>& expected) {
 assert(got.size()==expected.size());
 for(unsigned i=0;i<got.size();++i)assert(got[i].begin==expected[i].begin &&
     got[i].end==expected[i].end && got[i].writer==expected[i].writer);
}
template<class F> void Throws(F f){bool threw=false;try{f();}catch(const std::exception&){threw=true;}assert(threw);}
int main(int argc,char** argv){
 assert(argc==3);const bool on=std::string(argv[1])=="1" && std::string(argv[2])=="1";
 assert(setenv("CARA_METAL_NATIVE_SEGMENTS_LEDGER",argv[1],1)==0);
 assert(setenv("CARA_NATIVE_DIAGNOSTICS",argv[2],1)==0);
 for(auto n:{"CARA_METAL_NATIVE_PUBLISH_LEDGER","CARA_METAL_REUSE_SCAN_STATUS",
   "CARA_METAL_REUSE_PUBLICATION_COVERAGE","CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS",
   "CARA_METAL_AUTHORITY_PAGE_FILTER","CARA_METAL_REPLACE_BOUND_REUSE"})unsetenv(n);
 const auto q=std::make_shared<const std::uint8_t>(0),other=std::make_shared<const std::uint8_t>(0);
 // Complete and Pending: same exact clipped intervals/gaps/refs, every Covers.
 for(bool pending:{false,true}){
  auto w=std::make_shared<Writer>();Seal(w,q);auto pieces=Pieces({w});MetalGuestAuthority a;
  Publish(a,pieces,{w});w->pending=pending;
  auto expected=pieces;expected.front().begin=130;expected.back().end=310;
  const auto got=a.NativeSegments(130,310);Exact(got,expected);
  assert(w->covers==12 && w->statuses==(on?2u:12u) && w->exports==0);
  // No cross-call cached Pending/success: failure is caught afresh next call.
  w->state->failed=true;w->Reset();Throws([&]{a.NativeSegments(130,310);});
  assert(w->statuses==1 && w->covers==(on?0u:1u));
 }
 // Same Status graph, different writer/ranges: only representative Status reused.
 {auto a=std::make_shared<Writer>(),b=std::make_shared<Writer>();b->state=a->state;
  Seal(a,q);Seal(b,q);auto pieces=Pieces({a,b});MetalGuestAuthority owner;Publish(owner,pieces,{a,b});
  Exact(owner.NativeSegments(128,312),pieces);assert(a->covers==6 && b->covers==6);
  assert(a->statuses==(on?2u:6u) && b->statuses==(on?0u:6u));}
 // Different immutable graph pointers must remain distinct despite same serial.
 for(unsigned field:{0u,1u}){
  auto a=std::make_shared<Writer>(),b=std::make_shared<Writer>();Seal(a,q);
  Seal(b,q,1,100,field==0?201:200,field==1?301:300);
  auto pieces=Pieces({a,b});MetalGuestAuthority owner;Publish(owner,pieces,{a,b});
  Exact(owner.NativeSegments(128,312),pieces);assert(a->statuses==(on?2u:6u)&&b->statuses==(on?2u:6u));
 }
 // Pending becomes terminal failed during literal checks. No partial result escapes.
 {auto w=std::make_shared<Writer>();Seal(w,q);auto pieces=Pieces({w});MetalGuestAuthority a;
  Publish(a,pieces,{w});w->pending=true;w->fail_cover=6;
  Throws([&]{a.NativeSegments(128,312);});assert(w->covers==(on?12u:6u)&&w->statuses==(on?2u:6u));}
 // Every Covers remains mandatory, even with valid sealed graph.
 {auto w=std::make_shared<Writer>();Seal(w,q);auto pieces=Pieces({w});MetalGuestAuthority a;
  Publish(a,pieces,{w});w->bad_cover=6;Throws([&]{a.NativeSegments(128,312);});
  assert(w->covers==6 && w->statuses==(on?1u:5u));}
 // Generic transient callback: an initial/final-only generic optimization would miss it.
 {auto w=std::make_shared<Writer>();auto pieces=Pieces({w});MetalGuestAuthority a;Publish(a,pieces,{w});
  w->callback=[&](unsigned n){if(n==2)w->state->failed=true;if(n==3)w->state->failed=false;};
  Throws([&]{a.NativeSegments(128,312);});assert(w->covers==2&&w->statuses==2);}
 // Mixed callback flips an earlier native root; ENTIRE original loop must survive.
 {auto a=std::make_shared<Writer>(),b=std::make_shared<Writer>();Seal(a,q);
  auto pieces=Pieces({a,b});MetalGuestAuthority owner;Publish(owner,pieces,{a,b});
  b->callback=[&](unsigned){a->state->failed=true;};Throws([&]{owner.NativeSegments(128,312);});
  assert(a->covers==2&&a->statuses==2&&b->covers==1&&b->statuses==1);}
 // Unsealed/cross-queue/self-mismatch and 33 graph metadata overflow => whole fallback.
 for(unsigned mode=0;mode<4;++mode){
  std::vector<W> roots;unsigned count=mode==3?132:12;
  for(unsigned i=0;i<(mode==3?33u:2u);++i){auto w=std::make_shared<Writer>();
   if(mode!=0)Seal(w,mode==1&&i==1?other:q,i+1,100+i);
   if(mode==2&&i==1)PicaMetalSubmissionQueue::Seal(*w,q,2,Key(101),nullptr,nullptr,Key(999));
   roots.push_back(w);}
  auto pieces=Pieces(roots,count);MetalGuestAuthority owner;Publish(owner,pieces,roots);
  Exact(owner.NativeSegments(128,128+16*(count-1)+8),pieces);
  unsigned calls=0,covers=0;for(auto&w:roots){calls+=w->statuses;covers+=w->covers;}assert(calls==count&&covers==count);
 }
 // Few ranges: no extra two-sweep work. Empty/range/fault guards unchanged.
 {auto w=std::make_shared<Writer>();Seal(w,q);auto pieces=Pieces({w},2);MetalGuestAuthority a;Publish(a,pieces,{w});
  Exact(a.NativeSegments(128,152),pieces);assert(w->statuses==2&&w->covers==2);w->Reset();
  assert(a.NativeSegments(136,144).empty()&&a.NativeSegments(128,128).empty());assert(w->statuses==0&&w->covers==0);
  Throws([&]{a.NativeSegments(140,128);});a.RejectSubmittedWrites();Throws([&]{a.NativeSegments(128,128);});}
 std::printf("PASS ACTUAL NativeSegments flag=%s diagnostics=%s: SYNTHETIC sealed graph/literal/clipping/gap/pending/failure/generic/mixed/overflow guards\n",argv[1],argv[2]);
}
