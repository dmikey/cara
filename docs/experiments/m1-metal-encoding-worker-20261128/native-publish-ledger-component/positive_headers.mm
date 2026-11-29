// SOURCE ONLY: positive fsyntax probe before interpreting negative access tests.
#include <type_traits>
#include <utility>
#include "video_core/renderer_metal/pica_metal_submission_queue.h"
#include "video_core/renderer_metal/pica_metal_guest_authority.h"
using Queue=Cara::PicaMetalSubmissionQueue;
using Ticket=Cara::PicaMetalDrawTicket;
static_assert(!std::is_copy_constructible_v<Queue> && !std::is_move_constructible_v<Queue>);
static_assert(!std::is_copy_constructible_v<Cara::MetalGuestWriter>);
static_assert(std::is_same_v<decltype(std::declval<Queue&>().Track(std::declval<const Ticket&>())),const Ticket&>);
void GenericReceiptHeaders(id<MTLCommandBuffer> command,id<MTLBuffer> errors) {
    Cara::PicaMetalValidationReceipt generic(command,errors);
    (void)generic;
}
