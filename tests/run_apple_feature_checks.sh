#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Local fixtures only. Does not launch Cara or touch a connected device.
set -euo pipefail
cd "$(dirname "$0")/.."
out=$(mktemp -d "${TMPDIR:-/tmp}/cara-apple.XXXXXXXX")
trap 'rm -rf "$out"' EXIT
export TMPDIR="$out/" PYTHONDONTWRITEBYTECODE=1
cp emulator/src/ios/GameEvidence.json "$out/"
zstd=${ZSTD_PREFIX:-$(brew --prefix zstd)}
compile() {
    local name=$1
    shift
    echo "Checking $name"
    clang++ -std=c++20 -Iemulator/src "$@" -o "$out/$name"
}
for name in apple_tuning ios_game_file_health ios_figure_identity mac_layout mac_stylus \
    mac_graphics_preferences mac_resume_checkpoints apple_shader_storage ios_pipeline_cache \
    report_history dlp_discovery dlp_child; do
    compile "$name" "tests/${name}_test.cpp"
    "$out/$name"
done
compile dlp_transfer tests/dlp_transfer_test.cpp -lz
"$out/dlp_transfer"
compile dlp_lifecycle tests/dlp_lifecycle_test.cpp -lz
"$out/dlp_lifecycle"
compile rewind tests/ios_rewind_test.cpp -I"$zstd/include" -L"$zstd/lib" -lzstd
"$out/rewind"
compile nearby emulator/src/network/nearby_play_self_test.cpp
"$out/nearby"
for name in ios_instant_resume ios_game_compatibility apple_game_evidence ios_texture_pack; do
    compile "$name" -fobjc-arc "tests/${name}_test.mm" -framework Foundation \
        -framework CoreGraphics -framework ImageIO -lz
    "$out/$name"
done
compile library -fobjc-arc -framework Foundation emulator/src/ios/library_store{,_self_test}.mm
"$out/library"
compile sync -fobjc-arc -framework AppKit tests/mac_save_sync.mm \
    emulator/src/cara/native_mac/mac_save_sync.mm emulator/src/ios/save_sync.mm
"$out/sync"
compile movie -fobjc-arc tests/apple_movie_rgba_test.mm -framework AVFoundation \
    -framework Foundation -framework CoreMedia -framework CoreVideo
"$out/movie" "$out/sample.mp4"
test -s "$out/sample.mp4"
for name in import_m4_pair game_evidence retro_3ds_lookup; do
    python3 "tests/${name}_test.py"
done
