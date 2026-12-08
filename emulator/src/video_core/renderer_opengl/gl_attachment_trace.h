// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
namespace OpenGL {
#if defined(__ANDROID__) && defined(CARA_ANDROID_GLES_ATLAS)
bool ExportFramebufferTransitions(const std::string& path);
#endif
}
