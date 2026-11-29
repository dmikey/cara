// SOURCE ONLY. Links ACTUAL pica_metal_guest_authority.cpp; no Metal context.
// Every writer/state/proof injected here is SYNTHETIC. This Queue-named friend
// shim exists only in this test TU; the real Queue header is NOT included.
#ifdef NDEBUG
#error This correctness fixture requires assertions enabled
#endif
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
namespace Cara {
class PicaMetalSubmissionQueue {
public:
    static void Inject(const MetalGuestWriter& writer,
        const std::shared_ptr<const std::uint8_t>& queue,std::uint64_t serial,
        const void* command,const void* predecessors=nullptr,const void* validation=nullptr) {
        writer.native_publish_proof={queue,serial,command,&writer,nullptr,predecessors,validation};
    }
};
}
using namespace Cara;
struct Failure { bool failed=false; };
struct Root final:MetalGuestWriter {
    std::shared_ptr<Failure> failure=std::make_shared<Failure>();
    mutable unsigned statuses=0,covers=0,callbacks=0;
    unsigned fail_at_cover=0;
    bool generic_callback=false;
    MetalGuestWriteStatus Status()const override {
        ++statuses;return failure->failed?MetalGuestWriteStatus::Failed:
            fail_at_cover?MetalGuestWriteStatus::Pending:MetalGuestWriteStatus::Complete;
    }
    bool Covers(PAddr begin,PAddr end)const override {
        ++covers;if(generic_callback)++callbacks;
        if(fail_at_cover && covers==fail_at_cover)failure->failed=true; // synthetic asynchronous failure
        return begin>=128 && begin<end && end<=16384;
    }
    bool ExportGuestBytes(PAddr,PAddr,std::span<u8>)const override {
        assert(false && "No export is permitted in this CPU fixture");return false;
    }
};
using RootPtr=std::shared_ptr<Root>;
const void* Key(std::uintptr_t value){return reinterpret_cast<const void*>(value);}
void Inject(const RootPtr& root,const std::shared_ptr<const std::uint8_t>& queue,
            unsigned serial=1,std::uintptr_t command=0x111,std::uintptr_t predecessors=0x222,
            std::uintptr_t validation=0) {
    PicaMetalSubmissionQueue::Inject(*root,queue,serial,Key(command),Key(predecessors),Key(validation));
}
std::vector<MetalGuestWrite> Writes(const std::vector<RootPtr>& roots,unsigned count=416) {
    std::vector<MetalGuestWrite> writes;
    for(unsigned i=0;i<count;++i)writes.push_back({128+i*8,132+i*8,roots[i%roots.size()]});
    return writes;
}
void RequirePoisoned(MetalGuestAuthority& authority) {
    bool threw=false;try {authority.NativeSegments(128,132);}catch(...) {threw=true;}
    assert(threw);
}
void FailureCase(const RootPtr& root,std::vector<MetalGuestWrite> writes,
                 unsigned expected_covers,unsigned expected_statuses) {
    MetalGuestAuthority authority;const auto before=root.use_count();bool threw=false;
    try {authority.Publish(writes);}catch(...) {threw=true;}
    assert(threw && root.use_count()==before); // no ownership retained by failed map mutation
    assert(root->covers==expected_covers && root->statuses==expected_statuses);
    RequirePoisoned(authority);
}
int main(int argc,char** argv) {
    assert(argc==2 && (std::string(argv[1])=="0"||std::string(argv[1])=="1"));
    const bool on=std::string(argv[1])=="1";
    assert(setenv("CARA_METAL_NATIVE_PUBLISH_LEDGER",argv[1],1)==0);
    unsetenv("CARA_METAL_REUSE_PUBLICATION_COVERAGE");
    unsetenv("CARA_METAL_REUSE_OWNERSHIP_PUBLICATIONS");
    unsetenv("CARA_METAL_AUTHORITY_PAGE_FILTER");
    unsetenv("CARA_METAL_REPLACE_BOUND_REUSE");
    const auto queue=std::make_shared<const std::uint8_t>(0),other=std::make_shared<const std::uint8_t>(0);
    {auto root=std::make_shared<Root>();Inject(root,queue);auto writes=Writes({root});
     MetalGuestAuthority authority;authority.Publish(writes);
     assert(root->covers==416 && root->statuses==(on?2u:416u));}
    {auto root=std::make_shared<Root>();Inject(root,queue);root->fail_at_cover=205;
     FailureCase(root,Writes({root}),on?416:205,on?2:205);}
    {auto root=std::make_shared<Root>();Inject(root,queue);root->failure->failed=true;
     FailureCase(root,Writes({root}),on?0:1,1);}
    {auto a=std::make_shared<Root>(),b=std::make_shared<Root>();Inject(a,queue);Inject(b,queue);
     b->failure=a->failure;auto writes=Writes({a,b});MetalGuestAuthority authority;authority.Publish(writes);
     assert(a->covers==208 && b->covers==208);
     assert(a->statuses==(on?2u:208u)&&b->statuses==(on?0u:208u));}
    {auto a=std::make_shared<Root>(),b=std::make_shared<Root>();Inject(a,queue);Inject(b,queue,1,0x111,0x223);
     auto writes=Writes({a,b});MetalGuestAuthority authority;authority.Publish(writes);
     assert(a->covers==208 && b->covers==208 && a->statuses==(on?2u:208u)&&b->statuses==(on?2u:208u));}
    {auto a=std::make_shared<Root>(),b=std::make_shared<Root>();Inject(a,queue);Inject(b,queue,1,0x111,0x222,0x333);
     auto writes=Writes({a,b});MetalGuestAuthority authority;authority.Publish(writes);
     assert(a->covers+b->covers==416 && a->statuses+b->statuses==(on?4u:416u));}
    {auto root=std::make_shared<Root>();auto writes=Writes({root});MetalGuestAuthority authority;authority.Publish(writes);
     assert(root->covers==416 && root->statuses==416);} // unknown writer: whole fallback
    {auto a=std::make_shared<Root>(),b=std::make_shared<Root>();Inject(a,queue);Inject(b,other);
     auto writes=Writes({a,b});MetalGuestAuthority authority;authority.Publish(writes);
     assert(a->statuses+b->statuses==416 && a->covers+b->covers==416);}
    {auto native=std::make_shared<Root>(),generic=std::make_shared<Root>();Inject(native,queue);
     native->fail_at_cover=1;generic->generic_callback=true;
     auto writes=Writes({native,generic},4);MetalGuestAuthority authority;
     const auto before=native.use_count();bool threw=false;try{authority.Publish(writes);}catch(...){threw=true;}
     assert(threw && native.use_count()==before && native->statuses==1 && native->covers==1 && generic->callbacks==0);
     RequirePoisoned(authority);}
    {std::vector<RootPtr> roots;for(unsigned i=0;i<33;++i) {
       auto root=std::make_shared<Root>();Inject(root,queue,i+1,0x400+i,0);roots.push_back(root);
     }
     auto writes=Writes(roots,132);MetalGuestAuthority authority;authority.Publish(writes);
     unsigned statuses=0,covers=0;for(const auto& root:roots){statuses+=root->statuses;covers+=root->covers;}
     assert(statuses==132 && covers==132);} // metadata overflow preserves original checks
    {auto root=std::make_shared<Root>();Inject(root,queue);auto writes=Writes({root},1);
     MetalGuestAuthority authority;authority.Publish(writes);assert(root->statuses==1&&root->covers==1);}
    {auto root=std::make_shared<Root>();Inject(root,queue);auto writes=Writes({root});writes[199].end=writes[199].begin;
     FailureCase(root,std::move(writes),199,on?1:199);}
    std::printf("PASS ACTUAL Authority.Publish policy=%u: SYNTHETIC seals; range/error/poison/mixed/group/fallback guards\n",unsigned(on));
}
