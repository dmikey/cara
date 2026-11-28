#include "video_core/renderer_metal/pica_metal_guest_authority.h"
#include <cassert>
#include <cstdlib>
#include <random>
#include <iostream>
using namespace Cara;
struct W final:MetalGuestWriter {
 mutable unsigned statuses=0,covers=0;bool bad=false;
 MetalGuestWriteStatus Status()const override{++statuses;return bad?MetalGuestWriteStatus::Failed:MetalGuestWriteStatus::Complete;}
 bool Covers(PAddr a,PAddr b)const override{++covers;return a<b;}
 bool ExportGuestBytes(PAddr a,PAddr b,std::span<u8> out)const override{if(out.size()!=b-a)return false;std::fill(out.begin(),out.end(),91);return true;}
};
int main(int argc,char**argv){
 assert(argc==2);const bool on=std::atoi(argv[1]);setenv("CARA_METAL_AUTHORITY_PAGE_FILTER",on?"1":"0",1);setenv("CARA_METAL_REUSE_SCAN_STATUS","0",1);setenv("CARA_METAL_REPLACE_BOUND_REUSE","0",1);setenv("CARA_METAL_REUSE_PUBLICATION_COVERAGE","1",1);
 // The pure filter may only prove zero on pages never touched in its lifetime.
 MetalAuthorityPageFilter f;assert(!f.NeverPublished(1,1)&&!f.NeverPublished(2,1));
 f.Published(4095,4097);assert(!f.NeverPublished(0,1)&&!f.NeverPublished(8191,8192));assert(f.NeverPublished(8192,8193));
 f.Published(262143,262145);assert(!f.NeverPublished(262142,262144)&&!f.NeverPublished(262144,262146));assert(!f.NeverPublished(262140,262150));
 f.Published(0xfffff000u,0xffffffffu);assert(!f.NeverPublished(0xfffffffeu,0xffffffffu));
 std::mt19937 rng(0x33CA);
 std::vector<bool> touched(1u<<20,false);
 MetalAuthorityPageFilter model_filter;
 for(unsigned k=0;k<8000;++k){PAddr a=rng(),len=1+rng()%8192;PAddr b=a>0xffffffffu-len?0xffffffffu:a+len;if(a>=b)continue;model_filter.Published(a,b);for(auto p=a>>12;p<=((b-1)>>12);++p)touched[p]=true;
  for(unsigned j=0;j<4;++j){PAddr x=rng(),end=x>0xffffefffu?0xffffffffu:x+4096;if(x>=end)continue;if(model_filter.NeverPublished(x,end))for(auto p=x>>12;p<=((end-1)>>12);++p)assert(!touched[p]);}}
 MetalGuestAuthority a;auto w=std::make_shared<W>();
 // A write on one byte makes the entire page conservative. CPU invalidation
 // cannot turn an ever-written page back into a zero proof.
 const std::array writes{MetalGuestWrite{0x18000100,0x18000120,w},MetalGuestWrite{0x20003fff,0x20004001,w}};a.Publish(writes);assert(w->statuses==2);
 auto got=a.NativeSegments(0x18000000,0x18001000);assert(got.size()==1&&got[0].begin==0x18000100&&got[0].end==0x18000120);assert(w->statuses==3);
 auto empty=a.NativeSegments(0x20010000,0x20012000);assert(empty.empty()&&w->statuses==3);
 got=a.NativeSegments(0x20003fff,0x20004001);assert(got.size()==1&&got[0].writer==w&&w->statuses==4);
 a.Invalidate(0x18000108,0x18000118);got=a.NativeSegments(0x18000100,0x18000120);assert(got.size()==2&&got[0].end==0x18000108&&got[1].begin==0x18000118);
 // Original RAM callback still reads every requested byte on a proven-empty page.
 unsigned calls=0,bytes=0;std::array<u8,64> out{};assert(a.ReadIntoScratch(0x21000001,out,[&](PAddr start,std::span<u8> dst){assert(start==0x21000001);++calls;bytes+=dst.size();std::fill(dst.begin(),dst.end(),37);return true;}));assert(calls==1&&bytes==64&&std::all_of(out.begin(),out.end(),[](auto x){return x==37;}));
 // On-owned read still checks producer failure and cannot use the hint.
 w->bad=true;bool failed=false;try{a.NativeSegments(0x20003fff,0x20004001);}catch(const std::runtime_error&){failed=true;}assert(failed);
 MetalGuestAuthority poisoned;failed=false;try{poisoned.Publish(writes);}catch(const std::runtime_error&){failed=true;}assert(failed);failed=false;try{poisoned.NativeSegments(0x21000000,0x21001000);}catch(const std::runtime_error&){failed=true;}assert(failed);
 // Empty ranges and reversed ranges retain their original distinction.
 assert(a.NativeSegments(4,4).empty());failed=false;try{a.NativeSegments(9,8);}catch(const std::invalid_argument&){failed=true;}assert(failed);
 std::cout<<"PASS pagefilter="<<on<<" 8000 history/model operations; page/word/max boundaries, lifetime/no-clear, partial owners, all statuses, failure poison and full current RAM callback\n";
}
