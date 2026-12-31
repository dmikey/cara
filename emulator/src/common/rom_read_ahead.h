// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <dispatch/dispatch.h>
#include <fcntl.h>
#include <memory>
#include <span>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

namespace FileUtil {

// A hint can only warm the OS cache. Never route a guest read through the
// worker, share a stdio cursor, or put host offsets in serialized state.
class RomReadAhead {
public:
    static constexpr off_t Page = 64 * 1024;
    static constexpr size_t Limit = 16;
    static constexpr auto Slow = std::chrono::milliseconds(4);
    using Clock = std::chrono::steady_clock;

    static std::unique_ptr<RomReadAhead> Start(int fd, const std::string& directory) {
        struct stat s{};
        if (directory.empty() || fstat(fd, &s) || !S_ISREG(s.st_mode) || s.st_size < Page ||
            (fcntl(fd, F_GETFL) & O_ACCMODE) != O_RDONLY)
            return {};
        const int copy = fcntl(fd, F_DUPFD_CLOEXEC, 0);
        if (copy < 0)
            return {};
        auto job = std::make_unique<Job>();
        job->size = s.st_size;
        job->path = directory + "/rom-pages-v1-" + std::to_string(s.st_dev) + "-" +
                    std::to_string(s.st_ino) + "-" + std::to_string(s.st_size) + "-" +
                    std::to_string(s.st_mtimespec.tv_sec) + "-" +
                    std::to_string(s.st_mtimespec.tv_nsec);
        auto result = std::unique_ptr<RomReadAhead>(new RomReadAhead(*job));
        job->fd = copy;
        dispatch_async_f(Queue(), job.release(), Run);
        return result;
    }

    // stdio can fetch the first page inside fseeko. Count its cost only
    // for the following successful read, excluding time between calls.
    bool Seek(std::FILE* file, off_t offset, int whence) {
        const auto before = Clock::now();
        const bool ok = fseeko(file, offset, whence) == 0;
        seek_cost = Clock::now() - before;
        position = ok && whence == SEEK_SET ? offset : -1;
        return ok;
    }

    size_t Read(std::FILE* file, void* data, size_t size, size_t count) {
        const auto start = std::exchange(position, -1);
        if (start < 0 || !size || !count || count > Page / size)
            return std::fread(data, size, count, file);
        const auto before = Clock::now();
        const auto items = std::fread(data, size, count, file);
        const auto elapsed = Clock::now() - before + seek_cost;
        if (items == count && elapsed >= Slow) {
            const int saved = errno;
            Observe(start, elapsed);
            errno = saved;
        }
        return items;
    }

    void Observe(off_t start, Clock::duration latency) {
        if (latency < Slow || start < 0 || start >= identity.size || count == Limit)
            return;
        const auto page = start - start % Page;
        if (std::find(seen.begin(), seen.begin() + count, page) != seen.begin() + count)
            return;
        seen[count++] = page;
        auto job = std::make_unique<Job>(identity);
        job->page = page;
        dispatch_async_f(Queue(), job.release(), Run);
    }

    // Each v1 hint covers two pages because a small read can straddle a boundary.
    // Retain first-use order and never warm an unhinted gap or read a page twice.
    static bool WarmRanges(std::span<const off_t> hints, off_t size, auto&& warm) {
        if (hints.size() > Limit)
            return false;
        std::array<off_t, 2 * Limit> pages{};
        auto end = pages.begin();
        const auto append = [&](off_t offset) {
            if (std::find(pages.begin(), end, offset) == end)
                *end++ = offset;
        };
        for (const auto page : hints) {
            if (page < 0 || page >= size || page % Page)
                continue;
            append(page);
            if (size - page > Page)
                append(page + Page);
        }
        for (auto it = pages.begin(); it != end;) {
            const auto start = *it++;
            const bool pair = it != end && *it - start == Page;
            if (pair)
                ++it;
            if (!warm(start, std::min(size - start, pair ? 2 * Page : Page)))
                return false;
        }
        return end != pages.begin();
    }

    static dispatch_queue_t Queue() {
        static auto queue = dispatch_queue_create("org.cara.rom-pages",
            dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL, QOS_CLASS_UTILITY, 0));
        return queue;
    }

private:
    struct Job {
        std::string path;
        off_t size{};
        off_t page{};
        int fd{-1};
    };
    explicit RomReadAhead(const Job& job) : identity(job) {}
    const Job identity;
    Clock::duration seek_cost{};
    off_t position{-1};
    std::array<off_t, Limit> seen{};
    size_t count{};

    static void Run(void* context) {
        std::unique_ptr<Job> job(static_cast<Job*>(context));
        const bool warm = job->fd >= 0;
        // A launch and state restore can open the same ROM several times.
        // Access to this short-lived suppression record is serial.
        static std::string recent;
        static Clock::time_point completed;
        if (warm && recent == job->path && Clock::now() - completed < std::chrono::seconds(30)) {
            close(job->fd);
            return;
        }
        const int flags = warm ? O_RDONLY : O_RDWR | O_CREAT | O_APPEND;
        const int hints = open(job->path.c_str(), flags | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK, 0600);
        struct stat s{};
        std::array<off_t, Limit> pages{};
        if (hints >= 0 && !fstat(hints, &s) && S_ISREG(s.st_mode) && s.st_nlink == 1 &&
            s.st_uid == geteuid() && s.st_size >= 0 && s.st_size <= static_cast<off_t>(sizeof(pages)) &&
            s.st_size % sizeof(off_t) == 0 && read(hints, pages.data(), s.st_size) == s.st_size) {
            const auto end = pages.begin() + s.st_size / sizeof(off_t);
            if (warm) {
                std::array<char, Page * 2> scratch;
                const bool ready = WarmRanges({pages.begin(), end}, job->size,
                    [&](off_t start, off_t length) {
                        return pread(job->fd, scratch.data(), length, start) == length;
                    });
                if (ready) {
                    recent = job->path;
                    completed = Clock::now();
                }
            } else if (end != pages.end() && std::find(pages.begin(), end, job->page) == end) {
                if (write(hints, &job->page, sizeof(job->page)) == sizeof(job->page) &&
                    recent == job->path)
                    recent.clear();
            }
        }
        if (hints >= 0)
            close(hints);
        if (warm)
            close(job->fd);
    }
};
} // namespace FileUtil
