// SOURCE ONLY. Tests the ACTUAL portable production helper, with synthetic roots.
#include <cassert>
#include <cstdio>
#include <vector>
#include "video_core/renderer_metal/pica_metal_native_dependency_proof.h"
using namespace Cara;
struct Root { NativePublicationProof proof; bool failed=false;unsigned status_calls=0; };
const NativePublicationProof* Get(const Root* r) {
    return r->proof.self==r?&r->proof:nullptr;
}
void Seal(Root& r,const std::shared_ptr<const std::uint8_t>& queue,std::uint64_t serial) {
    r.proof={queue,serial,&r,&r}; // SYNTHETIC facts: cannot mint real private base seals.
}
bool Collect(const std::vector<const Root*>& writes,std::array<const Root*,32>& roots,std::size_t& count) {
    return CollectNativePublishRoots<Root>(writes.size(),roots,count,
        [&](std::size_t i){return writes[i];},Get);
}
int main() {
    const auto q=std::make_shared<const std::uint8_t>(0),other=std::make_shared<const std::uint8_t>(0);
    Root a,b;Seal(a,q,1);Seal(b,q,2);
    std::array<const Root*,32> roots{};std::size_t count=0;
    std::vector<const Root*> writes(416,&a);
    assert(Collect(writes,roots,count)&&count==1&&roots[0]==&a);
    // Exact initial/final status transaction: terminal error during pure range
    // checks is detected before map authority mutation. No Pending memoization.
    unsigned mutations=0;
    auto status=[](Root& r){++r.status_calls;return !r.failed;};
    assert(status(a));for(unsigned i=0;i<416;++i)if(i==205)a.failed=true;
    if(status(a))++mutations;
    assert(mutations==0&&a.status_calls==2&&a.failed);
    // Generic/mixed root means WHOLE original path; no prescan callback runs.
    Root generic;writes={&a,&generic,&a};unsigned generic_callbacks=0;
    assert(!Collect(writes,roots,count));assert(generic_callbacks==0);
    // Real fallback must stop at failed first root, before generic callback.
    for(const auto* r:writes) {if(r->failed)break;if(r==&generic)++generic_callbacks;}
    assert(generic_callbacks==0);
    Root same_graph;Seal(same_graph,q,1);same_graph.proof.command=a.proof.command;
    writes={&a,&same_graph};assert(Collect(writes,roots,count)&&count==1);
    same_graph.proof.predecessors=&same_graph;
    assert(Collect(writes,roots,count)&&count==2); // different exact predecessor snapshot
    same_graph.proof.predecessors=nullptr;same_graph.proof.validation=&same_graph;
    assert(Collect(writes,roots,count)&&count==2); // different exact writer receipt
    same_graph.proof.validation=nullptr;same_graph.proof.receipt=&same_graph;
    assert(Collect(writes,roots,count)&&count==1); // queue ticket identity is a separate seal check
    Root copied=a;writes={&copied};assert(!Collect(writes,roots,count)); // self binding
    Seal(b,other,2);writes={&a,&b};assert(!Collect(writes,roots,count)); // queue identity
    Seal(b,q,0);writes={&b};assert(!Collect(writes,roots,count)); // invalid serial
    Seal(b,q,2);b.proof.command=nullptr;assert(!Collect(writes,roots,count));
    writes={nullptr};assert(!Collect(writes,roots,count));
    std::array<Root,33> many{};writes.clear();for(unsigned i=0;i<many.size();++i) {
        Seal(many[i],q,i+1);writes.push_back(&many[i]);
    }
    assert(!Collect(writes,roots,count)); // unique admission overflow, no guest-work cap
    writes.clear();assert(!Collect(writes,roots,count));
    NativeDependencySummary empty;assert(!NativeSummaryFits(empty,q,2,false));
    empty.valid=true;assert(NativeSummaryFits(empty,q,2,true)); // genuinely no source edges
    NativeDependencySummary same{q,2,true};
    assert(NativeSummaryFits(same,q,2,false)); // Fill lease equal own predecessor serial
    assert(!NativeSummaryFits(same,q,2,true)); // receipt sources must be prior
    assert(NativeSummaryFits(same,q,3,true));
    assert(!NativeSummaryFits(same,other,3,true));
    same.valid=false;assert(!NativeSummaryFits(same,q,3,true)); // unsealed/unknown closure
    same={nullptr,2,true};assert(!NativeSummaryFits(same,q,3,true));
    std::puts("PASS actual portable native Publish proof helpers; synthetic roots, no Metal/factory/native proof");
}
