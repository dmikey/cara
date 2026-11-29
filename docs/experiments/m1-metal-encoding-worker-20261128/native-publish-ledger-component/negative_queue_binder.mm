// Expected COMPILE FAILURE: public/generic caller cannot bind writer seals.
#include "video_core/renderer_metal/pica_metal_submission_queue.h"
void Forge(Cara::PicaMetalSubmissionQueue& queue) { queue.SealNativeWrites({}); }
