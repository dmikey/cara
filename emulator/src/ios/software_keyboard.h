// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#import <UIKit/UIKit.h>
#include <functional>
#include <memory>
#include "core/frontend/applets/swkbd.h"

namespace Cara::iOS {

// The presenter must show the alert without pausing the emulation worker:
// the guest keyboard applet needs to keep polling for the submitted answer.
std::shared_ptr<Frontend::SoftwareKeyboard> CreateSoftwareKeyboard(
    std::function<void(UIAlertController*)> presenter);

} // namespace Cara::iOS
