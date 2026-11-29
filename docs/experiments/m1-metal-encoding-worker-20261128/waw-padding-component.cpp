// SOURCE ONLY: not compiled or run. New actual production helper only.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>
#include <algorithm>
#include "video_core/renderer_metal/pica_metal_copy_batch_proof.h"
using namespace Cara::CopyBatchProof;
Rows Make(std::uint32_t begin,std::uint32_t width,std::uint32_t stride,std::uint32_t count) {
    const auto end=std::uint64_t(begin)+std::uint64_t(count-1)*stride+width;
    assert(width&&count&&end<=0xffffffffull);
    return {{begin,std::uint32_t(end)},width,stride,count};
}
bool ByteSetDisjoint(const Rows& a,const Rows& b) {
    const auto base=std::min(a.footprint.begin,b.footprint.begin);
    const auto end=std::max(a.footprint.end,b.footprint.end);
    assert(std::uint64_t(end)-base<=524288);
    std::vector<bool> x(std::uint64_t(end)-base),y(x.size());
    auto fill=[&](const Rows& r,std::vector<bool>& bits) {
        for(unsigned row=0;row<r.count;++row)for(unsigned byte=0;byte<r.width_bytes;++byte)
            bits[std::uint64_t(r.footprint.begin)-base+std::uint64_t(row)*r.stride_bytes+byte]=true;
    };
    fill(a,x);fill(b,y);
    for(std::size_t i=0;i<x.size();++i)if(x[i]&&y[i])return false;
    return true;
}
void Check(const Rows& a,const Rows& b) {
    const auto truth=ByteSetDisjoint(a,b);
    assert(EqualStridePayloadDisjoint(a,b)==truth);
    assert(EqualStridePayloadDisjoint(b,a)==truth);
}
int main() {
    Check(Make(402653184,32,512,416),Make(402653216,480,512,416));
    assert(EqualStridePayloadDisjoint(Make(402653184,32,512,416),Make(402653216,480,512,416)));
    Check(Make(8,16,512,416),Make(8+300*512,16,512,3));
    Check(Make(8,16,512,2),Make(8+2*512,16,512,416));
    Check(Make(8,32,512,416),Make(39,480,512,3));
    Check(Make(8,32,512,416),Make(40,480,512,3));
    Check(Make(8,32,512,416),Make(41,480,512,3));
    Check(Make(8,8,16,1),Make(17,8,16,416));
    Check(Make(8,8,16,2),Make(17,8,16,416));
    Check(Make(0xffffffffu-65535u,32,512,100),Make(0xffffffffu-65503u,480,512,100));
    for(unsigned stride=1;stride<=9;++stride)
      for(unsigned wa=1;wa<=stride;++wa)for(unsigned wb=1;wb<=stride;++wb)
       for(unsigned offset=0;offset<=2*stride;++offset)
        for(unsigned ca=1;ca<=4;++ca)for(unsigned cb=1;cb<=4;++cb)
          Check(Make(1,wa,stride,ca),Make(1+offset,wb,stride,cb));
    std::mt19937 rng(531416);
    for(unsigned n=0;n<500;++n) {
      const unsigned stride=2+rng()%127,wa=1+rng()%stride,wb=1+rng()%stride;
      Check(Make(1,wa,stride,1+rng()%416),Make(1+rng()%2048,wb,stride,1+rng()%416));
    }
    const auto a=Make(8,4,8,4);
    auto bad=a;bad.count=0;assert(!EqualStridePayloadDisjoint(a,bad));
    bad=a;bad.width_bytes=0;assert(!EqualStridePayloadDisjoint(a,bad));
    bad=a;bad.width_bytes=9;assert(!EqualStridePayloadDisjoint(a,bad));
    bad=a;bad.stride_bytes=0;assert(!EqualStridePayloadDisjoint(a,bad));
    bad=a;bad.footprint.end--;assert(!EqualStridePayloadDisjoint(a,bad));
    assert(!EqualStridePayloadDisjoint(a,Make(100,4,16,4))); // unequal stride declines
    assert(!EqualStridePayloadDisjoint(a,Rows{{8,16},1,0xffffffffu,0xffffffffu}));
    std::puts("PASS production equal-stride proof against independent byte sets; no engine/GPU proof");
}
