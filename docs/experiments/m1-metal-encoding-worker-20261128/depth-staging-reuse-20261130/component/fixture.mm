// Real Metal buffers/command blits + CLEARLY SYNTHETIC dependency adapters.
// No PICA/game draw, engine start, actual production Poll, or performance claim.
#import <Foundation/Foundation.h>
#include "pica_metal_depth_staging_lease.h"
#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using Pool = Cara::MetalDepthStagingLeasePool;
using State = Cara::SyntheticDependencyState;
constexpr NSUInteger Bytes = 4096;
unsigned checks = 0;
void Check(bool value, const char* reason) {
    ++checks;
    if (!value) throw std::runtime_error(reason);
}
bool Zero(id<MTLBuffer> buffer) {
    if (!buffer || !buffer.contents) return false;
    const auto* data = static_cast<const unsigned char*>(buffer.contents);
    for (NSUInteger i=0; i<buffer.length; ++i) if (data[i]) return false;
    return true;
}
struct Work {
    id<MTLCommandBuffer> command;
    id<MTLBuffer> output;
    std::shared_ptr<State> state = std::make_shared<State>();
    std::shared_ptr<const Cara::PicaMetalValidationReceipt> validation;
    std::shared_ptr<const Cara::MetalProducerPredecessors> before;
};
Work Encode(id<MTLCommandQueue> queue, id<MTLBuffer> source, Pool::Lease& lease,
            bool synchronous=false) {
    Work work;
    work.output = [queue.device newBufferWithLength:Bytes options:MTLResourceStorageModeShared];
    work.command = [queue commandBuffer];
    Check(work.output && work.command && work.command.retainedReferences, "Actual retained Metal command/resources");
    const auto blit = [work.command blitCommandEncoder];
    Check(blit != nil, "Actual Metal blit encoder");
    [blit copyFromBuffer:source sourceOffset:0 toBuffer:work.output destinationOffset:0 size:Bytes];
    [blit endEncoding];
    work.before = std::make_shared<Cara::MetalProducerPredecessors>(work.state);
    if (!synchronous)
        work.validation = std::make_shared<Cara::PicaMetalValidationReceipt>(work.command, work.state);
    lease.Arm(work.command, work.validation, work.before);
    return work;
}
void Complete(Work& work, unsigned char pattern) {
    [work.command commit];
    [work.command waitUntilCompleted]; // Component consumer only; external owned-child bound required.
    Check(work.command.status == MTLCommandBufferStatusCompleted && !work.command.error,
          "Actual GPU copy completed without error");
    const auto* data = static_cast<const unsigned char*>(work.output.contents);
    Check(data != nullptr, "Actual GPU output CPU visible");
    for (NSUInteger i=0; i<Bytes; ++i) Check(data[i] == pattern, "Exact GPU bytes before any reuse");
}
void PoisonProbe(Pool& pool, id<MTLCommandQueue> queue, id<MTLBuffer> protected_buffer) {
    Pool::Lease probe;
    const auto other = pool.Acquire(queue, Bytes, probe);
    Check(!other || other != protected_buffer, "Busy/uncertified backing never returned");
    if (other) Check(Zero(other), "New probe full span zero");
    // Intentional abandonment poisons this occupied slot.
}
void MainLifecycle(id<MTLCommandQueue> queue) {
    Pool pool; id<MTLBuffer> first; Work work;
    {
        Pool::Lease lease;
        first = pool.Acquire(queue, Bytes, lease);
        Check(first && Zero(first), "Actual first pool buffer full zero");
        std::memset(first.contents, 0x51, Bytes);
        work = Encode(queue, first, lease);
        work.state->predecessor = Cara::MetalGuestWriteStatus::Pending;
        work.state->validation = Cara::PicaMetalCompletion::Pending;
        PoisonProbe(pool, queue, first); // Active CPU lease.
        Check(work.state->validation_polls == 0, "No Poll while CPU lease active");
    }
    PoisonProbe(pool, queue, first); // Exact command remains NotEnqueued.
    Check(work.state->validation_polls == 0 && work.state->predecessor_polls == 0,
          "No dependency Poll on uncommitted command");
    Complete(work, 0x51);
    PoisonProbe(pool, queue, first); // GPU done but predecessor Pending.
    Check(work.state->predecessor_polls > 0 && work.state->validation_polls == 0,
          "Pending predecessor blocks before validation");
    work.state->predecessor = Cara::MetalGuestWriteStatus::Complete;
    {
        Pool::Lease probe;
        Check(!pool.Acquire(queue, Bytes, probe), "Pending validation + four occupied slots exhaust safely");
    }
    Check(work.state->validation_polls > 0, "SYNTHETIC validation gate exercised");
    work.state->validation = Cara::PicaMetalCompletion::Complete;
    {
        Pool::Lease reused;
        const auto buffer = pool.Acquire(queue, Bytes, reused);
        Check(buffer == first && Zero(buffer), "Actual completed buffer reused and fully cleared");
    }
    const auto& stats = pool.Stats();
    Check(stats.reuses == 1 && stats.new_backings == 4 && stats.poisoned == 4,
          "Reuse/new/abandon counters exact");
    Check(stats.exhaustion == 1 && stats.full_zero_bytes == 5*Bytes && !stats.overflow,
          "Exhaustion/fullzero/overflow counters exact");
    Check(stats.highwater_own_allocated_bytes <= 4*1024*1024 && stats.retired_graphs == 1,
          "Own backing bound and terminal metadata retirement");
}
void Failure(id<MTLCommandQueue> queue, bool fail_predecessor) {
    Pool pool; id<MTLBuffer> first; Work work;
    {
        Pool::Lease lease; first = pool.Acquire(queue, Bytes, lease);
        Check(first != nil, "Failure case real buffer");
        std::memset(first.contents, 0x22, Bytes); work=Encode(queue, first, lease);
        Complete(work, 0x22);
    }
    if (fail_predecessor) work.state->predecessor = Cara::MetalGuestWriteStatus::Failed;
    else work.state->validation = Cara::PicaMetalCompletion::Failed;
    PoisonProbe(pool, queue, first);
    Check(pool.Stats().poisoned == 2, "SYNTHETIC failed dependency + abandoned probe poison");
}
void HeldAfterGPU(id<MTLCommandQueue> queue) {
    Pool pool; Work work; Pool::Lease lease;
    const auto first=pool.Acquire(queue, Bytes, lease);
    Check(first != nil, "Held CPU lease real buffer");
    std::memset(first.contents, 0x33, Bytes);work=Encode(queue,first,lease);Complete(work,0x33);
    PoisonProbe(pool,queue,first);
    Check(work.state->validation_polls==0, "CPU lease blocks reuse even after GPU completes");
}
void SynchronousAndRetireAll(id<MTLCommandQueue> queue) {
    Pool pool; Work work; id<MTLBuffer> first;
    {
        Pool::Lease lease; first=pool.Acquire(queue,Bytes,lease);Check(first!=nil,"Sync real buffer");
        std::memset(first.contents,0x44,Bytes);work=Encode(queue,first,lease,true);Complete(work,0x44);
        // Deliberately no original synchronous-success certificate yet.
    }
    PoisonProbe(pool,queue,first);
    Check(pool.Stats().retired_graphs==0,"Null validation does not imply synchronous success");
    // A separate successful case exercises the explicit certificate.
    Pool certified; Work success;
    {
        Pool::Lease lease;const auto buffer=certified.Acquire(queue,Bytes,lease);Check(buffer!=nil,"Certified sync buffer");
        std::memset(buffer.contents,0x45,Bytes);success=Encode(queue,buffer,lease,true);Complete(success,0x45);
        lease.AcceptSynchronousValidation();
    }
    Pool::Lease unsupported;
    Check(!certified.Acquire(queue,2*1024*1024,unsupported),"Unsupported size retains fresh fallback");
    Check(certified.Stats().retired_graphs==1 && certified.Stats().declines==1,
          "Retire completed metadata on ALL slots before size rejection");
}
}
int main(int argc,char** argv) {
    @autoreleasepool {
        try {
            Check(argc==2,"Explicit OFF or ON fixture mode");
            const auto device=MTLCreateSystemDefaultDevice();const auto queue=[device newCommandQueue];
            Check(device && queue,"Actual physical Metal device and queue");
            const bool on=std::string_view(argv[1])=="on";
            Check(on || std::string_view(argv[1])=="off","Known fixture mode");
            Pool policy;
            Check(policy.Requested()==on,"Exact environment policy expected");
            if (!on) {
                Pool::Lease lease;Check(!policy.Acquire(queue,Bytes,lease),"Flag OFF does not allocate");
                Check(policy.Stats().requests==0 && policy.Stats().new_backings==0 &&
                      policy.Stats().full_zero_bytes==0,"Flag OFF counters unchanged");
            } else {
                MainLifecycle(queue);Failure(queue,true);Failure(queue,false);
                HeldAfterGPU(queue);SynchronousAndRetireAll(queue);
            }
            std::printf("PASS %u checks; REAL Metal buffer/blit lifecycle; SYNTHETIC dependencies; mode=%s\n",checks,argv[1]);
            return 0;
        } catch(const std::exception& error) {
            std::fprintf(stderr,"FAIL component: %s\n",error.what());return 1;
        }
    }
}
