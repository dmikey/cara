// SPDX-License-Identifier: GPL-2.0-or-later
#include <cassert>
#include <cstring>
#include "cara/native_mac/native_cpu_defaults.h"

int main() {
    using namespace NativeMac;
    static_assert(ShouldDefaultSecondaryLink(true, nullptr));
    static_assert(!ShouldDefaultSecondaryLink(false, nullptr));
    static_assert(!ShouldDefaultSecondaryLink(true, "0"));
    static_assert(!ShouldDefaultSecondaryLink(true, "1"));
    static_assert(!ShouldDefaultSecondaryLink(true, ""));
    static_assert(!ShouldDefaultSecondaryLink(false, "1"));

    constexpr auto key = "CARA_FASTINTERP_SECONDARY_LINK";
    unsetenv(key);
    ApplySecondaryLinkDefault();
    ApplySecondaryLinkDefault();
    const char* value = std::getenv(key);
    if (IsM1FamilyMac())
        assert(value && std::strcmp(value, "1") == 0);
    else
        assert(!value);

    const char* overrides[] = {"0", "1", "", "other"};
    for (const auto* existing : overrides) {
        setenv(key, existing, 1);
        ApplySecondaryLinkDefault();
        assert(std::strcmp(std::getenv(key), existing) == 0);
    }
}
