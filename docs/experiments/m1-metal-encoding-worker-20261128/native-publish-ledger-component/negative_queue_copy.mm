// Expected COMPILE FAILURE: independent queue lifetime/serial cannot be cloned.
#include "video_core/renderer_metal/pica_metal_submission_queue.h"
void Forge(const Cara::PicaMetalSubmissionQueue& queue) { Cara::PicaMetalSubmissionQueue copy(queue); }
