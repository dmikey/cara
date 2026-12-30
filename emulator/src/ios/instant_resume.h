// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "cara/native_mac/resume_checkpoints.h"
#include <optional>

namespace Cara::iOS {
// The Apple frontends share the same lock, atomic rotation, failed-load
// quarantine and safety window. All methods run on the emulation thread.
class InstantResume {
public:
    using Store = Mac::ResumeCheckpoints;
    using Time = Store::Clock::time_point;

    void Open(const std::filesystem::path& directory) {
        if (!directory.empty()) store.emplace(directory);
    }
    void Disable() { store.reset(); }
    void Confirm() { if (store) store->Confirm(); }
    template<class Load, class OnFailure, class Eligible = std::nullptr_t>
    bool Restore(bool automatic, Load load, OnFailure failure, Eligible eligible = nullptr) {
        return automatic && store && store->Restore(load, failure, eligible);
    }
    bool AutoRestoreBlocked() const { return store && store->AutoRestoreBlocked(); }
    void Start(Time now) {
        if (store) store->Start(now);
    }
    bool Due(Time activeTime, bool enabled, bool recording) {
        if (!store || !store->Due(activeTime)) return false;
        return enabled && !recording;
    }
    template<class Save>
    void SaveNow(Save save) {
        if (store) store->Publish(save);
    }
    void Suspended(const std::filesystem::path& committed) {
        // SaveStateToPath replaces the suspend file atomically. Keep an
        // independent name for those same verified bytes, no second encode.
        // A failed link leaves the original suspend file untouched.
        SaveNow([&](const std::string& stage) {
            std::filesystem::create_hard_link(committed, stage);
        });
    }
    void SessionCompleted() { if (store) store->SessionCompleted(); }
private:
    std::optional<Store> store;
};
} // namespace Cara::iOS
