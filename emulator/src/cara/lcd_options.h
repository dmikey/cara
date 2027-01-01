// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
namespace Cara {
// Configure before the renderer starts. Never change a live framebuffer layout.
struct LCDOptions {
    bool lcd = false;
    bool smooth = false;
    bool stereo = false;
};
inline LCDOptions lcd_options;
#if defined(CARA_PRIVATE_MOTION) || (defined(CARA_IOS) && defined(CARA_IOS_GLES))
// The GLES producer calls SwapBuffers synchronously on this thread. This is
// the validated layout of the current atlas, independent of slider preference.
inline thread_local bool stereo_atlas = false;
#endif
}
