// SPDX-License-Identifier: GPL-2.0-or-later
#include "../emulator/src/cara/pica_repeat_instances.h"
#include "../emulator/src/video_core/renderer_opengl/gl_vertex_upload_order_reuse.h"
#include <cassert>

int main() {
    using namespace Cara::RepeatInstances;
    Pair pair{};
    pair.allowed = true;
    pair.commands = {128, 256};
    pair.Read({512, 768});
    assert(pair.allowed && pair.Independent({256, 512}));
    assert(!pair.Independent({255, 512}));
    assert(!pair.Independent({256, 513}));
    assert(!pair.Independent({768, 768}));
    for (size_t i = 0; i < pair.inputs.size(); ++i)
        pair.Read({1024, 2048});
    assert(!pair.allowed);

    using namespace OpenGL::IndexPayloadReuse;
    using OpenGL::IOSVertexUploadOrderReuse::EqualIndexIdentity;
    Issuer issuer(true);
    const auto id = issuer.Issue();
    Shadow shadow;
    std::array<std::uint8_t, 64> indices{};
    shadow.assign(indices.begin(), indices.end());
    shadow.CommitIdentity(id);
    std::size_t comparisons = 0;
    assert(EqualIndexIdentity(shadow, indices.data(), indices.size(), id, comparisons));
    assert(!comparisons);
    assert(!EqualIndexIdentity(shadow, indices.data(), indices.size()-1, id, comparisons));
    indices[32] = 1;
    assert(!EqualIndexIdentity(shadow, indices.data(), indices.size(), issuer.Issue(), comparisons));
    assert(comparisons == 1);
    Shadow moved(std::move(shadow));
    assert(!shadow.GetIdentity().Valid());
    assert(moved.GetIdentity() == id);
    issuer.Reset();
    assert(issuer.Issue() != id);
    moved.assign(indices.begin(), indices.end());
    assert(!moved.GetIdentity().Valid());
    assert(EqualIndexIdentity(moved, indices.data(), indices.size(), id, comparisons));
    assert(comparisons == 2);
}
