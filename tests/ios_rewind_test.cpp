// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/rewind_history.h"
#include <cassert>
#include <random>
#include <string>

int main() {
    using namespace std::chrono;
    Cara::iOS::RewindHistory history;
    const auto now = steady_clock::now();
    assert(!history.Due(now));
    history.Configure(1,0);
    assert(!history.Due(now) && history.Due(now+seconds(5)));
    assert(history.Due(now+seconds(50)) && !history.Due(now+seconds(50)));
    std::mt19937 random(42);
    std::string guest(180000,0);
    for (auto& byte : guest) byte = static_cast<char>(random());
    auto save = [&](std::ostream& stream) { stream.write(guest.data(),guest.size()); };
    auto load = [&](std::istream& stream) { stream.read(guest.data(),guest.size()); };
    auto fatal = [] { assert(false); };
    for (int i=0; i<20; ++i) {
        guest.front()=i;
        history.Capture(save);
        assert(history.Bytes() <= 1024*1024);
    }
    assert(history.Count()==5);
    guest.front()=20;
    history.Step(save,load,fatal);
    assert(guest.front()==19);
    history.Step(save,load,fatal);
    assert(guest.front()==18);
    guest.front()=77;
    history.Capture(save);
    guest.front()=88;
    int attempts=0;
    try {
        history.Step(save,[&](std::istream& input){
            load(input);
            if (++attempts==1) throw std::runtime_error("Injected failure");
        },fatal);
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(attempts==2 && guest.front()==88);
    history.Step(save,load,fatal);
    assert(guest.front()==77);
    history.Step(save,load,fatal);
    assert(guest.front()==17);
    history.Configure(1,1);
    assert(history.Count()==0);
    try {
        history.Capture([&](std::ostream& stream){
            std::string noise(1500000,0);
            for (auto& b : noise) b=static_cast<char>(random());
            stream.write(noise.data(),noise.size());
        });
        assert(false);
    } catch (const std::runtime_error&) {}
    assert(history.Bytes()==0);
    guest.assign(16*1024*1024,42);
    history.Capture(save);
    guest.front()=0;
    history.Step(save,load,fatal);
    assert(guest==std::string(guest.size(),42));
    history.Capture(save);
    history.Configure(0,1);
    assert(history.Bytes()==0 && !history.Due(now));
}
