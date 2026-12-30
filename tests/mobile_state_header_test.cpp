// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise header decisions only. On an Apple silicon host, compile again with
// -DTEST_ANDROID_POLICY to simulate the Android platform branch after libc++ loads.
#include <array>
#include <bit>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <string_view>
#ifdef TEST_ANDROID_POLICY
#undef __APPLE__
#define __ANDROID__ 1
#endif
#define CARA_PRE_ANDROID_V2_FINGERPRINT "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"
#include "core/state_format.h"

int main() {
    using namespace Core::StateFormat;
    constexpr auto engine = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    constexpr auto apple = "9c673c11e98bdc4bfe54370625c43fadb8057d4c15e1553b8c0b911353498105";
    std::array<std::uint8_t, 256> data{};
    std::memcpy(data.data(), "CARAST02", 8);
    data[8] = 2;
    data[13] = 1;
    std::memcpy(data.data() + 48, engine, 64);
    std::memcpy(data.data() + 184, Schema.data(), Schema.size());
    for (unsigned origin : {0, 1, 2, 3}) {
        data[180] = origin;
        for (unsigned reader : {0, 1, 2, 3}) {
            const bool valid = (origin == 0 || origin == 2) && (reader == 0 || reader == 2);
            assert(Compatible(data.data(), apple, reader) == valid);
        }
    }
    data[180] = 2;
    for (int i = 184; i < 256; ++i) {
        data[i] ^= 1;
        assert(!Compatible(data.data(), engine, 0));
        data[i] ^= 1;
    }
    data[8] = 1;
    assert(!Compatible(data.data(), engine, 2));
    data[7] = '1';
    std::memset(data.data() + 184, 0, 72);
    assert(Compatible(data.data(), engine, 2));
    assert(!Compatible(data.data(), engine, 0));
    std::memcpy(data.data() + 48, apple, 64);
    assert(Compatible(data.data(), engine, 2) == AppleArm64);
    std::memcpy(data.data() + 48, CARA_PRE_ANDROID_V2_FINGERPRINT, 64);
    assert(Compatible(data.data(), engine, 2) == !AppleArm64);
    assert(!Compatible(data.data(), engine, 0));
    data[180] = 1;
    assert(!Compatible(data.data(), engine, 1));
    data[180] = 0;
    assert(Compatible(data.data(), engine, 0) == !AppleArm64);
    data[48] ^= 1;
    assert(!Compatible(data.data(), engine, 0));
}
