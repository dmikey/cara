// SPDX-License-Identifier: GPL-2.0-or-later
#include "video_core/renderer_metal/pica_metal_captured_vertex_input.h"
#include <iostream>
using namespace Cara;
int main(){try{
 std::vector<u8> constants(256,7);std::array<VertexCaptureRange,1> coverage{{{0,256}}};
 SinglePassVertexBuilder b(512,constants,coverage,{},true);auto original=b.Finish();if(!original)return 1;
 auto retained=std::move(*original);
 if(!original->Bytes().empty() || retained.Bytes().size()!=512)return 2;
 SinglePassVertexCache cache;auto t=cache.Begin(1);cache.Store(t,*original);
 if(cache.ResidentBudgetBytes()!=0 || cache.Candidate(t))return 3;
 SinglePassVertexBuilder fallback(512,constants,coverage,original,true);auto fresh=fallback.Finish();
 if(!fresh || fresh->Bytes().size()!=512 || fresh->Bytes().data()==retained.Bytes().data())return 4;
 if(std::memcmp(fresh->Bytes().data(),retained.Bytes().data(),512))return 5;
 std::cout<<"PASS moved proof guards=5\n";return 0;
}catch(...){return 6;}}
