#include "video_core/renderer_opengl/ios_first_draw_cache.h"
#include <cassert>
using namespace OpenGL::IOSFirstDrawCache;
int main() {
    Hint h;
    h.key = 0x1234;
    h.color = true;
    h.depth_stencil = true;
    h.blend = true;
    h.src_rgb = GL_SRC_ALPHA;
    h.dst_rgb = GL_ONE_MINUS_SRC_ALPHA;
    h.src_alpha = GL_ONE;
    h.dst_alpha = GL_ZERO;
    const auto bytes = Encode("driver-and-shader-identity", {h});
    assert(!bytes.empty());
    std::vector<Hint> decoded;
    assert(Decode(bytes, "driver-and-shader-identity", {h.key}, decoded));
    assert(decoded.size() == 1 && decoded.front().key == h.key);
    assert(decoded.front().src_rgb == h.src_rgb);
    assert(!Decode(bytes, "different-driver", {h.key}, decoded));
    assert(!Decode(bytes, "driver-and-shader-identity", {0x9999}, decoded));
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        auto damaged = bytes;
        damaged[i] ^= 1;
        assert(!Decode(damaged, "driver-and-shader-identity", {h.key}, decoded));
    }
    assert(Encode("id", {h, h}).empty());
    auto unattached = h;
    unattached.color = unattached.depth_stencil = false;
    assert(Encode("id", {unattached}).empty());
    auto bad = h;
    bad.equation_rgb = 0xffffffff;
    assert(Encode("id", {bad}).empty());
}
