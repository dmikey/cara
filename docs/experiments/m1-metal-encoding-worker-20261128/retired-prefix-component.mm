#import <Foundation/Foundation.h>
#include <cassert>
#include <thread>
#include <vector>
#include "video_core/renderer_metal/pica_metal_surface_writer.h"

@interface MockCommand : NSObject
@property(nonatomic) MTLCommandBufferStatus phase;
@property(nonatomic) NSUInteger polls;
@property(nonatomic,strong) NSError* failure;
@end
@implementation MockCommand
- (MTLCommandBufferStatus)status { self.polls++; return self.phase; }
- (NSError*)error { self.polls++; return self.failure; }
@end

namespace Cara {
// Test doubles for the receipt boundary. The production receipt implementation
// is unchanged; these tests inject Pending/Failed/Complete into actual snapshot Status.
static PicaMetalCompletion receipt_state = PicaMetalCompletion::Pending;
PicaMetalCompletion PicaMetalValidationReceipt::Poll() const { return receipt_state; }
PicaMetalCompletion PicaMetalValidationReceipt::Wait() const { return receipt_state; }
// Fixture-only friend adapter; this is NOT the production submission queue.
// Production queue control flow is independently bound in SOURCE-REVIEW.
class PicaMetalSubmissionQueue {
public:
 static std::shared_ptr<const MetalProducerPredecessors> Snapshot(
     MetalProducerPredecessors::Commands c, MetalProducerPredecessors::Validations v,
     std::size_t n, std::shared_ptr<const MetalRetiredPrefix> p, u64 serial) {
   return std::make_shared<MetalProducerPredecessors>(
     std::move(c),std::move(v),n,MetalProducerPredecessors::QueueCertificate{std::move(p),serial});
 }
};
}
int main(int argc, char** argv) {
 assert(argc==2); const bool cached=std::string_view(argv[1])=="1";
 setenv("CARA_METAL_CACHE_COMPLETED_PREDECESSORS",cached?"1":"0",1);
 @autoreleasepool {
 using namespace Cara;
 auto prefix=std::make_shared<MetalRetiredPrefix>();
 assert(!prefix->Covers(0) && !prefix->Covers(1));
 assert(!prefix->RetireNext(0) && !prefix->RetireNext(2));
 MockCommand* command=[MockCommand new]; command.phase=MTLCommandBufferStatusCommitted;
 MetalProducerPredecessors::Commands c{};c[0]=(id<MTLCommandBuffer>)command;
 MetalProducerPredecessors::Validations v{};
 auto snap=PicaMetalSubmissionQueue::Snapshot(c,v,1,prefix,1);
 assert(snap->Status()==MetalGuestWriteStatus::Pending);
 assert(!prefix->Covers(1));
 command.phase=MTLCommandBufferStatusError;
 assert(PicaMetalSubmissionQueue::Snapshot(c,v,1,prefix,1)->Status()==MetalGuestWriteStatus::Failed);
 assert(!prefix->Covers(1)); // failed/pending retirement never certified by the queue
 command.phase=MTLCommandBufferStatusCompleted;
 assert(prefix->RetireNext(1) && !prefix->RetireNext(1));
 const auto before=command.polls;
 assert(snap->Status()==MetalGuestWriteStatus::Complete && command.polls==before);
 if(cached) { assert(snap->Wait()); assert(command.polls==before); }
 auto other=std::make_shared<MetalRetiredPrefix>();
 auto isolated=PicaMetalSubmissionQueue::Snapshot(c,v,1,other,1);
 command.phase=MTLCommandBufferStatusCommitted;
 assert(isolated->Status()==MetalGuestWriteStatus::Pending); // no cross-queue success
 auto second=PicaMetalSubmissionQueue::Snapshot(c,v,1,prefix,2);
 assert(second->Status()==MetalGuestWriteStatus::Pending); // no later-serial success
 command.phase=MTLCommandBufferStatusNotEnqueued;
 MetalProducerPredecessors generic(c,v,1);
 assert(generic.Status()==MetalGuestWriteStatus::Failed); // custom/uncommitted can't attach proof
 command.phase=MTLCommandBufferStatusCompleted;
 command.failure=[NSError errorWithDomain:@"test" code:1 userInfo:nil];
 assert(second->Status()==MetalGuestWriteStatus::Failed);command.failure=nil;
 auto receipt=std::make_shared<PicaMetalValidationReceipt>((id<MTLCommandBuffer>)command,(id<MTLBuffer>)nil);
 v[0]=receipt;
 auto checked=PicaMetalSubmissionQueue::Snapshot(c,v,1,other,1);
 receipt_state=PicaMetalCompletion::Pending;assert(checked->Status()==MetalGuestWriteStatus::Pending);
 receipt_state=PicaMetalCompletion::Failed;assert(PicaMetalSubmissionQueue::Snapshot(c,v,1,other,1)->Status()==MetalGuestWriteStatus::Failed);
 receipt_state=PicaMetalCompletion::Complete;assert(checked->Status()==MetalGuestWriteStatus::Complete);
 MockCommand* different=[MockCommand new];different.phase=MTLCommandBufferStatusCompleted;
 v[0]=std::make_shared<PicaMetalValidationReceipt>((id<MTLCommandBuffer>)different,(id<MTLBuffer>)nil);
 assert(PicaMetalSubmissionQueue::Snapshot(c,v,1,other,1)->Status()==MetalGuestWriteStatus::Failed);
 assert(PicaMetalSubmissionQueue::Snapshot(c,{},33,prefix,1)->Status()==MetalGuestWriteStatus::Failed);
 MetalProducerPredecessors missing({}, {}, 1);assert(missing.Status()==MetalGuestWriteStatus::Failed);
 auto racing=std::make_shared<MetalRetiredPrefix>();
 std::vector<std::thread> readers;
 for(int i=0;i<4;++i)readers.emplace_back([racing]{for(unsigned n=1;n<=256;++n){while(!racing->Covers(n))std::this_thread::yield();assert(!racing->Covers(257));}});
 for(unsigned n=1;n<=256;++n)assert(racing->RetireNext(n));
 for(auto& t:readers)t.join();
 assert(!racing->RetireNext(255) && !racing->RetireNext(258));
 assert(racing->FirstUse() && !racing->FirstUse());
 prefix.reset();assert(snap->Status()==MetalGuestWriteStatus::Complete); // snapshot owns its proof
 std::puts("PASS actual predecessor header + ordered retirement helper: pending/error/uncommitted/receipt/mismatch/range/serial/queue/lifetime/concurrent-reader guards; mocked receipt boundary, no GPU or production queue execution");
} }
