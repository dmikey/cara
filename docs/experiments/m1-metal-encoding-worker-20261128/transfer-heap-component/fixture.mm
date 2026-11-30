#include "metal_transfer_heap_allocator.h"
#include <cassert>
#include <vector>
#include <algorithm>
static bool Filled(id<MTLBuffer> b,unsigned char value) {
 auto* p=static_cast<const unsigned char*>(b.contents);
 return p && std::all_of(p,p+b.length,[=](auto x){return x==value;});
}
int main(){@autoreleasepool {
 id<MTLDevice> device=MTLCreateSystemDefaultDevice();assert(device && [device supportsFamily:MTLGPUFamilyApple1]);
 auto queue=[device newCommandQueue];assert(queue);
 Cara::MetalTransferHeapAllocator off(device,false);auto normal=off.Allocate(212992);assert(normal && !normal.heap && Filled(normal,0));
 assert(!off.Allocate(0));
 std::uint64_t maximum=std::numeric_limits<std::uint64_t>::max();
 static_assert(noexcept(Cara::MetalTransferHeapAllocator::TryAdd(maximum,1)));
 assert(!Cara::MetalTransferHeapAllocator::TryAdd(maximum,1) && maximum==std::numeric_limits<std::uint64_t>::max());
 Cara::MetalTransferHeapAllocator missing(nil,true);assert(!missing.Enabled() && !missing.Allocate(1));
 __weak id<MTLHeap> retained_heap=nil;
 id<MTLBuffer> surviving=nil;
 {
  Cara::MetalTransferHeapAllocator on(device,true);assert(on.Enabled());
  assert(!on.Allocate(0));
  if(device.maxBufferLength<std::numeric_limits<NSUInteger>::max())assert(!on.Allocate(device.maxBufferLength+1));
  const auto previous_direct=on.Counters().direct_requests;
  auto oversized=on.Allocate(Cara::MetalTransferHeapAllocator::HeapBytes+1);
  assert(oversized && !oversized.heap && Filled(oversized,0) && on.Counters().direct_requests==previous_direct+1);
  auto a=on.Allocate(212992);auto b=on.Allocate(319056);assert(a && b && a!=b && a.heap && b.heap && !a.isAliasable && !b.isAliasable && Filled(a,0) && Filled(b,0));
  std::memset(a.contents,0x5a,a.length);assert(Filled(b,0));
  auto command=[queue commandBuffer];assert(command.retainedReferences);
  auto blit=[command blitCommandEncoder];assert(blit);
  [blit copyFromBuffer:a sourceOffset:0 toBuffer:b destinationOffset:0 size:a.length];[blit endEncoding];
  // Drop the caller reference; retained command and later resource lease own it.
  a=nil;[command commit];[command waitUntilCompleted];assert(command.status==MTLCommandBufferStatusCompleted && !command.error);
  assert(std::all_of(static_cast<const unsigned char*>(b.contents),static_cast<const unsigned char*>(b.contents)+212992,[](auto x){return x==0x5a;}));
  assert(std::all_of(static_cast<const unsigned char*>(b.contents)+212992,static_cast<const unsigned char*>(b.contents)+b.length,[](auto x){return x==0;}));
  @autoreleasepool { auto dirty=on.Allocate(307200);assert(dirty);std::memset(dirty.contents,0xee,dirty.length); }
  @autoreleasepool { auto clean=on.Allocate(307200);assert(clean && Filled(clean,0)); }
  const auto direct_before_exhaustion=on.Counters().direct_requests;
  std::vector<id<MTLBuffer>> held;
  for(unsigned i=0;i<12;++i){auto x=on.Allocate(3*1024*1024);assert(x && Filled(x,0));held.push_back(x);}
  assert(on.Counters().heap_created<=2 && on.Counters().heap_buffers>0 && on.Counters().direct_requests>direct_before_exhaustion && on.Counters().contract_declines==0 && !on.Counters().saturated);
  surviving=b;retained_heap=b.heap;
 }
 assert(surviving && retained_heap && surviving.heap==retained_heap && !surviving.isAliasable);
 // All previous resource/data owners have real ARC lifetimes; new allocation
 // must be zero regardless of whether backing regions were recycled.
 Cara::MetalTransferHeapAllocator again(device,true);auto clean=again.Allocate(212992);assert(clean && Filled(clean,0));
}}
