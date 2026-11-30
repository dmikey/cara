#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <random>
#include <stdexcept>
#include <vector>
#include "gl_shared_vertex_shadow.h"
#include "gl_vertex_upload_order_reuse.h"
using Bytes=std::vector<u8>;
static void need(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
namespace OpenGL {
// Fixture stands in for the SAME production friend owner, never an alternate
// public proof issuer. It checks its write recipe independently before minting.
class RasterizerOpenGL {
public:
 static void Mint(OwnedZeroTailProof& p,const Bytes& b,size_t tail,uint64_t gen){
  need(tail<=b.size(),"fixture malformed write recipe");
  for(size_t i=tail;i<b.size();++i)need(b[i]==0,"fixture nonzero suffix");
  p.Bind(b.data(),b.size(),tail,gen);
 }
 static void Invalid(OwnedZeroTailProof&p,const Bytes&b,size_t tail,uint64_t gen){p.Bind(b.data(),b.size(),tail,gen);}
 static void Reset(OwnedZeroTailProof&p){p.Reset();}
 static void Assign(SharedVertexShadow&s,const Bytes&b,const OwnedZeroTailProof&p,uint64_t gen){s.AssignMaterializedZeroTail(b.data(),b.data()+b.size(),p,gen);}
 static void Invalidate(SharedVertexShadow&s){s.InvalidateZeroTail();}
};
}
using namespace OpenGL;
using namespace OpenGL::IOSVertexUploadOrderReuse;
struct Entry{SharedVertexShadow input_shadow;IndexPayloadReuse::Shadow index_shadow;bool eligible=true;};
static bool exact(const auto&shadow,const void*p,size_t n){
 if(!n||shadow.size()!=n)return false;const auto*b=static_cast<const u8*>(p);
 for(size_t i=0;i<n;++i)if(shadow.data()[i]!=b[i])return false;return true;
}
static Result oracle(const std::vector<Entry>&pool,size_t first,size_t look,const Bytes&input,const std::vector<u16>&ix){
 Result r;r.selected=first;if(first>=pool.size())return r;
 const auto check=[&](size_t i){if(!pool[i].eligible)return false;
  const bool a=exact(pool[i].input_shadow,input.data(),input.size());
  const bool b=(i==first||a)&&exact(pool[i].index_shadow,ix.data(),ix.size()*2);
  if(i==first){r.input_equal=a;r.index_equal=b;}
  if(!a||!b)return false;r.selected=i;r.input_equal=r.index_equal=true;return true;};
 if(check(first))return r;for(size_t i=1;i<=std::min(look,pool.size()-first-1);++i)if(check(first+i))break;return r;
}
static void same(const Result&a,const Result&b){need(a.selected==b.selected&&a.input_equal==b.input_equal&&a.index_equal==b.index_equal,"selection differs from independent full-byte oracle");}
static Entry entry(const Bytes&b,size_t tail,const std::vector<u16>&ix,bool certified){
 Entry e;if(certified){OwnedZeroTailProof p;RasterizerOpenGL::Mint(p,b,tail,7);RasterizerOpenGL::Assign(e.input_shadow,b,p,7);}
 else e.input_shadow.assign(b.data(),b.data()+b.size());
 e.index_shadow.assign(reinterpret_cast<const u8*>(ix.data()),reinterpret_cast<const u8*>(ix.data())+ix.size()*2);return e;
}
struct ThrowIt{
 using value_type=u8;using difference_type=ptrdiff_t;using pointer=const u8*;using reference=u8;using iterator_category=std::input_iterator_tag;
 int pos;u8 operator*()const{throw std::runtime_error("fixture iterator failure");}ThrowIt&operator++(){++pos;return*this;}bool operator==(const ThrowIt&o)const{return pos==o.pos;}bool operator!=(const ThrowIt&o)const{return!(*this==o);}
};
int main(int argc,char**argv){
 const bool trace=!(argc>1&&std::string(argv[1])=="quiet");
 setenv("CARA_PACKED_ZERO_TAIL_VERIFY",trace?"1":"0",1);
 setenv("CARA_PACKED_ZERO_TAIL_TRACE",trace?"1":"0",1);
 std::mt19937 rng(0x1337);uint64_t cases=0;
 for(int ncase=0;ncase<2000;++ncase){
  size_t n=1+rng()%4096,tail=rng()%(n+1);Bytes input(n,0);for(size_t j=0;j<tail;++j)input[j]=u8(rng());
  std::vector<u16> ix(1+rng()%64);for(auto&v:ix)v=u16(rng());
  OwnedZeroTailProof proof;RasterizerOpenGL::Mint(proof,input,tail,11);
  std::vector<Entry> pool;size_t count=1+rng()%8;
  for(size_t i=0;i<count;++i){Bytes b=input;size_t prior=tail;
   switch(rng()%5){case 0:break;case 1:if(n)b[rng()%n]^=1;prior=n;break;case 2:b.resize(n+1);prior=b.size();break;case 3:prior=n;break;default:break;}
   auto indices=ix;if(rng()%3==0)indices[0]^=1;pool.push_back(entry(b,prior,indices,rng()%2));pool.back().eligible=rng()%6!=0;
  }
  size_t first=rng()%(count+1),look=rng()%5;auto eligible=[](const Entry&e){return e.eligible;};
  auto expected=oracle(pool,first,look,input,ix);
  same(expected,Find(pool,first,look,input.data(),input.size(),ix.data(),ix.size()*2,eligible,&proof,11));
  same(expected,Find(pool,first,look,input.data(),input.size(),ix.data(),ix.size()*2,eligible,&proof,12));
  same(expected,Find(pool,first,look,input.data(),input.size(),ix.data(),ix.size()*2,eligible));
  same(expected,FindWithIndexIdentity(pool,first,look,input.data(),input.size(),ix.data(),ix.size()*2,eligible,{},false,&proof,11));
  same(expected,FindWithInputSelfEquality(pool,first,look,input.data(),input.size(),ix.data(),ix.size()*2,eligible));
  cases+=5;
 }
 Bytes data(128,0);data[0]=19;OwnedZeroTailProof proof;RasterizerOpenGL::Mint(proof,data,8,20);
 SharedVertexShadow shadow;RasterizerOpenGL::Assign(shadow,data,proof,20);size_t begin=0;need(shadow.ZeroTail(begin)&&begin==8,"resident certificate missing");
 auto lease=shadow.CaptureLease();need(lease&&lease->at(0)==19,"lease bytes");
 SharedVertexShadow moved(std::move(shadow));need(!shadow.ZeroTail(begin)&&moved.ZeroTail(begin),"move certificate");
 SharedVertexShadow other;other.assign(data.data(),data.data()+data.size());swap(moved,other);need(!moved.ZeroTail(begin)&&other.ZeroTail(begin),"swap certificate");
 other.assign(data.data(),data.data()+data.size());need(!other.ZeroTail(begin),"assign did not revoke");
 RasterizerOpenGL::Assign(other,data,proof,20);other.assign(other.data(),other.data()+other.size());need(!other.ZeroTail(begin),"selfassign did not revoke");
 RasterizerOpenGL::Assign(other,data,proof,20);try{other.assign(ThrowIt{0},ThrowIt{1});need(false,"iterator should throw");}catch(const std::runtime_error&){}need(!other.ZeroTail(begin),"exception left proof");
 RasterizerOpenGL::Assign(other,data,proof,20);RasterizerOpenGL::Invalidate(other);need(!other.ZeroTail(begin),"explicit invalidation");
 RasterizerOpenGL::Assign(other,data,proof,20);other.clear();need(!other.ZeroTail(begin)&&lease->at(0)==19,"clear changed lease/cert");
 SharedVertexShadow assignment;RasterizerOpenGL::Assign(assignment,data,proof,20);moved=std::move(assignment);need(!assignment.ZeroTail(begin)&&moved.ZeroTail(begin),"moveassign certificate");
 RasterizerOpenGL::Reset(proof);size_t full=0;need(EqualOwnedInput(moved,data.data(),data.size(),full,true,&proof,20),"reset full fallback");
 OwnedZeroTailProof bad;RasterizerOpenGL::Invalid(bad,data,data.size()+1,20);need(!bad.Query(data.data(),data.size(),20,begin),"out-of-range proof accepted");
 RasterizerOpenGL::Invalid(bad,data,0,0);need(!bad.Query(data.data(),data.size(),0,begin),"zero generation accepted");
 Bytes zeros(128,0);OwnedZeroTailProof zero;RasterizerOpenGL::Mint(zero,zeros,0,22);SharedVertexShadow z;RasterizerOpenGL::Assign(z,zeros,zero,22);full=0;need(EqualOwnedInput(z,zeros.data(),zeros.size(),full,true,&zero,22),"zero offset validity");
 Bytes distinct=zeros;distinct[127]=1;full=0;need(!EqualOwnedInput(z,distinct.data(),distinct.size(),full,true,&zero,22),"different pointer accepted");
 // Valid index-identity path and original input-self-equality both retain decisions.
 std::vector<u16> ix{1,2,3};std::vector<Entry> pool;pool.push_back(entry(zeros,0,ix,true));pool[0].index_shadow.CommitIdentity({51,7});
 auto eligible=[](const Entry&e){return e.eligible;};auto expected=oracle(pool,0,0,zeros,ix);
 same(expected,FindWithIndexIdentity(pool,0,0,zeros.data(),zeros.size(),ix.data(),ix.size()*2,eligible,{51,7},false,&zero,22));
 same(expected,FindWithIndexIdentity(pool,0,0,zeros.data(),zeros.size(),ix.data(),ix.size()*2,eligible,{51,7},true,&zero,22));
 if(trace)need(zero_tail_counters.shortened>0&&zero_tail_counters.verified==zero_tail_counters.shortened&&zero_tail_counters.avoided_bytes>0,"no real shortened oracle coverage");
 else need(zero_tail_counters.shortened==0&&zero_tail_counters.verified==0&&zero_tail_counters.avoided_bytes==0&&zero_tail_counters.edge_rejects==0&&!zero_tail_counters.saturated,"trace0 modified diagnostics");
 const auto real_counts=zero_tail_counters;
 if(trace){
 zero_tail_counters.shortened=zero_tail_counters.verified=zero_tail_counters.avoided_bytes=std::numeric_limits<uint64_t>::max();
 full=0;need(EqualOwnedInput(z,zeros.data(),zeros.size(),full,true,&zero,22),"counter overflow changed equality");
 need(zero_tail_counters.saturated&&zero_tail_counters.shortened==std::numeric_limits<uint64_t>::max()&&zero_tail_counters.verified==std::numeric_limits<uint64_t>::max()&&zero_tail_counters.avoided_bytes==std::numeric_limits<uint64_t>::max(),"counters wrapped");
 Bytes changed=zeros;changed[0]=1;OwnedZeroTailProof changed_proof;RasterizerOpenGL::Mint(changed_proof,changed,1,23);
 zero_tail_counters.edge_rejects=std::numeric_limits<uint64_t>::max();full=0;
 need(!EqualOwnedInput(z,changed.data(),changed.size(),full,true,&changed_proof,23)&&zero_tail_counters.edge_rejects==std::numeric_limits<uint64_t>::max(),"edge counter overflow changed rejection");
 }
 std::cout<<"OWNED_ZERO_TAIL_ORACLE_PASS cases="<<cases<<" shortened="<<real_counts.shortened<<" verified="<<real_counts.verified<<" avoided_requested_bytes="<<real_counts.avoided_bytes<<" trace="<<trace<<" counters_unchanged_or_verified=PASS saturation_edges="<<(trace?"PASS":"SKIPPED_TRACE0")<<"\n";
}
