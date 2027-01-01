// SPDX-License-Identifier: GPL-2.0-or-later
// clang++ -std=c++20 -Iemulator/src tests/cara_motion_pool.cpp
#include "ios/cara_motion_pool.h"
#include <array>
#include <cassert>
#include <deque>
#include <memory>
#include <thread>

struct Frame {
    bool released = false;
    ~Frame() { assert(released); }
};

int main() {
    using Lease = std::shared_ptr<Frame>;
    const auto producer = std::this_thread::get_id();
    for (unsigned count = 0; count <= 6; ++count) {
        for (unsigned mask = 0; mask < (1u << count); ++mask) {
            std::array<Lease, 6> pool{}, in_flight{};
            std::array<std::weak_ptr<Frame>, 6> refs{};
            std::deque<Lease> waiting;
            for (unsigned i = 0; i < count; ++i) {
                pool[i] = std::make_shared<Frame>();
                refs[i] = pool[i];
                if (mask & (1u << i)) in_flight[i] = pool[i];
                else waiting.push_back(pool[i]);
            }
            unsigned releases = 0;
            const auto release = [&](Frame& frame) {
                assert(std::this_thread::get_id() == producer);
                assert(waiting.empty() && !frame.released);
                frame.released = true;
                ++releases;
            };
            for (int call = 0; call < 2; ++call)
                Cara::Motion::ReleaseProducerFrames(pool, waiting, release);
            assert(releases == count && waiting.empty());
            for (unsigned i = 0; i < count; ++i)
                assert(!pool[i] && refs[i].expired() == !in_flight[i]);
            std::thread completion([leases = std::move(in_flight)]() mutable {
                for (auto& frame : leases) frame.reset();
            });
            completion.join();
            for (auto& ref : refs) assert(ref.expired());
        }
    }
}
