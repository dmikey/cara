// SPDX-License-Identifier: GPL-2.0-or-later
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_upload.h"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include <iostream>
namespace VideoCore {
// SYNTHETIC component selector only; never linked into the emulator.
u32 fixture_frame=1;
u32 GetCurrentFrame(){return fixture_frame;}
}
using namespace Cara;
void Check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
CapturedVertexInput Input(){
 std::vector<u8> constants(256);for(unsigned i=0;i<256;++i)constants[i]=u8(i*17);
 const std::array<VertexCaptureRange,2> ranges{{{0,256},{512,3072}}};
 SinglePassVertexBuilder b(4096,constants,ranges,{},true);
 auto read=[](PAddr a,std::span<u8> out){for(std::size_t i=0;i<out.size();++i)out[i]=u8((a+i)*37);return true;};
 Check(b.Range(512,ranges[1],read,{}),"Input capture failed");auto result=b.Finish();Check(bool(result),"No input proof");return *result;
}
void Submit(PicaMetalUploadArena& arena,id<MTLCommandBuffer> c){Check(arena.Submit(),"Submit failed");[c waitUntilCompleted];Check(c.status==MTLCommandBufferStatusCompleted && !c.error,"GPU command failed");}
void Readback(id<MTLCommandQueue> q,PicaMetalUploadArena& arena,const CapturedVertexInput& input,id<MTLTexture> expected){
 const auto c=[q commandBuffer];Check(arena.Begin(c),"Readback Begin failed");
 const auto texture=arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input);Check(texture==expected,"Retained immutable texture changed");
 const auto bytes=[q.device newBufferWithLength:4096 options:MTLResourceStorageModeShared];const auto blit=[c blitCommandEncoder];Check(bytes && blit,"Readback allocation failed");
 [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(64,4,1) toBuffer:bytes destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:4096];[blit endEncoding];Submit(arena,c);
 Check(!std::memcmp(bytes.contents,input.Bytes().data(),4096),"GPU data changed after usage/eviction");
}
int main(){@autoreleasepool{try{
 const auto device=MTLCreateSystemDefaultDevice();Check(device && [device.name isEqualToString:@"Apple M1"],"Requires physical Apple M1");
 const auto queue=[device newCommandQueue];PicaMetalUploadArena arena(device,65536);auto input=Input();
 auto c=[queue commandBuffer];Check(arena.Begin(c),"Initial Begin failed");
 const auto retained=arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input);Check(retained!=nil,"Initial upload failed");Submit(arena,c);
 std::vector<std::byte> bytes(input.Bytes().begin(),input.Bytes().end());unsigned touches=0;
 // Direct leases must update the ordinary cache's LRU without retaining nodes.
 for(unsigned i=0;i<420;++i){
  c=[queue commandBuffer];Check(arena.Begin(c),"Churn Begin failed");
  bytes[0]=std::byte(i&255);bytes[1]=std::byte(i>>8);bytes[2]=std::byte{0xb3};
  Check(arena.Copy2D(bytes,MTLPixelFormatRGBA32Uint,64,4,1024)!=nil,"Churn failed");
  if(i%8==0){Check(arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input)==retained,"Lease changed during churn");++touches;}
  Submit(arena,c);
 }
 c=[queue commandBuffer];Check(arena.Begin(c),"LRU check Begin failed");
 Check(arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024)==retained,"Direct leases failed to keep ordinary cache entry recent");Submit(arena,c);
 Readback(queue,arena,input,retained);
 // Without touches, actual eviction remains possible; old retained stamps
 // cannot reference freed nodes and the independently owned bytes must survive.
 for(unsigned i=1000;i<1420;++i){
  c=[queue commandBuffer];Check(arena.Begin(c),"Untouched churn Begin failed");
  bytes[0]=std::byte(i&255);bytes[1]=std::byte(i>>8);bytes[2]=std::byte{0xb3};
  Check(arena.Copy2D(bytes,MTLPixelFormatRGBA32Uint,64,4,1024)!=nil,"Untouched churn failed");Submit(arena,c);
 }
 c=[queue commandBuffer];Check(arena.Begin(c),"Eviction check Begin failed");
 Check(arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024)!=retained,"Fixture did not evict old node");Submit(arena,c);
 Readback(queue,arena,input,retained);
 // Direct leases must consume the SAME per-format ordinal position as normal
 // lookups. Disable recent hints in this fixture so a missing ordinal advance
 // cannot hide behind a recent hit. No full hash should be required in frame11.
 VideoCore::fixture_frame=10;c=[queue commandBuffer];Check(arena.Begin(c),"Ordinal seed Begin failed");
 Check(arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input)==retained,"Ordinal lease seed failed");
 bytes[0]=std::byte{0x65};bytes[1]=std::byte{0xfe};bytes[2]=std::byte{0xa5};
 const auto second=arena.Copy2D(bytes,MTLPixelFormatRGBA32Uint,64,4,1024);Check(second!=nil,"Ordinal second seed failed");Submit(arena,c);
 const auto hashes=NativeMetalCost::spans[NativeMetalCost::VertexCacheHash].calls;
 VideoCore::fixture_frame=11;c=[queue commandBuffer];Check(arena.Begin(c),"Ordinal probe Begin failed");
 Check(arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input)==retained,"Ordinal direct lease failed");
 Check(arena.Copy2D(bytes,MTLPixelFormatRGBA32Uint,64,4,1024)==second,"Ordinal second texture changed");Submit(arena,c);
 Check(NativeMetalCost::spans[NativeMetalCost::VertexCacheHash].calls==hashes,"Direct lease desynchronized ordinal hints");
 std::cout<<"PASS actual Metal usage stamps device=Apple M1 churn=840 touches="<<touches<<" readbacks=2 ordinal=PASS\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}}
