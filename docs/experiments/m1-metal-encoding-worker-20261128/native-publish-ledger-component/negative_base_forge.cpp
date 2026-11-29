// Expected COMPILE FAILURE: generic caller cannot mint a private base seal.
#include "video_core/renderer_metal/pica_metal_guest_writer.h"
void Forge(Cara::MetalGuestWriter& writer) { writer.native_publish_proof.self=&writer; }
