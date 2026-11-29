// Expected COMPILE FAILURE: public Track result cannot replace captured dependency identity.
#include "video_core/renderer_metal/pica_metal_submission_queue.h"
void Forge(Cara::PicaMetalSubmissionQueue& queue,const Cara::PicaMetalDrawTicket& ticket) {
    queue.Track(ticket).validation.reset();
}
