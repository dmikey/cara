// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <utility>
#include <type_traits>
#include <cstddef>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

namespace Cara::Mac {

// Private to a game image and compatible hardware/state format. Manual slots are
// never candidates. All operations happen on the emulation thread between runs.
class ResumeCheckpoints {
public:
    using Clock = std::chrono::steady_clock;
    explicit ResumeCheckpoints(std::filesystem::path directory) : dir(std::move(directory)) {
        std::filesystem::create_directories(dir);
        lock = ::open((dir / "session.lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
        if (lock < 0) throw std::runtime_error("Cannot open resume folder");
        if (::flock(lock, LOCK_EX | LOCK_NB) != 0) {
            ::close(lock);
            throw std::runtime_error("Resume is active in another window");
        }
    }
    ~ResumeCheckpoints() { ::close(lock); }
    ResumeCheckpoints(const ResumeCheckpoints&) = delete;
    ResumeCheckpoints& operator=(const ResumeCheckpoints&) = delete;

    // Quarantine a generation before loading it. If restore itself crashes,
    // the next launch can still try the other, independently committed file.
    // The loader validates game, engine, CPU, system mode and archive digest.
    template<class Load, class OnFailure, class Eligible = std::nullptr_t>
    bool Restore(Load load, OnFailure failure, Eligible eligible = nullptr) {
        for (const auto* name : {"latest", "previous"}) {
            const auto file = dir / name;
            if (!std::filesystem::exists(file)) continue;
            if constexpr (!std::is_same_v<Eligible, std::nullptr_t>) {
                if (!eligible(file)) continue;
            }
            const auto pending = dir / (std::string(name) + ".restoring");
            std::filesystem::rename(file, pending);
            try {
                load(pending.string());
            } catch (const std::exception& error) {
                failure(error); // Caller must rethrow if rollback failed.
                continue;
            }
            testing = pending;
            return true;
        }
        return false;
    }

    void Start(Clock::time_point now) {
        confirm = now + std::chrono::seconds(10);
        next = now + std::chrono::seconds(60);
    }

    bool Due(Clock::time_point now) {
        if (!testing.empty() && now >= confirm) Confirm();
        if (now < next) return false;
        next = now + std::chrono::minutes(5);
        return true;
    }

    template<class Save>
    void Publish(Save save) {
        Confirm();
        // SaveStateToPath already writes via a temporary file. Keep the old
        // generations intact through compression, write and filesystem flush.
        // A crash after SaveStateToPath but before publication can leave a
        // stage behind. Never present it to v2 as a slot to verify and back
        // up. Only these private, uncommitted files are disposable, and we
        // hold the session lock. Committed generations are rotated below.
        const auto stage = dir / "stage";
        std::filesystem::remove(stage);
        std::filesystem::remove(dir / "stage.tmp");
        save(stage.string());
        const int fd = ::open(stage.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0) throw std::runtime_error("Missing staged resume checkpoint");
        const bool synced = ::fsync(fd) == 0;
        const bool closed = ::close(fd) == 0;
        if (!synced || !closed) throw std::runtime_error("Cannot sync resume checkpoint");
        const auto latest = dir / "latest";
        if (std::filesystem::exists(latest))
            std::filesystem::rename(latest, dir / "previous");
        // A process killed between the renames leaves a valid previous file.
        std::filesystem::rename(stage, latest);
        for (const auto* name : {"latest.restoring", "previous.restoring"}) {
            std::error_code ignored;
            std::filesystem::remove(dir / name, ignored);
        }
    }

    void Confirm() {
        if (testing.empty()) return;
        std::filesystem::rename(testing, dir / "latest");
        testing.clear();
    }

private:
    std::filesystem::path dir, testing;
    int lock = -1;
    Clock::time_point confirm{}, next{};
};

} // namespace Cara::Mac
