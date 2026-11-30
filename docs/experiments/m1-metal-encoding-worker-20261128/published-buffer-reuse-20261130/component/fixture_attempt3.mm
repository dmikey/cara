// Real Metal allocations/commands/blits; explicitly SYNTHETIC dependency adapters.
// No game draw, production Poll execution, renderer build or performance claim.
#import <Foundation/Foundation.h>
#include "pica_metal_published_buffer_lease.h"
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <vector>

namespace {
using Pool = Cara::MetalPublishedBufferPool;
using Dependencies = Cara::SyntheticDependencyState;
constexpr NSUInteger Bytes = 4096;
unsigned checks = 0, cases = 0;
void Check(bool value, const char* reason) {
    ++checks;
    if (!value) throw std::runtime_error(reason);
}
bool Zero(id<MTLBuffer> buffer) {
    if (!buffer || !buffer.contents) return false;
    const auto* bytes = static_cast<const unsigned char*>(buffer.contents);
    for (NSUInteger i = 0; i < buffer.length; ++i) if (bytes[i]) return false;
    return true;
}
struct Work {
    id<MTLCommandBuffer> command = nil;
    id<MTLBuffer> output = nil;
    std::shared_ptr<Dependencies> state = std::make_shared<Dependencies>();
    std::shared_ptr<const Cara::PicaMetalValidationReceipt> validation;
    std::shared_ptr<const Cara::MetalProducerPredecessors> before;
};
Work Blit(id<MTLCommandQueue> queue, id<MTLBuffer> source,
          id<MTLCommandBuffer> command = nil) {
    Work work;
    work.command = command ? command : [queue commandBuffer];
    work.output = [queue.device newBufferWithLength:Bytes options:MTLResourceStorageModeShared];
    Check(work.command && work.output && work.command.retainedReferences, "Real command and output buffer");
    const auto encoder = [work.command blitCommandEncoder];
    Check(encoder != nil, "Real finite Metal blit encoder");
    [encoder copyFromBuffer:source sourceOffset:0 toBuffer:work.output destinationOffset:0 size:Bytes];
    [encoder endEncoding];
    work.validation = std::make_shared<Cara::PicaMetalValidationReceipt>(work.command, work.state);
    work.before = std::make_shared<Cara::MetalProducerPredecessors>(work.state);
    return work;
}
void CheckBytes(const Work& work, unsigned char expected) {
    Check(work.command.status == MTLCommandBufferStatusCompleted && !work.command.error,
          "Real Metal blit completed without driver error");
    const auto* bytes = static_cast<const unsigned char*>(work.output.contents);
    Check(bytes != nullptr, "Real output CPU mapping");
    bool exact = true;
    for (NSUInteger i = 0; i < Bytes; ++i) exact &= bytes[i] == expected;
    Check(exact, "Every GPU-copied byte matches before backing reuse");
}
void Finish(Pool& pool, Work& work, unsigned char expected, bool bind = true) {
    [work.command commit];
    if (bind) pool.Bind(work.command, work.validation, work.before);
    [work.command waitUntilCompleted]; // Finite component work; outer child has a strict deadline.
    CheckBytes(work, expected);
}
id<MTLBuffer> Acquire(Pool& pool, id<MTLCommandQueue> queue, Pool::Lease& lease,
                      __strong id<MTLCommandBuffer>& producer) {
    producer = [queue commandBuffer];
    const auto buffer = pool.Acquire(queue, Bytes, producer, lease);
    Check(buffer && lease && Zero(buffer), "New/reused real backing is completely zeroed");
    Check(pool.Hold(buffer) == lease && lease->Generation() > 0, "Exact logical generation token");
    return buffer;
}
void Protected(Pool& pool, id<MTLCommandQueue> queue, id<MTLBuffer> first) {
    Pool::Lease lease;
    const auto command = [queue commandBuffer];
    const auto buffer = pool.Acquire(queue, Bytes, command, lease);
    Check(!buffer || buffer != first, "Busy, held or uncertified backing cannot be reused");
    if (buffer) Check(Zero(buffer), "Fresh fallback candidate fully zeroed");
    // Deliberately uncommitted: its registration remains unbound and cannot recycle.
}
void Reused(Pool& pool, id<MTLCommandQueue> queue, id<MTLBuffer> first,
            std::uint64_t generation = 0) {
    Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto buffer = Acquire(pool, queue, lease, producer);
    Check(buffer == first, "Exact successful physical backing reused");
    if (generation) Check(lease->Generation() > generation, "New logical generation is nonrecycled");
}
void LogicalPins(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    const auto generation = lease->Generation();
    std::memset(first.contents, 0x51, Bytes);
    auto work = Blit(queue, first, producer); Finish(pool, work, 0x51);
    std::function<void()> exporter = [held = lease, first] { (void)held; (void)first.contents; };
    Pool::Lease cache = lease;
    lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().retired == 1, "Completed proof graph retires while logical copies remain");
    exporter = {}; Protected(pool, queue, first);
    cache.reset(); Reused(pool, queue, first, generation);
}
void TwoConsumers(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    std::memset(first.contents, 0x32, Bytes);
    auto original = Blit(queue, first, producer); Finish(pool, original, 0x32);
    const auto one_command = [queue commandBuffer]; pool.Register(first, one_command);
    auto one = Blit(queue, first, one_command);
    const auto two_command = [queue commandBuffer]; pool.Register(first, two_command);
    auto two = Blit(queue, first, two_command);
    two.state->validation = Cara::PicaMetalCompletion::Pending;
    Finish(pool, one, 0x32); Finish(pool, two, 0x32); lease.reset();
    Protected(pool, queue, first);
    Check(two.state->validation_polls > 0, "SYNTHETIC second consumer proof blocks actual completed command");
    two.state->validation = Cara::PicaMetalCompletion::Complete;
    Reused(pool, queue, first);
}
void PendingPredecessor(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    auto work = Blit(queue, first, producer);
    work.state->predecessor = Cara::MetalGuestWriteStatus::Pending;
    Finish(pool, work, 0); lease.reset(); Protected(pool, queue, first);
    Check(work.state->predecessor_polls > 0 && work.state->validation_polls == 0,
          "SYNTHETIC pending predecessor blocks before validation Poll");
    work.state->predecessor = Cara::MetalGuestWriteStatus::Complete;
    Reused(pool, queue, first);
}
void UncommittedAndLateBind(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    std::memset(first.contents, 0x41, Bytes); auto work = Blit(queue, first, producer);
    lease.reset(); Protected(pool, queue, first);
    Check(work.state->predecessor_polls == 0 && work.state->validation_polls == 0,
          "No dependency Poll on uncommitted producer");
    Finish(pool, work, 0x41, false); Protected(pool, queue, first);
    Check(work.state->predecessor_polls == 0, "Completed command alone does not replace final Bind");
    work.state->validation = Cara::PicaMetalCompletion::Pending;
    pool.Bind(work.command, work.validation, work.before); Protected(pool, queue, first);
    work.state->validation = Cara::PicaMetalCompletion::Complete; Reused(pool, queue, first);
}
void DependencyFailure(id<MTLCommandQueue> queue, bool predecessor) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    std::memset(first.contents, 0x22, Bytes); auto work = Blit(queue, first, producer);
    Finish(pool, work, 0x22); lease.reset();
    if (predecessor) work.state->predecessor = Cara::MetalGuestWriteStatus::Failed;
    else work.state->validation = Cara::PicaMetalCompletion::Failed;
    Protected(pool, queue, first);
    Check(pool.Stats().poisoned == 1, "SYNTHETIC failed proof permanently quarantines backing");
}
void WrongReceipt(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    std::memset(first.contents, 0x23, Bytes); auto work = Blit(queue, first, producer);
    Finish(pool, work, 0x23, false);
    const auto other = [queue commandBuffer];
    const auto wrong = std::make_shared<Cara::PicaMetalValidationReceipt>(other, work.state);
    pool.Bind(producer, wrong, work.before); lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().poisoned == 1, "Wrong exact receipt command poisons without issuing a GPU fault");
}
void DuplicateRegistration(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    pool.Register(first, producer); pool.Register(first, producer);
    Check(pool.Stats().registrations == 1, "Same-command use is deduplicated before final proof binding");
    auto work = Blit(queue, first, producer); Finish(pool, work, 0); lease.reset();
    Reused(pool, queue, first);
}
void DuplicateDoesNotRepoll(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    auto original = Blit(queue, first, producer);
    original.state->validation = Cara::PicaMetalCompletion::Pending;
    Finish(pool, original, 0);
    const auto consumer_command = [queue commandBuffer]; pool.Register(first, consumer_command);
    auto consumer = Blit(queue, first, consumer_command);
    const auto polls = original.state->validation_polls;
    Check(polls > 0, "First new use attempts normal prior proof retirement");
    pool.Register(first, consumer.command); pool.Register(first, consumer.command);
    Check(original.state->validation_polls == polls,
          "Repeated striped same-command registrations do not repoll old proofs");
    Finish(pool, consumer, 0); lease.reset();
    original.state->validation = Cara::PicaMetalCompletion::Complete;
    Reused(pool, queue, first);
}
void DuplicateBind(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    auto work = Blit(queue, first, producer); Finish(pool, work, 0);
    pool.Bind(producer, work.validation, work.before); lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().poisoned == 1, "Second final Bind cannot overwrite original proof obligations");
}
void SynchronousObligation(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    pool.RequireSynchronous(producer);
    std::memset(first.contents, 0x54, Bytes); auto work = Blit(queue, first, producer);
    Finish(pool, work, 0x54); lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().retired == 0, "Missing original synchronous-success certificate blocks reuse");
    pool.AcceptSynchronous(producer); Reused(pool, queue, first);
}
void InvalidSynchronousAccept(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer); pool.RequireSynchronous(producer);
    pool.AcceptSynchronous(producer); lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().poisoned == 1, "Uncommitted/unbound synchronous acceptance quarantined");
}
void ProofCycle(id<MTLCommandQueue> queue, bool destroy_pool) {
    ++cases; auto pool = std::make_unique<Pool>(); Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(*pool, queue, lease, producer);
    auto work = Blit(queue, first, producer);
    work.state->retained_logical = [held = lease] { (void)held; };
    std::weak_ptr<const Pool::LogicalLease> weak = lease;
    Finish(*pool, work, 0); lease.reset();
    work.validation.reset(); work.before.reset(); work.state.reset();
    Check(!weak.expired(), "Explicit SYNTHETIC receipt-to-lease cycle retained before retirement");
    if (destroy_pool) {
        pool.reset(); Check(weak.expired(), "Pool teardown breaks its auxiliary proof/lease cycle");
    } else {
        Reused(*pool, queue, first); // Retires proofs before logical-release test.
        Check(weak.expired(), "Successful proof retirement releases old generation cycle");
    }
}
void OffThreadRelease(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    auto work = Blit(queue, first, producer); Finish(pool, work, 0);
    std::thread exporter([held = std::move(lease)]() mutable { held.reset(); }); exporter.join();
    Reused(pool, queue, first);
}
void RegistryExhaustion(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    // This is a logical-registration bound, not a Metal queue-capacity test.
    // Default Metal queues allow only64 NON-COMPLETED command buffers. Complete
    // every finite real blit, while clearly SYNTHETIC Pending receipt states
    // keep its registration outstanding in the production helper.
    std::vector<Work> work;
    auto original = Blit(queue, first, producer);
    original.state->validation = Cara::PicaMetalCompletion::Pending;
    Finish(pool, original, 0); work.push_back(std::move(original));
    for (unsigned i = 0; i < 64; ++i) {
        const auto command = [queue commandBuffer]; Check(command != nil, "Real finite registry test command");
        pool.Register(first, command); // Always before the first encoder bind.
        auto consumer = Blit(queue, first, command);
        consumer.state->validation = Cara::PicaMetalCompletion::Pending;
        Finish(pool, consumer, 0); work.push_back(std::move(consumer));
    }
    Check(pool.Stats().registrations == 64 && pool.Stats().poisoned == 1,
          "65th logical consumer quarantines registry; every real GPU blit still completes");
    lease.reset(); Protected(pool, queue, first);
}
void SlotExhaustion(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; std::vector<Pool::Lease> leases;
    for (unsigned i = 0; i < 16; ++i) {
        Pool::Lease lease; id<MTLCommandBuffer> producer; Acquire(pool, queue, lease, producer);
        leases.push_back(std::move(lease));
    }
    Pool::Lease denied; const auto command = [queue commandBuffer];
    Check(!pool.Acquire(queue, Bytes, command, denied), "17th occupied-slot request returns fresh fallback");
    Check(pool.Stats().new_backings == 16 && pool.Stats().exhausted == 1 &&
          pool.Stats().allocated_bytes <= 32 * 1024 * 1024 && !pool.Stats().overflow,
          "Bounded occupied backing and exact exhaustion accounting");
}
void Admission(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; const auto command = [queue commandBuffer];
    Check(!pool.Acquire(nil, Bytes, command, lease), "Nil queue rejected");
    Check(!pool.Acquire(queue, 0, command, lease), "Zero length rejected");
    Check(!pool.Acquire(queue, 2 * 1024 * 1024 + 1, command, lease), "Oversized backing rejected");
    const auto other = [queue.device newCommandQueue];
    Check(!pool.Acquire(other, Bytes, [other commandBuffer], lease), "Another queue cannot acquire pool backing");
    Check(pool.Stats().new_backings == 0 && pool.Stats().declined == 2, "Admission failures allocate no backing");
}
void InvalidConsumer(id<MTLCommandQueue> queue, bool unretained) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    const auto other = [queue.device newCommandQueue];
    const auto command = unretained ? [queue commandBufferWithUnretainedReferences] : [other commandBuffer];
    pool.Register(first, command); lease.reset(); Protected(pool, queue, first);
    Check(pool.Stats().poisoned == 1, "Wrong-queue or unretained consumer permanently quarantined");
}
void UnsupportedRequestRetires(id<MTLCommandQueue> queue) {
    ++cases; Pool pool; Pool::Lease lease; id<MTLCommandBuffer> producer;
    const auto first = Acquire(pool, queue, lease, producer);
    auto work = Blit(queue, first, producer); Finish(pool, work, 0); lease.reset();
    Pool::Lease denied;
    Check(!pool.Acquire(queue, 2 * 1024 * 1024 + 1, [queue commandBuffer], denied), "Unsupported later size rejected");
    Check(pool.Stats().retired == 1, "All completed proof graphs retire before size rejection");
}
}
// Drain autoreleased abandoned commands after EACH named test, not only at
// process exit. Progress identifies any future timeout without changing bounds.
#define RUN_CASE(name, ...) do { \
    std::printf("START %s\n", name); std::fflush(stdout); \
    @autoreleasepool { __VA_ARGS__; } \
    std::printf("END %s\n", name); std::fflush(stdout); \
} while (false)

int main(int argc, char** argv) {
    @autoreleasepool {
        try {
            Check(argc == 2, "Explicit fixture mode");
            const bool on = std::string_view(argv[1]) == "on";
            Check(on || std::string_view(argv[1]) == "off", "Known fixture mode");
            const auto device = MTLCreateSystemDefaultDevice(); const auto queue = [device newCommandQueue];
            Check(device && queue, "Actual physical Metal device and queue");
            Pool policy; Check(policy.Requested() == on, "Immutable exact environment flag");
            if (!on) {
                ++cases; Pool::Lease lease; const auto command = [queue commandBuffer];
                Check(!policy.Acquire(queue, Bytes, command, lease), "OFF does not allocate/reuse/clear helper backing");
                Check(policy.Stats().requests == 0 && policy.Stats().new_backings == 0 &&
                      policy.Stats().zeroed_bytes == 0, "OFF accounting stays unchanged");
            } else {
                RUN_CASE("LogicalPins", LogicalPins(queue));
                RUN_CASE("TwoConsumers", TwoConsumers(queue));
                RUN_CASE("PendingPredecessor", PendingPredecessor(queue));
                RUN_CASE("UncommittedAndLateBind", UncommittedAndLateBind(queue));
                RUN_CASE("PredecessorFailure", DependencyFailure(queue, true));
                RUN_CASE("ValidationFailure", DependencyFailure(queue, false));
                RUN_CASE("WrongReceipt", WrongReceipt(queue));
                RUN_CASE("DuplicateRegistration", DuplicateRegistration(queue));
                RUN_CASE("DuplicateDoesNotRepoll", DuplicateDoesNotRepoll(queue));
                RUN_CASE("DuplicateBind", DuplicateBind(queue));
                RUN_CASE("SynchronousObligation", SynchronousObligation(queue));
                RUN_CASE("InvalidSynchronousAccept", InvalidSynchronousAccept(queue));
                RUN_CASE("ProofCycleRetirement", ProofCycle(queue, false));
                RUN_CASE("ProofCycleTeardown", ProofCycle(queue, true));
                RUN_CASE("OffThreadRelease", OffThreadRelease(queue));
                RUN_CASE("RegistryExhaustion", RegistryExhaustion(queue));
                RUN_CASE("SlotExhaustion", SlotExhaustion(queue));
                RUN_CASE("Admission", Admission(queue));
                RUN_CASE("UnretainedConsumer", InvalidConsumer(queue, true));
                RUN_CASE("WrongQueueConsumer", InvalidConsumer(queue, false));
                RUN_CASE("UnsupportedRequestRetires", UnsupportedRequestRetires(queue));
            }
            std::printf("PASS %u checks across %u named cases; REAL Metal buffer/blit lifecycle; SYNTHETIC dependencies; mode=%s\n",
                        checks, cases, argv[1]);
            return 0;
        } catch (const std::exception& error) {
            std::fprintf(stderr, "FAIL component: %s\n", error.what()); return 1;
        }
    }
}
