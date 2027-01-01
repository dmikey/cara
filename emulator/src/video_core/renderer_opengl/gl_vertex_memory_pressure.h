// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <atomic>
#include <cstdint>

namespace OpenGL {

// UIKit publishes only a generation. Each existing renderer coalesces warnings
// at its next vertex preparation and stays on the uncached path until teardown.
class IOSVertexMemoryPressure {
public:
    static void Notify() {
        warnings.fetch_add(1, std::memory_order_relaxed);
    }

    bool AllowsReuse() const { return !trimmed; }

    template <class Cache, class Banks>
    bool TrimIfNeeded(Cache& cache, Banks& banks) {
        if (trimmed || warnings.load(std::memory_order_relaxed) == initial)
            return false;
        trimmed = true;
        cache.ReleaseEntries();
        // Move from empty owners to free vector capacity and revoke identity.
        // Keep GL names, pool accounting and outstanding immutable leases intact.
        for (auto& bank : banks)
            for (auto& pool : bank.sizes)
                for (auto& entry : pool) {
                    entry.input_shadow = {};
                    entry.index_shadow = {};
                    entry.elements_shadow = {};
                }
        return true;
    }

private:
    inline static std::atomic<std::uint64_t> warnings{};
    const std::uint64_t initial = warnings.load(std::memory_order_relaxed);
    bool trimmed = false;
};

} // namespace OpenGL
