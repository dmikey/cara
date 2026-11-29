// Expected COMPILE FAILURE: private native error-storage key is Lane-only.
#include "video_core/renderer_metal/pica_metal_draw_group.h"
void Forge() { Cara::PicaMetalValidationReceipt::NativeFactoryValidation key{}; }
