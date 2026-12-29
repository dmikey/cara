// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <string>
#ifdef __OBJC__
#import <AppKit/AppKit.h>
#endif
namespace Cara::MacUI {
const char* InspectGame(const std::string& path, std::uint64_t& title);
void RecordLibraryOpen(const char* path, std::uint64_t title);
#ifdef __OBJC__
void BuildLibrary(NSWindow* window, void (^play)(NSURL*));
#endif
}
