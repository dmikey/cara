#!/usr/bin/env bash
# Generic source only; runtime modules/payloads/reference output stay private.
set -euo pipefail
out=${1:?expected output directory}
compiler=${2:?expected NDK aarch64-linux-android30-clang++}
mkdir -p "$out"
root="$(cd "$(dirname "$0")/.." && pwd)"
"$compiler" -std=c++20 -O2 -Wall -Wextra -Werror -Wno-missing-field-initializers -static-libstdc++ \
    "$root/emulator/src/android/jni/tests/vulkan_vertex_parity.cpp" \
    -lvulkan -o "$out/cara_vulkan_vertex_parity"
