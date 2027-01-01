// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
namespace Cara::Motion {
// The guest never consults this clock. Each midpoint reserves the next tick
// for the authoritative image. A backlog always takes priority over synthesis.
struct Clock {
    unsigned fastTicks = 0;
    double last = 0;
    bool realDue = false;
    void tick(double target) {
        const double dt = target-last;
        fastTicks = last>0 && dt>.005 && dt<.010 ? (fastTicks<4?fastTicks+1:4) : 0;
        last = target;
    }
    bool interpolate(double interval, bool continuous, bool backlog) {
        realDue = fastTicks>=3 && continuous && !backlog && interval>.009 && interval<.024;
        return realDue;
    }
    void presentedReal() { realDue=false; }
};
}
