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
}
