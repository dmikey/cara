#!/usr/bin/env bash
# Compile generic standalone source only; runtime GLSL/payloads stay private.
set -euo pipefail
out=${1:?expected output directory}
compiler=${2:?expected NDK aarch64-linux-android30-clang++}
mkdir -p "$out"
root="$(cd "$(dirname "$0")/.." && pwd)"
"$compiler" -std=c++20 -O2 -Wall -Wextra -Werror -static-libstdc++ \
    "$root/emulator/src/android/jni/tests/gles_vertex_parity.cpp" \
    -lEGL -lGLESv3 -o "$out/cara_vertex_parity"
