// SPDX-License-Identifier: GPL-2.0-or-later
#include "cara/native_mac/resume_checkpoints.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sys/wait.h>

using Resume = Cara::Mac::ResumeCheckpoints;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

static void Check(bool ok) {
    if (!ok) throw std::runtime_error("resume invariant failed");
}

static std::string Read(const fs::path& path) {
    std::string result;
    std::ifstream(path) >> result;
    return result;
}

int main() {
    char tmp[] = "/tmp/cara-resume-XXXXXX";
    Check(::mkdtemp(tmp));
    const fs::path root(tmp);
    const auto dir = root / "resume" / "game";
    const auto manual = root / "game.01.carastate";
    std::ofstream(manual) << "manual";
    const auto fail = [](const std::exception&) { throw; };
    const auto save = [](std::string data) {
        return [data](const std::string& file) { std::ofstream(file) << data; };
    };
    {
        Resume a(dir);
        bool blocked = false;
        try { Resume b(dir); } catch (const std::exception&) { blocked = true; }
        Check(blocked);
        Check(!a.Restore([](const auto&) { Check(false); }, fail));
        const auto now = Resume::Clock::now();
        a.Start(now);
        Check(!a.Due(now + 59s));
        Check(a.Due(now + 60s));
        Check(!a.Due(now + 359s));
        Check(a.Due(now + 360s));
        a.Publish(save("older"));
        // Simulate interruption after the core saved staging but before
        // publishing. V2 would otherwise preserve the stale file as a slot.
        std::ofstream(dir / "stage") << "uncommitted";
        std::ofstream(dir / "stage.tmp") << "interrupted";
        a.Publish([](const std::string& path) {
            Check(!fs::exists(path) && !fs::exists(path + ".tmp"));
            std::ofstream(path) << "newer";
        });
        try {
            a.Publish([](const auto& file) {
                std::ofstream(file + ".tmp") << "partial";
                throw std::runtime_error("disk full");
            });
            Check(false);
        } catch (const std::exception& error) {
            Check(std::string(error.what()) == "disk full");
        }
        Check(Read(dir / "latest") == "newer" && Read(dir / "previous") == "older");
    }
    // Die during restore. The next process must not attempt the same state.
    const auto pid = ::fork();
    Check(pid >= 0);
    if (!pid) {
        Resume a(dir);
        a.Restore([](const auto& p) { ::_exit(Read(p) == "newer" ? 19 : 20); }, fail);
        ::_exit(21);
    }
    int status = 0;
    Check(::waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 19);
    {
        Resume a(dir);
        Check(a.Restore([](const auto& p) { Check(Read(p) == "older"); }, fail));
        const auto now = Resume::Clock::now();
        a.Start(now);
        Check(!a.Due(now + 10s));
        Check(Read(dir / "latest") == "older");
        a.Publish(save("bad"));
    }
    {
        Resume a(dir);
        int errors = 0;
        Check(a.Restore([](const auto& p) {
            if (Read(p) == "bad") throw std::runtime_error("checksum");
            Check(Read(p) == "older");
        }, [&](const std::exception&) { ++errors; }));
        Check(errors == 1);
        a.Publish(save("healthy"));
        Check(Read(dir / "latest") == "healthy" && Read(dir / "previous") == "older");
    }
    {
        Resume a(dir);
        Check(a.Restore([](const auto& p) { Check(Read(p) == "healthy"); }, fail));
    }
    Check(Read(manual) == "manual");
    fs::remove_all(root);
    std::cout << "PASS resume, crash guard, previous generation, disk failure, manual slots, lock and timing\n";
}
