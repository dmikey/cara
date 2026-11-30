// Syntax/typecheck against ACTUAL production headers; no mock include path.
#include "pica_metal_depth_staging_lease.h"
#include <type_traits>
static_assert(!std::is_copy_constructible_v<Cara::MetalDepthStagingLeasePool>);
static_assert(!std::is_move_constructible_v<Cara::MetalDepthStagingLeasePool>);
static_assert(!std::is_copy_constructible_v<Cara::MetalDepthStagingLeasePool::Lease>);
static_assert(!std::is_move_constructible_v<Cara::MetalDepthStagingLeasePool::Lease>);
// Instantiate the actual receipt-typed interfaces without linking/executing Poll.
void CheckRealTypes(Cara::MetalDepthStagingLeasePool& pool, id<MTLCommandQueue> queue,
                    std::shared_ptr<const Cara::PicaMetalValidationReceipt> validation,
                    std::shared_ptr<const Cara::MetalProducerPredecessors> before) {
    Cara::MetalDepthStagingLeasePool::Lease lease;
    if (pool.Acquire(queue, 4096, lease)) {
        const auto command = [queue commandBuffer];
        lease.Arm(command, validation, before);
    }
}
