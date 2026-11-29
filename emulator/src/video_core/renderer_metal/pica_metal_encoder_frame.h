// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <utility>
namespace Cara {
inline thread_local bool metal_encoder_requires_frame=false;
inline thread_local std::optional<std::uint32_t> metal_encoder_frame;
class ScopedMetalEncoderFrame {
public:
    explicit ScopedMetalEncoderFrame(std::optional<std::uint32_t> frame):previous_(metal_encoder_frame) {
        if(metal_encoder_requires_frame && !frame)
            throw std::logic_error("Metal worker has no captured producer frame");
        metal_encoder_frame=frame;
    }
    ~ScopedMetalEncoderFrame() { metal_encoder_frame=previous_; }
    ScopedMetalEncoderFrame(const ScopedMetalEncoderFrame&)=delete;
    ScopedMetalEncoderFrame& operator=(const ScopedMetalEncoderFrame&)=delete;
private:
    std::optional<std::uint32_t> previous_;
};
template<class F> std::uint32_t MetalEncoderFrameOr(F&& producer_frame) {
    if(metal_encoder_frame) return *metal_encoder_frame;
    if(metal_encoder_requires_frame)
        throw std::logic_error("Metal worker cannot read producer frame state");
    return std::forward<F>(producer_frame)();
}
} // namespace Cara
