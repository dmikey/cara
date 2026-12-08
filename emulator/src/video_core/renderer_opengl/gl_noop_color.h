// Copyright 2026 Cara contributors
// Licensed under GPLv2 or any later version. See license.txt.
#pragma once
#include <cstdlib>
#include <cstring>
namespace OpenGL::NoOpColor {
// One immutable process policy, shared by source generation and disk identity.
inline bool Enabled() {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
    static const bool enabled = [] {
        const char* value = std::getenv("CARA_GLES_NOOP_COLOR_DCE");
        return value && std::strcmp(value, "1") == 0;
    }();
    return enabled;
#else
    return false;
#endif
}
} // namespace OpenGL::NoOpColor
