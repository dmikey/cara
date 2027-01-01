// SPDX-License-Identifier: GPL-2.0-or-later
#include "ios/game_tuning.h"

using Cara::Tuning::Predict;
using Cara::Tuning::Decision;
using Cara::Tuning::Evaluate;
using Cara::Tuning::Reason;
constexpr auto title = 0x0004000000055F00ULL;
constexpr auto hardware = "iPad16,3";
constexpr auto os_build = "24C69";
static_assert(Predict(title, hardware, os_build, true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title+1, hardware, os_build, true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, "iPhone", os_build, true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, "older", true, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, os_build, false, 1, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, os_build, true, 2, true, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, os_build, true, 1, false, 100, true, 100, false, false));
static_assert(!Predict(title, hardware, os_build, true, 1, true, 150, true, 100, false, false));
static_assert(!Predict(title, hardware, os_build, true, 1, true, 100, false, 100, false, false));
static_assert(!Predict(title, hardware, os_build, true, 1, true, 100, true, 70, false, false));
static_assert(!Predict(title, hardware, os_build, true, 1, true, 100, true, 100, true, false));
static_assert(!Predict(title, hardware, os_build, true, 1, true, 100, true, 100, false, true));
static_assert(Evaluate(title, hardware, os_build, true, 1, true, 100, true, 100, false, false)==Decision::Predict);
static_assert(Evaluate(title+1, hardware, os_build, true, 1, true, 100, true, 100, false, false)==Decision::NoMeasuredProfile);
static_assert(Evaluate(title, hardware, "older", true, 1, true, 100, true, 100, false, false)==Decision::OSBuild);
static_assert(Evaluate(title, hardware, os_build, true, 2, true, 100, true, 100, false, false)==Decision::Resolution);
static_assert(Reason(Decision::NoMeasuredProfile)=="no measured profile for this title and device");
constexpr auto se3 = "iPhone14,6";
constexpr auto build = "24B156";
static_assert(Evaluate(title, se3, build, true, 1, true, 100, true, 100, false, false)==Decision::PreparedIndices);
static_assert(!Predict(title, se3, build, true, 1, true, 100, true, 100, false, false));
static_assert(Evaluate(title, se3, "other", true, 1, true, 100, true, 100, false, false)==Decision::OSBuild);
static_assert(Evaluate(title+1, se3, build, true, 1, true, 100, true, 100, false, false)==Decision::NoMeasuredProfile);
static_assert(Evaluate(title, se3, build, true, 3, true, 100, true, 100, false, false)==Decision::Resolution);
static_assert(Evaluate(title, se3, build, true, 1, true, 100, true, 100, true, false)==Decision::FrameSkip);
static_assert(Evaluate(title, se3, build, true, 1, true, 100, true, 100, false, true)==Decision::DisplayEffects);
int main() {}
