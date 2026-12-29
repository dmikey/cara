// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

namespace Cara {
// SDL's mapped controller and the raw joystick bindings share one device.
// Reserve only the three physical controls used by the pointer.
struct StylusMask {
    std::atomic<const void*> device{};
    std::atomic<int> horizontal{-1}, vertical{-1}, click{-1};
    bool Reserved(const void* joystick, int index, bool button) const {
        return joystick && device.load() == joystick &&
            (button ? index == click : (index == horizontal || index == vertical));
    }
};
inline StylusMask stylus_mask;

struct Stylus {
    double x=160, y=120;
    bool visible=false, down=false, block_click=true, block_move=true;
    void Suspend() {
        visible=down=false;
        block_click=block_move=true;
    }
    void Update(double dx, double dy, bool pressed, double seconds) {
        visible=true;
        if (!pressed) block_click=false;
        down=pressed && !block_click;
        const double radius=std::hypot(dx,dy);
        if (radius<=.15) block_move=false;
        if (block_move || radius<=.15 || !std::isfinite(radius)) return;
        const double distance=std::clamp(seconds,0.,.05)*280.*
            std::min(1.,(radius-.15)/.85)/radius;
        x=std::clamp(x+distance*dx,0.,319.);
        y=std::clamp(y+distance*dy,0.,239.);
    }
};
}
