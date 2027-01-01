// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <array>

namespace Cara {

struct LCDPresentationRect {
    int x, y, width, height;
};

// Both rectangles are in OpenGL's lower-left coordinates within the 400×480
// composited game framebuffer. The lower screen has 40 pixels of side padding.
constexpr std::array LCDPresentationRects{
    LCDPresentationRect{0, 240, 400, 240},
    LCDPresentationRect{40, 0, 320, 240},
};

constexpr int LCDUpscaleFactor(long preference) {
    return preference == 2 || preference == 4 ? static_cast<int>(preference) : 1;
}

constexpr bool FinalScaleIsIntegral(int width, int height, int fit_width, int fit_height) {
    return width > 0 && height > 0 && fit_width >= width && fit_height >= height && fit_width % width == 0 &&
           fit_height % height == 0 && fit_width / width == fit_height / height;
}

// A GL_LINEAR blit filters across a source subrectangle boundary. Restore
// only those destination columns whose footprint spans the two top eyes.
// Preserve the full-width phase and the existing vertical filter. Each repair
// maps a single source texel center to one destination pixel center.
template <typename Blit>
inline void RepairStereoSeam(bool stereo, unsigned screen, bool linear,
                             int source_width, int output_width, Blit blit) {
    if (!stereo || screen != 0 || !linear || source_width <= 0 || output_width <= 0)
        return;
    const int center = output_width / 2;
    // Pixel center (x + 1/2) maps to (x + 1/2) * source_width / output_width.
    // It needs clamping exactly when it lies less than half a texel from center.
    const auto crosses = [=](int x) {
        const auto delta = 2LL * x + 1 - output_width;
        return (delta < 0 ? -delta : delta) * source_width < output_width;
    };
    for (int x = center - 1; x >= 0 && crosses(x); --x)
        blit(source_width / 2 - 1, x);
    // Odd output widths assign the exact center to the right eye, as in Motion.
    for (int x = center; x < output_width && crosses(x); ++x)
        blit(source_width / 2, x);
}

} // namespace Cara
