// Query-specific component. Authored compute copies, not a game draw/performance test.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_native_draw_lane.h"
#include "video_core/renderer_metal/pica_metal_frame_cost.hh"
#include <array>
#include <atomic>
#include <cstring>
#include <iostream>
#include <thread>
#include <stdexcept>
using namespace Cara;
static void Check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Generic final:MetalGuestWriter {
 mutable unsigned status_calls=0,covers_calls=0;
 bool fail=false, refuse_coverage=false;
 MetalGuestWriteStatus Status()const override{++status_calls;return fail?MetalGuestWriteStatus::Failed:MetalGuestWriteStatus::Complete;}
 bool Covers(PAddr a,PAddr b)const override{++covers_calls;return !refuse_coverage && a<b;}
 bool ExportGuestBytes(PAddr,PAddr,std::span<u8>)const override{return false;}
};
int main(int argc,char**argv){@autoreleasepool{try{
 Check(argc==2,"library argument required");
 const bool enabled=std::string_view(getenv("CARA_METAL_REUSE_QUERY_PROOF_GRAPHS")?:"0")=="1";
 auto dev=MTLCreateSystemDefaultDevice();Check(dev!=nil,"Metal device missing");
 auto lib=[dev newLibraryWithURL:[NSURL fileURLWithPath:@(argv[1])] error:nullptr];Check(lib!=nil,"production library missing");
 MetalTransfer::Pipelines p{};p.copy_rows=[dev newComputePipelineStateWithFunction:[lib newFunctionWithName:@"cara_pica_copy_rows"] error:nullptr];Check(p.copy_rows!=nil,"copy kernel missing");
 constexpr PAddr base=0x18000000,src=base+0x1000,dst=base+0x4000;
 std::vector<u8> ram(65536,0xcd);for(unsigned i=0;i<1024;++i)ram[src-base+i]=u8(i*17+i/19);
 auto queue=[dev newCommandQueue];PicaMetalNativeDrawLane lane(queue,256*1024,[](PAddr,PAddr){});
 const auto reader=[&](PAddr a,std::span<u8> out){if(a<base||a-base>ram.size()||out.size()>ram.size()-(a-base))return false;std::memcpy(out.data(),ram.data()+a-base,out.size());return true;};
 auto event=[dev newSharedEvent];auto gate=[queue commandBuffer];[gate encodeWaitForEvent:event value:1];[gate commit];
 std::atomic<bool> done=false;std::jthread release([&]{for(int i=0;i<100&&!done;++i)std::this_thread::sleep_for(std::chrono::milliseconds(1));event.signaledValue=1;});
 lane.CopyTexture({src,dst,1024,64,0,1,1},p,reader);lane.PublishPending();
 std::vector<u8> output(2032);Check(lane.ReadGuest(dst,output,reader),"striped native read failed");done=true;event.signaledValue=1;[gate waitUntilCompleted];
 for(unsigned i=0;i<output.size();++i){const unsigned row=i/32,col=i%32;const u8 expected=col<16?ram[src-base+row*16+col]:0xcd;Check(output[i]==expected,"stripe or RAM-gap bytes changed");}
 const auto before=Cara::NativeMetalCost::spans[Cara::NativeMetalCost::AuthorityQueryGraphReuse].calls;
 Check(enabled?before>0:before==0,"actual native query activation mismatch");
 // Supersede part of one stripe, preserving the surrounding native bytes.
 lane.InvalidateGuest(dst+4,dst+8);for(unsigned i=4;i<8;++i)ram[dst-base+i]=0x63;
 Check(lane.ReadGuest(dst,output,reader),"partially invalidated read failed");for(unsigned i=4;i<8;++i)Check(output[i]==0x63,"guest overwrite lost");
 lane.Drain();
 // Generic writers cannot mint a self-bound proof and retain every original call.
 MetalGuestAuthority authority;auto generic=std::make_shared<Generic>();std::array<MetalGuestWrite,4> writes{};for(unsigned i=0;i<4;++i)writes[i]={base+i*32,base+i*32+16,generic};authority.Publish(writes);
 generic->status_calls=generic->covers_calls=0;auto pieces=authority.NativeSegments(base,base+112);Check(pieces.size()==4&&generic->status_calls==4&&generic->covers_calls==4,"generic validation calls changed");
 // Prepared iterator must retain a clipped previous interval and empty gaps.
 auto clipped=authority.NativeSegments(base+4,base+8);Check(clipped.size()==1&&clipped[0].begin==base+4&&clipped[0].end==base+8&&clipped[0].writer==generic,"clipped previous owner changed");
 Check(authority.NativeSegments(base+16,base+32).empty(),"RAM gap acquired an owner");
 generic->refuse_coverage=true;generic->status_calls=0;bool uncovered=false;try{authority.NativeSegments(base+4,base+8);}catch(const std::runtime_error&){uncovered=true;}
 Check(uncovered&&generic->status_calls==0,"Covers failure lost original short circuit");generic->refuse_coverage=false;
 const auto cursors=Cara::NativeMetalCost::spans[Cara::NativeMetalCost::AuthorityQueryPreparedCursorUses].calls;
 Check(enabled?cursors>0:cursors==0,"prepared fallback cursor activation mismatch");
 generic->fail=true;bool rejected=false;try{authority.NativeSegments(base,base+112);}catch(const std::runtime_error&){rejected=true;}Check(rejected,"generic failed producer hidden");
 bool bad=false;try{authority.NativeSegments(base+1,base);}catch(const std::invalid_argument&){bad=true;}Check(bad,"bad range accepted");Check(authority.NativeSegments(base,base).empty(),"empty range changed");
 std::cout<<"PASS native_stripes=64 exact_gap_bytes=1 partial_overwrite=1 generic_checks=4 failed_generic_rejected=1 query_reuse="<<before<<" prepared_cursors="<<cursors<<" oracle="<<Cara::NativeMetalCost::spans[Cara::NativeMetalCost::AuthorityQueryGraphOracle].calls<<"\n";
 return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}}}
