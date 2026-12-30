// Copyright 2026 Cara contributors
// Licensed under GPLv2 or any later version. See license.txt.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <glad/glad.h>
#include "video_core/renderer_opengl/ios_pipeline_cache.h"

namespace OpenGL::IOSFirstDrawCache {
// Only state combinations exercised by the checked 1x1 GLES primer are stored.
// All integers read from disk are validated before becoming GL arguments.
struct Hint {
    std::uint64_t key = 0;
    bool color = false, depth_stencil = false, blend = false;
    bool depth_test = false, stencil_test = false;
    std::uint8_t color_mask = 15;
    std::uint32_t src_rgb = GL_ONE, dst_rgb = GL_ZERO;
    std::uint32_t src_alpha = GL_ONE, dst_alpha = GL_ZERO;
    std::uint32_t equation_rgb = GL_FUNC_ADD, equation_alpha = GL_FUNC_ADD;
};
constexpr std::size_t MaxHints = 128;
constexpr std::uint64_t Magic = 0x4341524146445231ULL; // CARAFDR1
inline bool Factor(std::uint32_t n) {
    switch (n) {
    case GL_ZERO: case GL_ONE: case GL_SRC_COLOR: case GL_ONE_MINUS_SRC_COLOR:
    case GL_DST_COLOR: case GL_ONE_MINUS_DST_COLOR: case GL_SRC_ALPHA:
    case GL_ONE_MINUS_SRC_ALPHA: case GL_DST_ALPHA: case GL_ONE_MINUS_DST_ALPHA:
    case GL_CONSTANT_COLOR: case GL_ONE_MINUS_CONSTANT_COLOR: case GL_CONSTANT_ALPHA:
    case GL_ONE_MINUS_CONSTANT_ALPHA: case GL_SRC_ALPHA_SATURATE: return true;
    default: return false;
    }
}
inline bool Equation(std::uint32_t n) {
    switch (n) {
    case GL_FUNC_ADD: case GL_FUNC_SUBTRACT: case GL_FUNC_REVERSE_SUBTRACT:
    case GL_MIN: case GL_MAX: return true;
    default: return false;
    }
}
inline bool Valid(const Hint& h) {
    return h.key && (h.color || h.depth_stencil) && h.color_mask < 16 && Factor(h.src_rgb) && Factor(h.dst_rgb) &&
           Factor(h.src_alpha) && Factor(h.dst_alpha) && Equation(h.equation_rgb) &&
           Equation(h.equation_alpha) && (!h.depth_test || h.depth_stencil) &&
           (!h.stencil_test || h.depth_stencil);
}
inline void Put(std::vector<std::uint8_t>& out, std::uint64_t n, unsigned width) {
    for (unsigned i = 0; i < width; ++i) out.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
}
inline std::vector<std::uint8_t> Encode(std::string_view identity, const std::vector<Hint>& hints) {
    if (hints.size() > MaxHints) return {};
    std::vector<std::uint8_t> out;
    out.reserve(32 + hints.size() * 41);
    Put(out, Magic, 8);
    Put(out, IOSPipelineCache::Digest(identity.data(), identity.size()), 8);
    Put(out, hints.size(), 4);
    for (std::size_t i = 0; i < hints.size(); ++i) {
        const auto& h = hints[i];
        if (!Valid(h) || std::any_of(hints.begin(), hints.begin() + i,
                                     [&](const Hint& previous) { return previous.key == h.key; })) return {};
        Put(out, h.key, 8);
        Put(out, h.color, 1); Put(out, h.depth_stencil, 1); Put(out, h.blend, 1);
        Put(out, h.depth_test, 1); Put(out, h.stencil_test, 1); Put(out, h.color_mask, 1);
        for (auto n : {h.src_rgb, h.dst_rgb, h.src_alpha, h.dst_alpha,
                       h.equation_rgb, h.equation_alpha}) Put(out, n, 4);
    }
    Put(out, IOSPipelineCache::Digest(out.data(), out.size()), 8);
    return out;
}
inline bool Decode(const std::vector<std::uint8_t>& in, std::string_view identity,
                   const std::vector<std::uint64_t>& allowed, std::vector<Hint>& hints) {
    if (in.size() < 28 || in.size() > 28 + MaxHints * 38) return false;
    std::size_t pos = 0;
    const auto number = [&](unsigned width) -> std::uint64_t {
        if (pos + width > in.size()) { pos = in.size() + 1; return 0; }
        std::uint64_t value = 0;
        for (unsigned i = 0; i < width; ++i) value |= std::uint64_t(in[pos++]) << (8 * i);
        return value;
    };
    if (number(8) != Magic ||
        number(8) != IOSPipelineCache::Digest(identity.data(), identity.size())) return false;
    const auto count = number(4);
    if (count > MaxHints || in.size() != 28 + count * 38) return false;
    std::vector<Hint> decoded;
    decoded.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        Hint h;
        h.key = number(8);
        const auto color = number(1), depth = number(1), blend = number(1);
        const auto depth_test = number(1), stencil_test = number(1);
        h.color_mask = static_cast<std::uint8_t>(number(1));
        if (color > 1 || depth > 1 || blend > 1 || depth_test > 1 || stencil_test > 1)
            return false;
        h.color = color; h.depth_stencil = depth; h.blend = blend;
        h.depth_test = depth_test; h.stencil_test = stencil_test;
        h.src_rgb = number(4); h.dst_rgb = number(4);
        h.src_alpha = number(4); h.dst_alpha = number(4);
        h.equation_rgb = number(4); h.equation_alpha = number(4);
        if (!Valid(h) || std::find(allowed.begin(), allowed.end(), h.key) == allowed.end() ||
            std::any_of(decoded.begin(), decoded.end(), [&](const Hint& old) { return old.key == h.key; }))
            return false;
        decoded.push_back(h);
    }
    if (pos != in.size() - 8 || number(8) != IOSPipelineCache::Digest(in.data(), in.size() - 8))
        return false;
    hints = std::move(decoded);
    return true;
}
} // namespace OpenGL::IOSFirstDrawCache
