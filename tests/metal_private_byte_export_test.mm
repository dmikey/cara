// SPDX-License-Identifier: GPL-2.0-or-later
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "video_core/renderer_metal/pica_metal_private_byte_export.h"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>
namespace {
void Check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
constexpr PAddr base=0x18000000;
}
int main() { @autoreleasepool { try {
    using namespace Cara;
    const auto device=MTLCreateSystemDefaultDevice();
    Check(device!=nil,"No actual Metal device");
    const auto queue=[device newCommandQueue];
    const auto other=[device newCommandQueue];
    const auto shared=[device newBufferWithLength:256 options:MTLResourceStorageModeShared | MTLResourceHazardTrackingModeTracked];
    auto output=[device newBufferWithLength:256 options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeTracked];
    auto producer=[queue commandBuffer];
    Check(queue && other && shared && output && producer,"Allocation failure");
    std::array<u8,256> expected{};
    for (unsigned i=0;i<256;++i) expected[i]=u8((i*37u+11u)&255u);
    std::memcpy(shared.contents,expected.data(),expected.size());
    auto encoder=[producer blitCommandEncoder];
    Check(encoder!=nil,"No producer blit encoder");
    [encoder copyFromBuffer:shared sourceOffset:0 toBuffer:output destinationOffset:0 size:256];
    [encoder endEncoding];
    auto export_bytes=MakePrivateByteExport(output,producer,7,base,base+256);
    Check(bool(export_bytes),"Valid fresh Private exporter rejected");
    unsigned negatives=0, positives=0;
    std::array<u8,4> tiny{};
    Check(!export_bytes(queue,output,7,base,base+4,tiny),"Uncommitted producer accepted");++negatives;
    Check(!MakePrivateByteExport(shared,producer,7,base,base+256),"Shared output accepted");++negatives;
    Check(!MakePrivateByteExport(output,nil,7,base,base+256),"Missing producer accepted");++negatives;
    Check(!MakePrivateByteExport(output,producer,0,base,base+256),"Zero generation accepted");++negatives;
    Check(!MakePrivateByteExport(output,producer,7,base+1,base),"Reversed range accepted");++negatives;
    Check(!MakePrivateByteExport(output,producer,7,base,base+255),"Unaligned backing accepted");++negatives;
    Check(!MakePrivateByteExport(output,producer,7,base,base+260),"Short allocation accepted");++negatives;
    Check(!MakePrivateByteExport(output,[queue commandBufferWithUnretainedReferences],7,base,base+256),"Unretained producer accepted");++negatives;
    const auto heap_info=[device heapBufferSizeAndAlignWithLength:256
        options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeTracked];
    auto heap_desc=[MTLHeapDescriptor new];heap_desc.size=heap_info.size;
    heap_desc.storageMode=MTLStorageModePrivate;heap_desc.hazardTrackingMode=MTLHazardTrackingModeTracked;
    const auto heap=[device newHeapWithDescriptor:heap_desc];
    const auto heap_bytes=[heap newBufferWithLength:256 options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeTracked];
    Check(heap_bytes!=nil,"Actual heap guard fixture unavailable");
    Check(!MakePrivateByteExport(heap_bytes,producer,7,base,base+256),"Heap output accepted");++negatives;
    [producer commit]; [producer waitUntilCompleted];
    Check(producer.status==MTLCommandBufferStatusCompleted && !producer.error,"Producer failed");
    for (const auto pair: std::array<std::pair<unsigned,unsigned>,8>{{{0,1},{1,2},{3,7},{255,256},{17,241},{0,256},{4,8},{127,129}}}) {
        const auto [begin,end]=pair;std::vector<u8> bytes(end-begin+2,0xcd);
        Check(export_bytes(queue,output,7,base+begin,base+end,{bytes.data()+1,end-begin}),"Exact subrange export failed");
        Check(bytes.front()==0xcd && bytes.back()==0xcd,"Readback overwrote output bounds");
        Check(std::memcmp(bytes.data()+1,expected.data()+begin,end-begin)==0,"Readback bytes differ");++positives;
    }
    Check(!export_bytes(other,output,7,base,base+4,tiny),"Wrong queue accepted");++negatives;
    Check(!export_bytes(queue,shared,7,base,base+4,tiny),"Wrong resource accepted");++negatives;
    Check(!export_bytes(queue,output,8,base,base+4,tiny),"Wrong generation accepted");++negatives;
    Check(!export_bytes(queue,output,7,base-1,base+3,tiny),"Low out-of-range read accepted");++negatives;
    Check(!export_bytes(queue,output,7,base+253,base+257,tiny),"High out-of-range read accepted");++negatives;
    Check(!export_bytes(queue,output,7,base,base+3,tiny),"Wrong output length accepted");++negatives;
    Check(!MakePrivateByteExport(output,producer,7,base,base+256),"Already submitted producer admitted as fresh");++negatives;
    // The exporter must retain its immutable producer/backing independently.
    __weak id<MTLResource> retained=output;producer=nil;output=nil;
    Check(retained!=nil,"Private backing lease disappeared");
    std::memset(shared.contents,0,256);
    std::array<u8,256> final{};
    Check(export_bytes(queue,retained,7,base,base+256,final),"Retained lease failed");
    Check(final==expected,"Immutable private generation changed");++positives;
    // A real pending producer must not read back early. Release its event
    // BEFORE any assertion that could throw, so this test owns no stuck GPU job.
    const auto pending_bytes=[device newBufferWithLength:256 options:MTLResourceStorageModePrivate | MTLResourceHazardTrackingModeTracked];
    const auto gate=[device newSharedEvent];const auto pending=[queue commandBuffer];
    Check(pending_bytes && gate && pending,"Pending fixture allocation failed");
    [pending encodeWaitForEvent:gate value:1];
    const auto pending_blit=[pending blitCommandEncoder];
    Check(pending_blit!=nil,"Pending encoder unavailable");
    [pending_blit copyFromBuffer:shared sourceOffset:0 toBuffer:pending_bytes destinationOffset:0 size:256];
    [pending_blit endEncoding];
    const auto pending_export=MakePrivateByteExport(pending_bytes,pending,9,base,base+256);
    Check(bool(pending_export),"Fresh pending fixture rejected");
    struct ReleasePending {
        id<MTLSharedEvent> event; id<MTLCommandBuffer> command;
        ~ReleasePending() { event.signaledValue=1; if (command.status>=MTLCommandBufferStatusCommitted) [command waitUntilCompleted]; }
    } release_pending{gate,pending};
    [pending commit];
    const bool rejected_pending=!pending_export(queue,pending_bytes,9,base,base+4,tiny);
    gate.signaledValue=1;[pending waitUntilCompleted];
    Check(rejected_pending,"Pending producer exported early");++negatives;
    Check(pending.status==MTLCommandBufferStatusCompleted && !pending.error,"Pending fixture failed");
    std::cout<<"PASS actual Metal private byte export positives="<<positives<<" negatives="<<negatives
             <<" device="<<device.name.UTF8String<<"\n";
    return 0;
} catch (const std::exception& error) {std::cerr<<"FAIL "<<error.what()<<"\n";return 1;} } }
