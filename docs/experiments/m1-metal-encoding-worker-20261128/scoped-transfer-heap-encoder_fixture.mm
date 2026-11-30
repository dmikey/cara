#include "pica_metal_transfers.h"
#include "pica_metal_transfer_heap.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace Cara;
namespace T=Cara::MetalTransfer;
static void Finish(id<MTLCommandBuffer> c){[c commit];[c waitUntilCompleted];assert(c.status==MTLCommandBufferStatusCompleted && !c.error);}
int main(int argc,char** argv){@autoreleasepool {
 assert(argc==2);auto d=MTLCreateSystemDefaultDevice();assert(d && [d supportsFamily:MTLGPUFamilyApple1]);auto q=[d newCommandQueue];assert(q);
 NSError* e=nil;auto lib=[d newLibraryWithURL:[NSURL fileURLWithPath:[NSString stringWithUTF8String:argv[1]]] error:&e];assert(lib && !e);
 const auto state=[&](const char* name){auto fn=[lib newFunctionWithName:[NSString stringWithUTF8String:name]];assert(fn);NSError* error=nil;auto p=[d newComputePipelineStateWithFunction:fn error:&error];assert(p && !error);return p;};
 T::Pipelines p{state("cara_pica_copy_rows"),state("cara_pica_fill_words"),state("cara_pica_display_to_linear_color")};
 MetalTransferHeapAllocator heap(d,true);assert(heap.Enabled());auto h=heap.Allocate(256);assert(h && h.heap && !h.isAliasable);
 NativeTransferHeapScope empty;assert(!empty.Allows(h));
 const auto make=[&](){return [d newBufferWithLength:256 options:MetalTransferHeapAllocator::Options];};
 auto a=make(),b=make(),c=make();assert(a && b && c && !a.heap && !b.heap && !c.heap);
 for(unsigned i=0;i<256;++i)static_cast<unsigned char*>(a.contents)[i]=static_cast<unsigned char>(i);
 T::ByteView av{a,{0x2000,0x2100},0},bv{b,{0x4000,0x4100},0},cv{c,{0x4000,0x4100},0},hs{h,{0x2000,0x2100},0},hd{h,{0x4000,0x4100},0};
 {
  auto command=[q commandBuffer];assert(command.retainedReferences);T::TextureCopyRegisters r{0x2000,0x4000,256,0,0,0,0};
  assert(T::PlanTextureCopy(r));
  assert(!T::EncodeTextureCopy(command,p,r,hs,bv));assert(!T::EncodeTextureCopy(command,p,r,av,hd));
  assert(!T::EncodeTextureCopy(command,p,r,hs,bv,empty));assert(!T::EncodeTextureCopy(command,p,r,av,hd,empty));
  assert(T::EncodeTextureCopy(command,p,r,av,bv));assert(T::EncodeTextureCopy(command,p,r,av,cv,empty));Finish(command);
  assert(!std::memcmp(a.contents,b.contents,256) && !std::memcmp(b.contents,c.contents,256));
 }
 {
  std::memset(b.contents,0,256);std::memset(c.contents,0,256);auto command=[q commandBuffer];
  assert(!T::EncodeResolvedByteRows(command,p.copy_rows,h,0,b,0,16,32,32,2));assert(!T::EncodeResolvedByteRows(command,p.copy_rows,a,0,h,0,16,32,32,2));
  assert(!T::EncodeResolvedByteRows(command,p.copy_rows,h,0,b,0,16,32,32,2,empty));assert(!T::EncodeResolvedByteRows(command,p.copy_rows,a,0,h,0,16,32,32,2,empty));
  assert(T::EncodeResolvedByteRows(command,p.copy_rows,a,0,b,0,16,32,32,2));assert(T::EncodeResolvedByteRows(command,p.copy_rows,a,0,c,0,16,32,32,2,empty));Finish(command);
  assert(!std::memcmp(b.contents,c.contents,256));assert(!std::memcmp(a.contents,b.contents,16));assert(!std::memcmp(static_cast<char*>(a.contents)+32,static_cast<char*>(b.contents)+32,16));
 }
 {
  auto command=[q commandBuffer];T::DisplayTransferRegisters r{0x2000,0x4000,8,8,8,8,34,false};assert(T::PlanDisplayTransfer(r));
  assert(!T::EncodeDisplayTransfer(command,p,r,hs,bv));assert(!T::EncodeDisplayTransfer(command,p,r,av,hd));
  assert(!T::EncodeDisplayTransfer(command,p,r,hs,bv,empty));assert(!T::EncodeDisplayTransfer(command,p,r,av,hd,empty));
  assert(T::EncodeDisplayTransfer(command,p,r,av,bv));assert(T::EncodeDisplayTransfer(command,p,r,av,cv,empty));Finish(command);
  assert(!std::memcmp(a.contents,b.contents,256) && !std::memcmp(b.contents,c.contents,256));
 }
 {
  auto command=[q commandBuffer];T::FillRegisters r{0x4000,0x4100,0xaabbccddu,false,true};assert(T::PlanFill(r));
  assert(!T::EncodeFill(command,p,r,hd));assert(!T::EncodeFill(command,p,r,hd,empty));
  assert(T::EncodeFill(command,p,r,bv));assert(T::EncodeFill(command,p,r,cv,empty));Finish(command);
  for(unsigned i=0;i<64;++i)assert(static_cast<const unsigned*>(b.contents)[i]==0xaabbccddu);
  assert(!std::memcmp(b.contents,c.contents,256));
 }
 {
  auto desc=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:8 height:8 mipmapped:NO];desc.storageMode=MTLStorageModeShared;desc.usage=MTLTextureUsageShaderRead;
  auto source=[d newTextureWithDescriptor:desc];desc.usage=MTLTextureUsageShaderRead|MTLTextureUsageShaderWrite;auto destination=[d newTextureWithDescriptor:desc];assert(source && destination);
  [source replaceRegion:MTLRegionMake2D(0,0,8,8) mipmapLevel:0 withBytes:a.contents bytesPerRow:32];
  std::memset(b.contents,0x11,256);std::memset(c.contents,0x22,256);
  auto command=[q commandBuffer];T::DisplayTransferRegisters r{0x2000,0x4000,8,8,8,8,34,false};assert(T::PlanLinearColorTransfer(r));
  assert(!T::EncodeLinearColorTransfer(command,p,r,source,destination,h));assert(!T::EncodeLinearColorTransfer(command,p,r,source,destination,h,empty));
  assert(T::EncodeLinearColorTransfer(command,p,r,source,destination,b));assert(T::EncodeLinearColorTransfer(command,p,r,source,destination,c,empty));Finish(command);assert(!std::memcmp(b.contents,c.contents,256));
 }
 assert(heap.Counters().heap_buffers==1 && !heap.Counters().saturated && heap.Counters().contract_declines==0);
 std::puts("PASS actual encoder old/empty-scope direct controls and heap rejection; authorized positives require actual Lane replay");
}}
