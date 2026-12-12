// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic data, actual production GPU kernel and typed Private writer.
// This component does not establish gameplay timing or full renderer parity.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_private_linear_byte_output.h"
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <stdexcept>
#include <vector>
using namespace Cara;
static std::mutex phase_lock;
static void Phase(const char* value){std::lock_guard lock(phase_lock);std::cerr<<"PHASE "<<value<<std::endl;}
struct ReleaseEvent {
 id<MTLSharedEvent> event;std::mutex mutex;std::condition_variable cv;bool released=false;std::atomic<bool> expired{false};std::thread timer;
 explicit ReleaseEvent(id<MTLSharedEvent> e):event(e){}
 void Arm(){timer=std::thread([this]{@autoreleasepool {std::unique_lock lock(mutex);if(!cv.wait_for(lock,std::chrono::seconds(2),[this]{return released;})){expired.store(true);Phase("EVENT_WATCHDOG_RELEASE");event.signaledValue=1;}}});}
 void Release(){ {std::lock_guard lock(mutex);released=true;if(event)event.signaledValue=1;}cv.notify_all();}
 ~ReleaseEvent(){Release();if(timer.joinable())timer.join();}
};
static unsigned checks=0, pairs=0, exports=0;
static void Check(bool ok,const char*why){++checks;if(!ok)throw std::runtime_error(why);}
static void Complete(id<MTLCommandBuffer> cmd){[cmd waitUntilCompleted];Check(cmd.status==MTLCommandBufferStatusCompleted&&!cmd.error,"GPU command failed");}
static void Encode(id<MTLCommandBuffer> cmd,id<MTLComputePipelineState> p,id<MTLTexture> tex,id<MTLBuffer> out,unsigned bpp,unsigned w,unsigned h,unsigned scale,unsigned flip){
 auto e=[cmd computeCommandEncoder];Check(e!=nil,"encoder unavailable");std::array<u32,4>a{bpp,flip|(scale<<1u),w,h};
 [e setComputePipelineState:p];[e setTexture:tex atIndex:0];[e setBuffer:out offset:0 atIndex:0];[e setBytes:a.data() length:sizeof(a) atIndex:1];
 [e dispatchThreadgroups:MTLSizeMake((w+7u)/8u,(h+7u)/8u,1) threadsPerThreadgroup:MTLSizeMake(8,8,1)];[e endEncoding];
}
int main(int argc,char**argv){@autoreleasepool{try{
 Phase("device.begin");Check(argc==2,"pass exact production metallib");auto dev=MTLCreateSystemDefaultDevice();Check(dev!=nil,"Apple GPU unavailable");auto q=[dev newCommandQueue];auto other=[dev newCommandQueue];Check(q&&other,"queues unavailable");
 Phase("library.begin");auto lib=[dev newLibraryWithURL:[NSURL fileURLWithPath:@(argv[1])] error:nullptr];Check(lib!=nil,"production library unavailable");auto fun=[lib newFunctionWithName:@"cara_pica_display_to_linear_bytes"];Phase("pipeline.begin");auto p=[dev newComputePipelineStateWithFunction:fun error:nullptr];Phase("pipeline.end");Check(p&&p.maxTotalThreadsPerThreadgroup>=64,"production kernel unavailable");
 Check(!PrivateLinearByteOutput::Allocate(nil,{0x18000000,0x18000004}),"nil queue accepted");Check(!PrivateLinearByteOutput::Allocate(q,{4,4}),"empty bytes accepted");Check(!PrivateLinearByteOutput::Allocate(q,{8,4}),"reversed bytes accepted");Check(!PrivateLinearByteOutput::Allocate(q,{4,7}),"unaligned size accepted");Check(!PrivateLinearByteOutput::Allocate(q,{0x18000000,0x19100000}),"oversized bytes accepted");
 for(auto dim:std::array<std::array<unsigned,2>,3>{{{64,8},{256,416},{400,240}}})for(unsigned bpp:{3u,4u})for(unsigned scale:{0u,1u})for(unsigned flip:{0u,1u}){
  Phase("case.begin");const unsigned sw=dim[0],h=dim[1],w=sw>>scale,size=w*h*bpp;const MetalTransfer::GuestInterval bytes{0x18000000,0x18000000+size};
  auto td=[MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm width:sw height:h mipmapped:NO];td.storageMode=MTLStorageModeShared;td.hazardTrackingMode=MTLHazardTrackingModeTracked;td.usage=MTLTextureUsageShaderRead;
  auto tex=[dev newTextureWithDescriptor:td];Check(tex!=nil,"source texture unavailable");std::vector<u8> pixels(sw*h*4);for(unsigned i=0;i<pixels.size();++i)pixels[i]=u8(i*29u+i/7u);[tex replaceRegion:MTLRegionMake2D(0,0,sw,h) mipmapLevel:0 withBytes:pixels.data() bytesPerRow:sw*4];
  auto original=[dev newBufferWithLength:size options:MTLResourceStorageModeShared|MTLResourceHazardTrackingModeTracked];auto capture=[dev newBufferWithLength:size options:MTLResourceStorageModeShared|MTLResourceHazardTrackingModeTracked];auto backing=PrivateLinearByteOutput::Allocate(q,bytes);Check(original&&capture&&backing,"output allocation unavailable");Check(backing->Buffer().storageMode==MTLStorageModePrivate,"Private activation missing");
  auto positive_pred=[q commandBuffer];auto zero_error=[dev newBufferWithLength:4 options:MTLResourceStorageModeShared];Check(positive_pred&&zero_error,"positive predecessor unavailable");*static_cast<u32*>(zero_error.contents)=0;[positive_pred commit];Complete(positive_pred);auto zero_receipt=std::make_shared<PicaMetalValidationReceipt>(positive_pred,zero_error);MetalProducerPredecessors::Commands zero_commands{};MetalProducerPredecessors::Validations zero_receipts{};zero_commands[0]=positive_pred;zero_receipts[0]=zero_receipt;auto before=std::make_shared<MetalProducerPredecessors>(zero_commands,zero_receipts,1);
  Phase("producer.encode.begin");auto producer=[q commandBuffer];auto event=[dev newSharedEvent];Check(event!=nil,"shared event unavailable");ReleaseEvent release_event{event};[producer encodeWaitForEvent:event value:1];Encode(producer,p,tex,original,bpp,w,h,scale,flip);Encode(producer,p,tex,backing->Buffer(),bpp,w,h,scale,flip);
  Phase("producer.encode.end");auto writer=backing->MakeWriter(producer,1,before);Check(writer!=nullptr,"writer unavailable");Check(!backing->MakeWriter(producer,0,{}),"zero generation accepted");Check(!backing->MakeWriter([other commandBuffer],1,{}),"foreign producer accepted");
  std::vector<u8> sent(9,0xcd);Check(!writer->ExportGuestBytes(bytes.begin,bytes.begin+1,std::span(sent).subspan(4,1)),"uncommitted export accepted");Check(sent==std::vector<u8>(9,0xcd),"failed export modified destination");Check(!writer->Exporter()(q,writer->Resource(),1,bytes.begin,bytes.begin+1,std::span(sent).subspan(4,1)),"direct early callback accepted");
  Phase("producer.commit.begin");release_event.Arm();[producer commit];Phase("producer.commit.end");Check(!release_event.expired.load(),"producer commit blocked until watchdog");Check(writer->Status()==MetalGuestWriteStatus::Pending,"event hold not pending");Phase("authority.publish.begin");MetalGuestAuthority authority;const MetalGuestWrite write{bytes.begin,bytes.end,writer};authority.Publish(std::span(&write,1));Phase("authority.publish.end");
  auto consumer=[q commandBuffer];auto blit=[consumer blitCommandEncoder];Check(blit!=nil,"raw consumer unavailable");[blit copyFromBuffer:writer->RawGuestBuffer() sourceOffset:0 toBuffer:capture destinationOffset:0 size:size];[blit endEncoding];Phase("consumer.commit.begin");[consumer commit];Phase("consumer.commit.end");backing.reset();release_event.Release();Check(!release_event.expired.load(),"consumer commit blocked until watchdog");Phase("consumer.wait.begin");Complete(consumer);Complete(producer);Phase("consumer.wait.end");Check(writer->Status()==MetalGuestWriteStatus::Complete,"producer not complete");Check(std::memcmp(original.contents,capture.contents,size)==0,"raw GPU consumer bytes differ");
  const auto reference=std::span(static_cast<const u8*>(original.contents),size);
  for(auto span:std::array<std::array<unsigned,2>,6>{{{0,size},{0,1},{size-1,1},{1,3},{5,7},{size/2+1,13}}}){
   std::vector<u8> out(span[1]+8,0xe3);Phase("cpu.export.begin");Check(writer->ExportGuestBytes(bytes.begin+span[0],bytes.begin+span[0]+span[1],std::span(out).subspan(4,span[1])),"CPU export failed");++exports;Phase("cpu.export.end");Check(std::memcmp(out.data()+4,reference.data()+span[0],span[1])==0,"CPU export bytes differ");Check(std::all_of(out.begin(),out.begin()+4,[](u8 x){return x==0xe3;})&&std::all_of(out.end()-4,out.end(),[](u8 x){return x==0xe3;}),"export overwrote sentinels");
  }
  for(unsigned bad=0;bad<4;++bad){auto out=std::span(sent).subspan(4,1);bool ok=writer->Exporter()(bad==0?other:q,bad==1?original:writer->Resource(),bad==2?2:1,bad==3?bytes.end:bytes.begin,bad==3?bytes.end+1:bytes.begin+1,out);Check(!ok,"invalid direct export accepted");}Check(sent==std::vector<u8>(9,0xcd),"invalid direct export modified destination");
  std::vector<u8> joined(size+8);unsigned gaps=0;Check(authority.ReadIntoScratch(bytes.begin-4,joined,[&](PAddr,std::span<u8> out){++gaps;std::fill(out.begin(),out.end(),0x71);return true;}),"authority read failed");Check(gaps==2&&std::memcmp(joined.data()+4,reference.data(),size)==0,"authority gaps changed GPU bytes");
  authority.MarkMaterialized(bytes.begin,bytes.begin+4);Check(authority.UnmaterializedSegments(write).front().begin==bytes.begin+4,"materialization coverage failed");authority.Invalidate(bytes.begin+5,bytes.begin+8);auto current=authority.NativeSegments(bytes.begin,bytes.end);Check(current.size()==2&&current[0].end==bytes.begin+5&&current[1].begin==bytes.begin+8,"CPU alias write did not split ownership");
  std::vector<u8> after_alias(size,0x19);unsigned alias_gaps=0;Check(authority.ReadIntoScratch(bytes.begin,after_alias,[&](PAddr first,std::span<u8> out){++alias_gaps;Check(first==bytes.begin+5&&out.size()==3,"alias RAM range mismatch");std::fill(out.begin(),out.end(),0x9b);return true;}),"mixed alias read failed");Check(alias_gaps==1&&std::equal(after_alias.begin(),after_alias.begin()+5,reference.begin())&&std::all_of(after_alias.begin()+5,after_alias.begin()+8,[](u8 x){return x==0x9b;})&&std::equal(after_alias.begin()+8,after_alias.end(),reference.begin()+8),"mixed alias bytes differ");
  // Real predecessor receipt logic, deliberately failed validation word; not a GPU fault.
  Phase("failure.begin");auto hold=[dev newSharedEvent];ReleaseEvent release_hold{hold};auto pred=[q commandBuffer];Check(hold&&pred,"failure event/command unavailable");[pred encodeWaitForEvent:hold value:1];auto error=[dev newBufferWithLength:4 options:MTLResourceStorageModeShared];Check(hold&&error,"failure fixture allocation failed");*static_cast<u32*>(error.contents)=0;Phase("predecessor.commit.begin");release_hold.Arm();[pred commit];Phase("predecessor.commit.end");Check(!release_hold.expired.load(),"predecessor commit blocked until watchdog");auto receipt=std::make_shared<PicaMetalValidationReceipt>(pred,error);MetalProducerPredecessors::Commands cmds{};MetalProducerPredecessors::Validations receipts{};cmds[0]=pred;receipts[0]=receipt;auto predecessors=std::make_shared<MetalProducerPredecessors>(cmds,receipts,1);
  auto failed_backing=PrivateLinearByteOutput::Allocate(q,bytes);Check(failed_backing.has_value(),"failed writer backing unavailable");auto failed_producer=[q commandBuffer];Encode(failed_producer,p,tex,failed_backing->Buffer(),bpp,w,h,scale,flip);auto failed_writer=failed_backing->MakeWriter(failed_producer,2,predecessors);Check(failed_writer!=nullptr,"failed fixture writer unavailable");Phase("failed_producer.commit.begin");[failed_producer commit];Phase("failed_producer.commit.end");Check(!release_hold.expired.load(),"failed producer commit blocked until watchdog");MetalGuestAuthority poisoned;const MetalGuestWrite failed_write{bytes.begin,bytes.end,failed_writer};poisoned.Publish(std::span(&failed_write,1));std::array<u8,5> untouched{0x42,0x42,0x42,0x42,0x42};unsigned ram_calls=0;Check(!poisoned.ReadIntoScratch(bytes.begin-4,untouched,[&](PAddr first,std::span<u8> out){Phase("failure.ram_callback");++ram_calls;Check(first==bytes.begin-4&&out.size()==4,"GPU-owned span fell back to RAM");std::fill(out.begin(),out.end(),0x71);*static_cast<u32*>(error.contents)=1;release_hold.Release();Check(!release_hold.expired.load(),"RAM callback reached only after watchdog");return true;}),"failed receipt accepted");Complete(failed_producer);Check(untouched[4]==0x42&&ram_calls==1&&std::all_of(untouched.begin(),untouched.begin()+4,[](u8 x){return x==0x71;}),"failed export used stale RAM or modified GPU output");bool rejected=false;try{(void)poisoned.NativeSegments(bytes.begin,bytes.end);}catch(const std::runtime_error&){rejected=true;}Check(rejected,"authority resumed after failure");Check(!release_event.expired.load()&&!release_hold.expired.load(),"watchdog expiry cannot pass diagnostic");++pairs;
 }
 Check(pairs==24&&exports==144,"full component coverage count mismatch");std::cout<<"FULL_COMPONENT_COMPLETE private_pairs="<<pairs<<" exact_cpu_exports="<<exports<<" checks="<<checks<<" synthetic_data=1 original_kernel=1 no_gameplay_timing=1 full_component=1\n";return 0;
}catch(const std::exception&e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}}}
