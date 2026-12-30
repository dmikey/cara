// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <utility>
#include <type_traits>
#include <cstddef>
#include <filesystem>
#include <fstream>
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
        try {
            ArchiveInterruptedRestores();
        } catch (...) {
            ::close(lock);
            throw;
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
        const unsigned prior_attempts = ReadAttempts();
        if (prior_attempts >= 2) {
            blocked = true;
            guard_active = true;
            return false;
        }
        bool attempted = false;
        for (const auto* name : {"latest", "previous"}) {
            const auto file = dir / name;
            if (!std::filesystem::exists(file)) continue;
            if constexpr (!std::is_same_v<Eligible, std::nullptr_t>) {
                if (!eligible(file)) continue;
            }
            // Persist the attempt before handing a checkpoint to the core. A
            // process crash while loading or shortly afterward leaves this
            // marker, so the same game cannot enter an endless resume loop.
            WriteAttempts(prior_attempts + 1);
            guard_active = attempted = true;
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
        if (attempted) ClearAttempts(); // All loads failed safely in this process.
        return false;
    }

    void Start(Clock::time_point now) {
        confirm = now + std::chrono::seconds(10);
        next = now + std::chrono::seconds(60);
        healthy = now + std::chrono::seconds(60);
    }

    bool Due(Clock::time_point now) {
        if (!testing.empty() && now >= confirm) Confirm();
        if (guard_active && now >= healthy) ClearAttempts();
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
        // A failed restore is still a user's checkpoint. The next session
        // archives it as a manual recovery candidate instead of deleting it.
        ArchiveInterruptedRestores();
    }

    void Confirm() {
        if (testing.empty()) return;
        std::filesystem::rename(testing, dir / "latest");
        testing.clear();
    }

    bool AutoRestoreBlocked() const { return blocked; }

    // Called only after an orderly game close. A crash or forced process exit
    // cannot reach this point, leaving the attempt marker for the next launch.
    void SessionCompleted() {
        Confirm();
        ArchiveInterruptedRestores();
        ClearAttempts();
    }

private:
    unsigned ReadAttempts() const {
        const auto marker = dir / "resume-attempt";
        if (!std::filesystem::exists(marker)) return 0;
        std::ifstream file(marker, std::ios::binary);
        char value = 0;
        file.get(value);
        if (!file || file.peek() != std::char_traits<char>::eof() || (value != '1' && value != '2'))
            return 2; // An unreadable or incomplete marker fails closed.
        return static_cast<unsigned>(value - '0');
    }

    void WriteAttempts(unsigned value) {
        const auto stage = dir / "resume-attempt.tmp";
        const int fd = ::open(stage.c_str(), O_CREAT | O_TRUNC | O_WRONLY | O_CLOEXEC, 0600);
        if (fd < 0) throw std::runtime_error("Cannot protect resume attempt");
        const char byte = static_cast<char>('0' + value);
        const bool written = ::write(fd, &byte, 1) == 1;
        const bool synced = written && ::fsync(fd) == 0;
        const bool closed = ::close(fd) == 0;
        if (!synced || !closed) throw std::runtime_error("Cannot sync resume attempt");
        std::filesystem::rename(stage, dir / "resume-attempt");
    }

    void ClearAttempts() {
        std::filesystem::remove(dir / "resume-attempt");
        guard_active = false;
        blocked = false;
    }

    void ArchiveInterruptedRestores() {
        for (const auto* name : {"latest", "previous"}) {
            const auto pending = dir / (std::string(name) + ".restoring");
            if (!std::filesystem::exists(pending)) continue;
            const auto newest = dir / (std::string(name) + ".recovery-1");
            const auto older = dir / (std::string(name) + ".recovery-2");
            if (std::filesystem::exists(newest)) std::filesystem::rename(newest, older);
            std::filesystem::rename(pending, newest);
        }
    }

    std::filesystem::path dir, testing;
    int lock = -1;
    bool guard_active = false, blocked = false;
    Clock::time_point confirm{}, next{}, healthy{};
};

} // namespace Cara::Mac
