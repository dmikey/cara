// Exact production helper + ACTUAL receipt headers; syntax only, no Poll link/run.
#include "pica_metal_published_buffer_lease.h"
#include <type_traits>
static_assert(!std::is_copy_constructible_v<Cara::MetalPublishedBufferPool>);
static_assert(!std::is_copy_constructible_v<Cara::MetalPublishedBufferPool::LogicalLease>);
void RealInterfaces(Cara::MetalPublishedBufferPool& pool, id<MTLCommandQueue> queue,
    id<MTLCommandBuffer> command,
    std::shared_ptr<const Cara::PicaMetalValidationReceipt> validation,
    std::shared_ptr<const Cara::MetalProducerPredecessors> before) {
    Cara::MetalPublishedBufferPool::Lease lease;
    const auto buffer = pool.Acquire(queue, 4096, command, lease);
    pool.Register(buffer, command);
    pool.RequireSynchronous(command);
    if (pool.HasUses(command)) pool.Bind(command, validation, before);
    pool.AcceptSynchronous(command);
    const auto held = pool.Hold(buffer);
    if (held) (void)held->Generation();
}
