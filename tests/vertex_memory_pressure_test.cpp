// SPDX-License-Identifier: GPL-2.0-or-later
#include <array>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include "video_core/renderer_opengl/gl_shared_vertex_shadow.h"
#include "video_core/renderer_opengl/gl_vertex_index_cache.h"
#include "video_core/renderer_opengl/gl_vertex_memory_pressure.h"
#include "video_core/renderer_opengl/gl_vertex_upload_bank.h"
#include "video_core/renderer_opengl/gl_vertex_upload_order_reuse.h"

using namespace OpenGL;

#define CHECK(condition) do { if (!(condition)) { \
    std::fprintf(stderr, "Failed line %d: %s\n", __LINE__, #condition); std::abort(); \
} } while (false)

struct Entry {
    SharedVertexShadow input_shadow;
    IndexPayloadReuse::Shadow index_shadow, elements_shadow;
    unsigned texture = 3, indices = 4, elements = 5;
};

static void CheckWorkerLifetime() {
    struct Renderer {
        IOSVertexMemoryPressure pressure;
        const bool automatic = ScopedPreparedIndices::Requested();
        const bool uploads = ScopedPreparedIndices::OrderedUploadsRequested();
    };
    CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
    {
        ScopedPreparedIndices session;
        CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
        const auto load = [&] {
            session.Request(true);
            return Renderer{};
        };
        const auto initial = load();
        CHECK(initial.automatic && initial.uploads);
        for (int i = 0; i < 4; ++i)
            CHECK(Renderer{}.automatic && Renderer{}.uploads); // reset, load, rollback, rewind
        std::thread unrelated([] { CHECK(!Renderer{}.automatic && !Renderer{}.uploads); });
        unrelated.join();
        {
            ScopedPreparedIndices nested;
            CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
        }
        CHECK(Renderer{}.automatic && Renderer{}.uploads);
        IOSVertexMemoryPressure::Notify();
        CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
    }
    CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
    {
        ScopedPreparedIndices next;
        CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
        next.Request();
        CHECK(Renderer{}.automatic && !Renderer{}.uploads);
    }
    CHECK(!Renderer{}.automatic && !Renderer{}.uploads);
}

int main() {
    CheckWorkerLifetime();
    IOSVertexMemoryPressure policy, second;
    IOSVertexIndexCache cache(1024 * 1024, 64, true);
    std::array<IOSVertexUploadBank::Bank<Entry>, 3> banks;
    constexpr auto cls = IOSVertexUploadBank::ClassIndex(2, 3);
    constexpr auto bytes = IOSVertexUploadBank::AllocationBytes(cls, 128);
    const IOSVertexIndexCache::Key key{0x20000000, 3, 0, 0, 1};
    const std::array<u8, 3> src{5, 3, 4};
    std::vector<u32> triangles{5, 3, 4};
    const auto* prepared = cache.Store(key, src.data(), src.size(), triangles);
    CHECK(prepared && prepared->identity.Valid());
    const auto old = prepared->identity;
    for (auto& bank : banks) {
        bank.used[cls] = 1;
        bank.textures = 2;
        bank.bytes = 2 * bytes;
        bank.sizes[cls].resize(2);
        for (auto& entry : bank.sizes[cls]) {
            entry.input_shadow.assign(src.data(), src.data() + src.size());
            for (auto* part : {&entry.index_shadow, &entry.elements_shadow}) {
                part->assign(src.begin(), src.end());
                part->CommitIdentity(old);
            }
        }
    }
    auto held = banks[0].sizes[cls][0].input_shadow.CaptureLease();
    CHECK(held && !policy.TrimIfNeeded(cache, banks));
    std::thread sender([] {
        for (int i = 0; i < 10000; ++i) IOSVertexMemoryPressure::Notify();
    });
    sender.join();
    // A warning cannot revoke an in-progress draw or change selection mid-frame.
    CHECK(policy.AllowsReuse() && cache.Find(key, src.data(), src.size()) == prepared);
    CHECK(banks[0].sizes[cls][0].index_shadow.GetIdentity() == old);
    CHECK(policy.TrimIfNeeded(cache, banks));
    CHECK(!policy.AllowsReuse() && !policy.TrimIfNeeded(cache, banks));
    CHECK(!cache.Bytes() && !cache.Size() && !cache.Find(key, src.data(), src.size()));
    for (const auto& bank : banks) {
        CHECK(bank.bytes == 2 * bytes && bank.textures == 2 && bank.used[cls] == 1);
        CHECK(bank.sizes[cls].size() == 2);
        for (const auto& entry : bank.sizes[cls]) {
            CHECK(entry.texture == 3 && entry.indices == 4 && entry.elements == 5);
            CHECK(entry.input_shadow.empty() && entry.index_shadow.empty() &&
                  entry.elements_shadow.empty());
            CHECK(!entry.index_shadow.GetIdentity().Valid() &&
                  !entry.elements_shadow.GetIdentity().Valid());
        }
        const auto result = IOSVertexUploadOrderReuse::Find(
            bank.sizes[cls], 0, 32, src.data(), src.size(), src.data(), src.size(),
            [](const auto&) { return true; });
        CHECK(!result.input_equal && !result.index_equal);
    }
    CHECK(held->size() == src.size() && std::equal(src.begin(), src.end(), held->begin()));
    std::weak_ptr<const SharedVertexShadow::Buffer> weak = held;
    held.reset();
    CHECK(weak.expired());

    IOSVertexIndexCache other;
    decltype(banks) other_banks;
    CHECK(second.TrimIfNeeded(other, other_banks));
    IOSVertexMemoryPressure fresh;
    CHECK(fresh.AllowsReuse() && !fresh.TrimIfNeeded(cache, banks));
    triangles = {5, 3, 4};
    prepared = cache.Store(key, src.data(), src.size(), triangles);
    CHECK(prepared && prepared->identity.Valid() && prepared->identity.owner != old.owner);
    IOSVertexMemoryPressure::Notify();
    CHECK(!policy.TrimIfNeeded(other, other_banks) && !policy.AllowsReuse());
    CHECK(fresh.TrimIfNeeded(cache, banks) && !fresh.AllowsReuse());
    std::puts("PASS coalesced warnings, lifetime, bank accounting, leases, identities and restart");
}
