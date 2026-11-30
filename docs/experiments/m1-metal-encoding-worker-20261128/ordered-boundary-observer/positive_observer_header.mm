// Actual new runtime header syntax only; no initialization/native/GPU work.
#include "video_core/renderer_metal/pica_metal_ordered_boundary_observer.h"
static_assert(sizeof(Cara::OrderedBoundary::Event)==128);
static_assert(Cara::OrderedBoundary::StartFrame==2704 && Cara::OrderedBoundary::EndFrame==2709);
