// SPDX-License-Identifier: GPL-2.0-or-later
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_upload.h"
#include <iostream>
namespace VideoCore {
// Clearly SYNTHETIC component frame selector, not an emulator or guest clock.
u32 GetCurrentFrame(){return 1;}
}
using namespace Cara;
void Check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
CapturedVertexInput Input(){
 std::vector<u8> constants(256);for(unsigned i=0;i<256;++i)constants[i]=u8(i*17);
 const std::array<VertexCaptureRange,3> ranges{{{0,256},{512,2048},{3000,1000}}};
 SinglePassVertexBuilder b(4096,constants,ranges,{},true);
 auto read=[](PAddr a,std::span<u8> out){for(std::size_t i=0;i<out.size();++i)out[i]=u8((a+i)*37);return true;};
 for(unsigned i=1;i<ranges.size();++i)Check(b.Range(ranges[i].offset,ranges[i],read,{}),"Fixture capture failed");
 auto result=b.Finish();Check(bool(result),"Fixture proof failed");return *result;
}
void Readback(id<MTLCommandQueue> queue,PicaMetalUploadArena& arena,const CapturedVertexInput& input,id<MTLTexture> expected=nil){
 const auto command=[queue commandBuffer];Check(arena.Begin(command),"Arena Begin failed");
 const auto texture=arena.Copy2D(input.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&input);
 Check(texture!=nil,"Captured upload failed");if(expected)Check(texture==expected,"Immutable lease not reused");
 const auto target=[queue.device newBufferWithLength:4096 options:MTLResourceStorageModeShared];
 const auto blit=[command blitCommandEncoder];Check(target && blit,"Readback allocation failed");
 [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0,0,0) sourceSize:MTLSizeMake(64,4,1) toBuffer:target destinationOffset:0 destinationBytesPerRow:1024 destinationBytesPerImage:4096];[blit endEncoding];
 Check(arena.Submit(),"Submit failed");[command waitUntilCompleted];
 Check(command.status==MTLCommandBufferStatusCompleted && !command.error,"GPU readback failed");
 Check(std::memcmp(target.contents,input.Bytes().data(),4096)==0,"Actual GPU texture bytes differ");
}
int main(){@autoreleasepool{try{
 const auto device=MTLCreateSystemDefaultDevice();Check(device && [device.name isEqualToString:@"Apple M1"],"Requires actual Apple M1");
 const auto queue=[device newCommandQueue];PicaMetalUploadArena arena(device,65536);
 auto image=Input();Readback(queue,arena,image);
 auto command=[queue commandBuffer];Check(arena.Begin(command),"Second Begin failed");
 const auto retained=arena.Copy2D(image.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&image);Check(retained!=nil,"Lease missing");arena.Cancel();
 // Force the original384-entry cache to replace the fixture entry. Every
 // allocation is a synthetic INPUT texture; no game/dummy draw is submitted.
 std::vector<std::byte> bytes(image.Bytes().begin(),image.Bytes().end());
 for(unsigned i=0;i<420;++i){
  const auto c=[queue commandBuffer];Check(arena.Begin(c),"Eviction Begin failed");
  bytes[0]=std::byte(i&255);bytes[1]=std::byte(i>>8);bytes[2]=std::byte{0x71};
  Check(arena.Copy2D(bytes,MTLPixelFormatRGBA32Uint,64,4,1024)!=nil,"Eviction upload failed");
  Check(arena.Submit(),"Eviction submit failed");[c waitUntilCompleted];Check(c.status==MTLCommandBufferStatusCompleted && !c.error,"Eviction command failed");
 }
 command=[queue commandBuffer];Check(arena.Begin(command),"Eviction check Begin failed");
 const auto fresh=arena.Copy2D(image.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024);Check(fresh && fresh!=retained,"Fixture not evicted from ordinary cache");arena.Cancel();
 Readback(queue,arena,image,retained);
 command=[queue commandBuffer];Check(arena.Begin(command),"Shape guard Begin failed");
 auto copied=std::vector<std::byte>(image.Bytes().begin(),image.Bytes().end());
 Check(!arena.Copy2D(copied,MTLPixelFormatRGBA32Uint,64,4,1024,&image),"Wrong CPU owner accepted");
 Check(!arena.Copy2D(image.Bytes(),MTLPixelFormatRGBA32Uint,64,5,1024,&image),"Wrong extent accepted");arena.Cancel();
 // An unretained command may use its original arena path, but must not get
 // the persistent captured texture or replace its independent immutable lease.
 command=[queue commandBufferWithUnretainedReferences];Check(arena.Begin(command),"Unretained Begin failed");
 const auto transient=arena.Copy2D(image.Bytes(),MTLPixelFormatRGBA32Uint,64,4,1024,&image);
 Check(transient && transient!=retained && transient.buffer.length==65536,"Arena view became a persistent capture lease");arena.Cancel();
 Readback(queue,arena,image,retained);
 Check(single_pass_vertex_witness.gpu_hits>=3 && single_pass_vertex_witness.gpu_binds==1,"Immutable lease witness incomplete");
 std::cout<<"PASS actual Metal capture lease device=Apple M1 readbacks=3 evictions=420 guards=3\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}}
