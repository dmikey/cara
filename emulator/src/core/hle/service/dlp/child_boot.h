// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <utility>

namespace Core {
class System;
}

namespace Service::DLP {

constexpr bool IsChildTitle(std::uint64_t id) {
    return id >> 32 == 0x00040001;
}

// The trusted launch path verifies the child image separately. Consume this
// object on the emulation worker immediately after Load, before guest execution.
// No pending launch is registered globally and an unsuccessful attempt expires.
class ChildBootHandoff final {
public:
    using Mac = std::array<std::uint8_t, 6>;
    using Passphrase = std::array<std::uint8_t, 9>;

    ChildBootHandoff(std::uint64_t child, const Mac& host, const Passphrase& passphrase) {
        if (!IsChildTitle(child) || host == Mac{} || (host.front() & 1))
            return;
        title = child;
        std::copy(host.begin(), host.end(), bytes.begin());
        std::copy(passphrase.begin(), passphrase.end(), bytes.begin() + host.size());
    }
    ChildBootHandoff(const ChildBootHandoff&) = delete;
    ChildBootHandoff& operator=(const ChildBootHandoff&) = delete;
    ChildBootHandoff(ChildBootHandoff&& other) noexcept
        : title(std::exchange(other.title, 0)), bytes(std::exchange(other.bytes, {})) {}
    ChildBootHandoff& operator=(ChildBootHandoff&& other) noexcept {
        if (this != &other) {
            title = std::exchange(other.title, 0);
            bytes = std::exchange(other.bytes, {});
        }
        return *this;
    }

    [[nodiscard]] bool Apply(Core::System& system);

private:
    std::uint64_t title{};
    std::array<std::uint8_t, 16> bytes{};
};
} // namespace Service::DLP
