// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdlib>
#if defined(__APPLE__) && defined(__aarch64__)
#include <TargetConditionals.h>
#if TARGET_OS_OSX
#include <mach/machine.h>
#include <sys/sysctl.h>
#endif
#endif

namespace NativeMac {
constexpr bool ShouldDefaultSecondaryLink(bool m1_family, const char* override_value) {
    return m1_family && override_value == nullptr;
}

inline bool IsM1FamilyMac() {
#if defined(__APPLE__) && defined(__aarch64__) && defined(TARGET_OS_OSX) && TARGET_OS_OSX && \
    defined(CPUFAMILY_ARM_FIRESTORM_ICESTORM)
    unsigned int family = 0;
    std::size_t size = sizeof(family);
    return sysctlbyname("hw.cpufamily", &family, &size, nullptr, 0) == 0 &&
           size == sizeof(family) && family == CPUFAMILY_ARM_FIRESTORM_ICESTORM;
#else
    return false;
#endif
}

inline void ApplySecondaryLinkDefault() {
    constexpr auto key = "CARA_FASTINTERP_SECONDARY_LINK";
    if (ShouldDefaultSecondaryLink(IsM1FamilyMac(), std::getenv(key)))
        setenv(key, "1", 0);
}
} // namespace NativeMac
