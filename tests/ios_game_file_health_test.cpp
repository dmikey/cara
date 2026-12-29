// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/game_file_health.h"
#include <cassert>
#include <vector>
using namespace Cara::GameFile;
int main() {
    std::vector<unsigned char> bytes(4096);
    auto set = [&](unsigned index, unsigned value) {
        for (unsigned i=0; i<4; ++i) bytes.at(index+i) = value >> (8*i);
    };
    auto check = [&](std::size_t size) {
        return CheckImage(size, [&](std::uint64_t offset, unsigned char* out, std::size_t length) {
            assert(offset+length <= size && size <= bytes.size());
            std::memcpy(out, bytes.data()+offset, length);
            return true;
        });
    };
    assert(check(0) == Health::Incomplete);
    assert(check(512) == Health::Unsupported);
    assert(CheckImage(4096, [](auto...) {return false;}) == Health::Unreadable);
    std::memcpy(bytes.data()+256, "NCSD", 4);
    set(0x104, 0xffffffff); // Unused media padding is intentionally absent.
    set(0x120, 1);
    std::memcpy(bytes.data()+512+256, "NCCH", 4);
    set(512+0x180, 1024);
    set(512+0x1a0, 3); set(512+0x1a4, 1);
    set(512+0x1b0, 4); set(512+0x1b4, 3);
    assert(check(4096)==Health::Recognized);
    assert(check(4095)==Health::Incomplete);
    set(512+0x1a0, 0xffffffff);
    assert(check(4096)==Health::Incomplete);
    set(0x120, 0xffffffff);
    assert(check(4096)==Health::Incomplete);
    bytes.assign(4096,0);
    std::memcpy(bytes.data()+256,"NCCH",4);
    set(0x180,1024); set(0x1a0,3); set(0x1a4,1);
    assert(check(2048)==Health::Recognized);
    assert(check(2047)==Health::Incomplete);
    bytes.assign(4096,0);
    std::memcpy(bytes.data(),"3DSX",4);
    set(4,(8<<16)+32); set(16,8); set(24,4096); set(28,4096);
    assert(check(64)==Health::Recognized);
    assert(check(63)==Health::Incomplete);
    set(28,4097);
    assert(check(64)==Health::Unsupported);
    bytes.assign(4096,0);
    std::memcpy(bytes.data(),"\177ELF",4);
    set(4,257); set(18,40); set(28,52); set(42,32+(1<<16));
    set(52,1); set(56,84); set(68,16);
    assert(check(100)==Health::Recognized);
    assert(check(99)==Health::Incomplete);
    set(28,0xffffffff);
    assert(check(100)==Health::Incomplete);
}
