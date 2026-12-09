// SPDX-License-Identifier: GPL-2.0-or-later
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_upload.h"
#include <iostream>
namespace VideoCore {u32 GetCurrentFrame(){return 1;}} // Synthetic component only.
using namespace Cara;
void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
int main(){@autoreleasepool{try{
 const auto device=MTLCreateSystemDefaultDevice();Check(device && [device.name isEqualToString:@"Apple M1"],"Physical M1 required");
 const auto queue=[device newCommandQueue];PicaMetalUploadArena arena(device,65536);
 std::vector<u8> constants(256),guest(3072);for(unsigned i=0;i<guest.size();++i)guest[i]=u8(i*37);
 const std::array<VertexCaptureRange,2> coverage{{{0,256},{512,3072}}};
 auto reader=[&](PAddr a,std::span<u8> out){Check(a==512 && out.size()==guest.size(),"Read extent/order changed");std::copy(guest.begin(),guest.end(),out.begin());return true;};
 SinglePassVertexBuilder first(4096,constants,coverage,{},true);Check(first.Range(512,coverage[1],reader,{}),"First capture failed");auto proof=first.Finish();Check(bool(proof),"No proof");
 const auto cpu=proof->Bytes().data();auto command=[queue commandBuffer];Check(arena.Begin(command),"Begin failed");
 const auto texture=arena.Copy2D(proof->Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&*proof);Check(texture!=nil,"Upload failed");
 Check(arena.Submit(),"Submit failed");[command waitUntilCompleted];Check(command.status==MTLCommandBufferStatusCompleted && !command.error,"GPU failure");
 Check(proof->Bytes().data()==cpu,"Original CPU output shadow replaced");
 unsigned probes=0;
 auto compare=[&](PAddr a,std::span<const u8> expected,std::vector<u8>& observed)->std::optional<bool>{
  Check(a==512 && expected.size()==guest.size(),"Comparison extent changed");
  Check(expected.data()==static_cast<const u8*>(texture.buffer.contents)+512,"Not shared immutable comparison backing");
  ++probes;observed=guest;return std::equal(guest.begin(),guest.end(),expected.begin());
 };
 auto hit=[&]{SinglePassVertexBuilder b(4096,constants,coverage,proof,true);Check(b.Range(512,coverage[1],reader,compare),"Hit failed");auto p=b.Finish();Check(p && p->Bytes().data()==cpu,"Hit proof/output changed");};
 hit();
 // Equal independent captures must share the canonical texture buffer, while
 // retaining separate CPU output shadows with unchanged proof semantics.
 SinglePassVertexBuilder other(4096,constants,coverage,{},true);Check(other.Range(512,coverage[1],reader,{}),"Other capture failed");auto duplicate=other.Finish();Check(bool(duplicate),"Other proof absent");
 command=[queue commandBuffer];Check(arena.Begin(command),"Duplicate Begin failed");Check(arena.Copy2D(duplicate->Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&*duplicate)==texture,"Equal data did not reuse immutable texture");Check(arena.Submit(),"Duplicate Submit failed");[command waitUntilCompleted];
 SinglePassVertexBuilder same(4096,constants,coverage,duplicate,true);Check(same.Range(512,coverage[1],reader,compare) && same.Finish().has_value(),"Duplicate comparison backing failed");
 // Changed current bytes must miss, preserve the earlier constants/padding,
 // and satisfy the independent full assembly oracle.
 guest[17]^=0x80;SinglePassVertexBuilder changed(4096,constants,coverage,proof,true);Check(changed.Range(512,coverage[1],reader,compare),"Changed range failed");auto updated=changed.Finish();Check(updated && updated->Bytes().data()!=cpu && std::memcmp(updated->Bytes().data()+512,guest.data(),guest.size())==0,"Changed current data not owned");guest[17]^=0x80;
 std::vector<std::byte> churn(proof->Bytes().begin(),proof->Bytes().end());
 for(unsigned i=0;i<420;++i){churn[0]=std::byte(i&255);churn[1]=std::byte(i>>8);churn[2]=std::byte{0xa5};command=[queue commandBuffer];Check(arena.Begin(command),"Churn Begin failed");Check(arena.Copy2D(churn,MTLPixelFormatRGBA32Uint,64,4,1024)!=nil,"Churn failed");Check(arena.Submit(),"Churn Submit failed");[command waitUntilCompleted];}
 hit();Check(probes==4,"Unexpected compare calls");
 command=[queue commandBuffer];const auto readback=[device newBufferWithLength:4096 options:MTLResourceStorageModeShared];const auto blit=[command blitCommandEncoder];[blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(64,4,1) toBuffer:readback destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:4096];[blit endEncoding];[command commit];[command waitUntilCompleted];Check(command.status==MTLCommandBufferStatusCompleted && !command.error && !std::memcmp(readback.contents,cpu,4096),"Retained buffer bytes changed");
 std::cout<<"PASS shared immutable comparison backing probes=4 duplicate=1 changed=1 churn=420 readbacks=1\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}}
