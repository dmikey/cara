// SPDX-License-Identifier: GPL-2.0-or-later
// macOS only. Run against a private temporary directory.
#include "common/rom_read_ahead.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <limits>
#include <thread>
#include <vector>
#ifdef NDEBUG
#error This test requires assertions enabled
#endif

using FileUtil::RomReadAhead;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

static void Drain() {
    dispatch_sync_f(RomReadAhead::Queue(), nullptr, [](void*) {});
}

// Model a filesystem that does the expensive work inside seek. This stream
// exists only in the test. No device data or global cache eviction is needed.
static fpos_t SlowSeek(void*, fpos_t offset, int whence) {
    if (whence != SEEK_SET)
        return -1;
    std::this_thread::sleep_for(8ms);
    return offset;
}

static int Fill(void*, char* data, int length) {
    std::fill_n(data, length, 'a');
    return length;
}

static void CheckWarmRanges() {
    constexpr auto p = RomReadAhead::Page;
    using Ranges = std::vector<std::pair<off_t, off_t>>;
    const auto check = [](const auto& hints, off_t size, const Ranges& expected) {
        Ranges ranges;
        const bool ready = RomReadAhead::WarmRanges(hints, size, [&](off_t start, off_t length) {
            ranges.emplace_back(start, length);
            return true;
        });
        assert(ready == !expected.empty() && ranges == expected);
    };
    check(std::array{-p, p + 1, 5 * p}, 5 * p, {});
    check(std::array{3 * p, 3 * p, p, 2 * p}, 5 * p, {{3 * p, 2 * p}, {p, 2 * p}});
    check(std::array{p, 2 * p, 7 * p}, 7 * p + 1, {{p, 2 * p}, {3 * p, p}, {7 * p, 1}});
    constexpr off_t max = std::numeric_limits<off_t>::max();
    check(std::array{max - max % p}, max, {{max - max % p, max % p}});
    std::array<off_t, RomReadAhead::Limit> hints{};
    Ranges sequential;
    for (size_t i = 0; i < hints.size(); ++i)
        hints[i] = i * p;
    for (off_t i = 0; i < 16; i += 2)
        sequential.emplace_back(i * p, 2 * p);
    sequential.emplace_back(16 * p, p);
    check(hints, 32 * p, sequential);
    check(std::array<off_t, RomReadAhead::Limit + 1>{}, 32 * p, {});
    int calls = 0;
    assert(!RomReadAhead::WarmRanges(hints, 32 * p, [&](off_t, off_t) {
        return ++calls != 2;
    }));
    assert(calls == 2);
}

int main() {
    CheckWarmRanges();
    char name[] = "rom-ahead-XXXXXX";
    assert(mkdtemp(name));
    const fs::path root(name);
    const auto rom = root / "fixture";
    const auto cache = root / "cache";
    fs::create_directory(cache);
    constexpr auto page = RomReadAhead::Page;
    constexpr auto size = page * 32 + 1;
    const int output = open(rom.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    assert(output >= 0 && ftruncate(output, size) == 0);
    assert(!RomReadAhead::Start(output, cache));
    close(output);

    const int fd = open(rom.c_str(), O_RDONLY);
    assert(fd >= 0 && lseek(fd, 97, SEEK_SET) == 97);
    auto tracker = RomReadAhead::Start(fd, cache);
    assert(tracker);
    tracker->Observe(page, 3999us);
    tracker->Observe(-1, 20ms);
    tracker->Observe(size, 20ms);
    Drain();
    assert(fs::is_empty(cache));
    auto* stream = funopen(nullptr, Fill, nullptr, SlowSeek, nullptr);
    assert(stream && setvbuf(stream, nullptr, _IONBF, 0) == 0);
    assert(tracker->Seek(stream, page + 7, SEEK_SET));
    char data[64]{};
    assert(tracker->Read(stream, data, 1, sizeof(data)) == sizeof(data));
    assert(std::all_of(std::begin(data), std::end(data), [](char c) { return c == 'a'; }));
    fclose(stream);
    Drain();
    assert(!fs::is_empty(cache));
    tracker->Observe(page + 9, 20ms);
    tracker->Observe(size - 1, 4ms);
    Drain();
    const auto hint = fs::directory_iterator(cache)->path();
    assert(fs::file_size(hint) == 2 * sizeof(off_t));
    std::array<off_t, 2> pages{};
    std::ifstream(hint, std::ios::binary).read(reinterpret_cast<char*>(pages.data()), sizeof(pages));
    assert(pages[0] == page && pages[1] == size - 1);
    tracker = RomReadAhead::Start(fd, cache);
    for (int i = 0; i < 32; ++i)
        tracker->Observe(i * page, 5ms);
    Drain();
    assert(fs::file_size(hint) == RomReadAhead::Limit * sizeof(off_t));
    assert(lseek(fd, 0, SEEK_CUR) == 97);

    // A damaged cache cannot become a source of guest data.
    fs::resize_file(hint, 3);
    tracker = RomReadAhead::Start(fd, cache);
    tracker->Observe(0, 10ms);
    Drain();
    assert(fs::file_size(hint) == 3);
    fs::remove(hint);
    const auto target = root / "target";
    std::ofstream(target).close();
    fs::create_symlink(fs::absolute(target), hint);
    tracker = RomReadAhead::Start(fd, cache);
    tracker->Observe(page, 10ms);
    Drain();
    assert(fs::file_size(target) == 0);
    fs::remove(hint);
    tracker->Observe(0, 10ms);
    Drain();
    assert(fs::exists(hint));
    fs::resize_file(rom, size - 1);
    tracker = RomReadAhead::Start(fd, cache);
    tracker->Observe(0, 10ms);
    tracker.reset();
    close(fd);
    Drain();
    assert(std::distance(fs::directory_iterator(cache), fs::directory_iterator{}) == 2);
    fs::remove_all(root);
    std::puts("ROM read-ahead checks passed");
}
