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

    static std::uint64_t Generation() {
        return warnings.load(std::memory_order_relaxed);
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

// One iOS game worker may construct multiple GLES rasterizers on the same
// thread during reset, restore, failed-restore rollback and rewind. Carry
// only the automatic policy, never cached data or a pointer to a renderer.
class ScopedPreparedIndices {
public:
    ScopedPreparedIndices() : previous(active) { active = this; }
    ~ScopedPreparedIndices() { active = previous; }
    ScopedPreparedIndices(const ScopedPreparedIndices&) = delete;
    ScopedPreparedIndices& operator=(const ScopedPreparedIndices&) = delete;

    void Request(bool include_uploads = false) {
        requested = true;
        ordered_uploads = include_uploads;
    }

    static bool OrderedUploadsRequested() {
        return Requested() && active->ordered_uploads;
    }

    // Consult only during construction. A warning disables the automatic
    // choice even for a replacement renderer in the same game session.
    static bool Requested() {
        return active && active->requested &&
               active->generation == IOSVertexMemoryPressure::Generation();
    }

private:
    inline static thread_local ScopedPreparedIndices* active = nullptr;
    ScopedPreparedIndices* const previous;
    const std::uint64_t generation = IOSVertexMemoryPressure::Generation();
    bool requested = false;
    bool ordered_uploads = false;
};

} // namespace OpenGL
