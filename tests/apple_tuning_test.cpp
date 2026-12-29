// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/game_tuning.h"

using Cara::Tuning::Predict;
constexpr auto title = 0x0004000000055F00ULL;
constexpr auto hardware = "iPad16,3";
static_assert(Predict(title, hardware, true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title+1, hardware, true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, "iPhone", true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, false, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, true, 2, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, true, 1, false, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, true, 1, true, 150, true, 100, false, false));
static_assert(!Predict(title, hardware, true, 1, true, 100, false, 100, false, false));
static_assert(!Predict(title, hardware, true, 1, true, 100, true, 70, false, false));
static_assert(!Predict(title, hardware, true, 1, true, 100, true, 100, true, false));
static_assert(!Predict(title, hardware, true, 1, true, 100, true, 100, false, true));
int main() {}
