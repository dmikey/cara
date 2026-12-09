// SPDX-License-Identifier: GPL-2.0-or-later
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_upload.h"
#include <chrono>
#include <thread>
#include <iostream>
namespace VideoCore {u32 GetCurrentFrame(){return 1;}} // SYNTHETIC component only.
using namespace Cara;
void Check(bool x,const char* why){if(!x)throw std::runtime_error(why);}
void Done(id<MTLCommandBuffer> c){[c waitUntilCompleted];Check(c.status==MTLCommandBufferStatusCompleted && !c.error,"GPU command failed");}
id<MTLBuffer> Blit(id<MTLCommandBuffer> c,const PicaMetalUploadArena::Range& range){auto result=[c.device newBufferWithLength:range.bytes options:MTLResourceStorageModeShared];auto b=[c blitCommandEncoder];Check(result && b,"Readback allocation failed");[b copyFromBuffer:range.buffer sourceOffset:range.offset toBuffer:result destinationOffset:0 size:range.bytes];[b endEncoding];return result;}
int main(){@autoreleasepool{try{
 const auto device=MTLCreateSystemDefaultDevice();Check(device && [device.name isEqualToString:@"Apple M1"],"Requires actual M1");const auto queue=[device newCommandQueue];
 PicaMetalUploadArena arena(device,8192);const auto event=[device newSharedEvent];Check(bool(event),"No shared event");
 std::vector<std::byte> a(256,std::byte{0x31}),b(512,std::byte{0x72});
 auto first=[queue commandBuffer];[first encodeWaitForEvent:event value:1];Check(arena.Begin(first),"First Begin failed");auto x=arena.Copy(a,256);Check(bool(x),"First copy failed");auto ra=Blit(first,*x);Check(arena.Submit(),"First Submit failed");
 auto second=[queue commandBuffer];Check(arena.Begin(second),"Second Begin failed");Check(!arena.Begin(second),"Nested Begin accepted");auto y=arena.Copy(b,256);Check(y && y->buffer==x->buffer && y->offset>=x->offset+x->bytes && y->offset%4096==0,"Pending readers did not receive disjoint same-page ranges");auto rb=Blit(second,*y);Check(arena.Submit(),"Second Submit failed");Check(arena.TakeWaitNs()==0,"Wait moved before disjoint append");
 Check(!std::memcmp(static_cast<const std::byte*>(x->buffer.contents)+x->offset,a.data(),a.size()),"Pending source overwritten");
 // Cancel rolls back ONLY this command's uncommitted disjoint ranges.
 auto canceled=[queue commandBuffer];Check(arena.Begin(canceled),"Cancel Begin failed");auto z=arena.Copy(b,256);Check(bool(z),"Cancel copy failed");arena.Cancel();
 auto retry=[queue commandBuffer];Check(arena.Begin(retry),"After Cancel Begin failed");auto rz=arena.Copy(b,256);Check(rz && rz->buffer==z->buffer && rz->offset==z->offset,"Cancel did not restore own range");Check(arena.Submit(),"After Cancel Submit failed");
 event.signaledValue=1;Done(first);Done(second);Done(retry);Check(!std::memcmp(ra.contents,a.data(),a.size()) && !std::memcmp(rb.contents,b.data(),b.size()),"Pending GPU data/readback mismatch");
 // A single command may roll onto another original page rather than reject
 // an allocation that fits the original bounded pool.
 auto multi=[queue commandBuffer];Check(arena.Begin(multi),"Multi Begin failed");std::vector<std::byte> block(6000,std::byte{0x4d});auto m1=arena.Copy(block,256),m2=arena.Copy(block,256);Check(m1 && m2 && m1->buffer!=m2->buffer,"Multi-page command failed");auto rm1=Blit(multi,*m1),rm2=Blit(multi,*m2);Check(arena.Submit(),"Multi Submit failed");Done(multi);Check(!std::memcmp(rm1.contents,block.data(),block.size()) && !std::memcmp(rm2.contents,block.data(),block.size()),"Multi readback mismatch");
 // Exhaust exactly the original THREE buffers and prove the next overwrite
 // waits for completion. A bounded fixture thread releases the GPU event.
 const auto gate=[device newSharedEvent];std::array<id<MTLCommandBuffer>,3> held{};std::array<id<MTLBuffer>,3> checks{};
 for(unsigned i=0;i<3;++i){held[i]=[queue commandBuffer];if(i==0)[held[i] encodeWaitForEvent:gate value:1];Check(arena.Begin(held[i]),"Held Begin failed");auto range=arena.Copy(block,256);Check(bool(range),"Held range failed");checks[i]=Blit(held[i],*range);Check(arena.Submit(),"Held Submit failed");}
 std::jthread release([gate]{std::this_thread::sleep_for(std::chrono::milliseconds(50));gate.signaledValue=1;});
 auto last=[queue commandBuffer];Check(arena.Begin(last),"Final Begin failed");auto tail=arena.Copy(block,256);release.join();Check(bool(tail) && arena.TakeWaitNs()>0,"Actual bounded pool exhaustion failed to wait");auto rtail=Blit(last,*tail);Check(arena.Submit(),"Final Submit failed");Done(last);
 for(auto c:held)Done(c);for(auto c:checks)Check(!std::memcmp(c.contents,block.data(),block.size()),"Earlier reader bytes lost on recycle");Check(!std::memcmp(rtail.contents,block.data(),block.size()),"Final bytes changed");
 auto invalid=[queue commandBuffer];Check(arena.Begin(invalid),"Invalid Begin failed");Check(!arena.Copy(block,3) && !arena.Copy(std::span<const std::byte>{},256),"Invalid reserve accepted");arena.Cancel();
 auto external=[queue commandBuffer];Check(arena.Begin(external),"External Begin failed");Check(bool(arena.Copy(a,256)),"External copy failed");[external commit];arena.Cancel();Check(arena.Failed(),"External commit contract violation lost");Done(external);
 std::cout<<"PASS packed upload ranges disjoint=1 pending_readbacks=2 cancel=1 multipage=2 bounded_wait=1 recycle_readbacks=4 guards=3\n";return 0;
}catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<'\n';return 1;}}}
