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

// The LCDs share an atlas. In a fractional enlargement, linear filtering
// can reach across their common row or into the lower panel's side padding.
// Source coordinates are absolute. Destination coordinates are panel-local.
template <typename Blit>
inline void RepairLCDEdges(bool stereo, unsigned screen, bool linear, int scale,
                           int dw, int dh, Blit blit) {
    if (!linear || dw <= 0 || dh <= 0 || scale <= 0 || screen >= LCDPresentationRects.size())
        return;
    const auto rect = LCDPresentationRects[screen];
    const int x = rect.x * scale, y = rect.y * scale;
    const int w = rect.width * scale, h = rect.height * scale;
    // Pixel i counting inward samples (i + 0.5) * h / dh from the edge.
    const auto rows = [&](auto draw) {
        for (int i = 0; (2LL * i + 1) * h < dh; ++i)
            draw(screen ? y + h - 1 : y, screen ? dh - 1 - i : i);
    };
    rows([&](int sy, int dy) {
        blit(x, sy, x + w, sy + 1, 0, dy, dw, dy + 1);
    });
    const auto column = [&](int sx, int dx) {
        blit(sx, y, sx + 1, y + h, dx, 0, dx + 1, dh);
        // At intersections both filter axes must sample a texel center.
        rows([&](int sy, int dy) {
            blit(sx, sy, sx + 1, sy + 1, dx, dy, dx + 1, dy + 1);
        });
    };
    if (screen == 0) {
        RepairStereoSeam(stereo, screen, true, w, dw, column);
    } else {
        for (int i = 0; (2LL * i + 1) * w < dw; ++i) {
            column(x, i);
            column(x + w - 1, dw - 1 - i);
        }
    }
}

} // namespace Cara
