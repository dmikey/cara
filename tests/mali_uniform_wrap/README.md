# Android GLES uniform wrap check

Build with the Android NDK for a connected arm64 test device. Run from the
repository root with ANDROID_NDK_HOME, ANDROID_SERIAL and TMPDIR set.
Adjust the host directory for Linux.

```sh
(
  set -eu
  compiler="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/darwin-x86_64/bin/aarch64-linux-android26-clang"
  local_bin=$(mktemp "$TMPDIR/cara-wrap.XXXXXX")
  trap 'rm -f "$local_bin"' EXIT
  "$compiler" -std=c11 -O2 tests/mali_uniform_wrap/probe.c -o "$local_bin" -lEGL -lGLESv3
  remote=$(adb shell mktemp -d /data/local/tmp/cara-wrap.XXXXXX)
  trap 'rm -f "$local_bin"; adb shell "rm -f $remote/probe && rmdir $remote"' EXIT
  adb push "$local_bin" "$remote/probe"
  adb shell "chmod 700 $remote/probe && $remote/probe"
)
```

The probe draws one unique RGBA sentinel per pixel in an offscreen 64×64
pbuffer. A 13-slot ring forces 315 wraps before the single readback per mode.
Slots use the driver's UBO alignment. The modes exercise the following patterns.

1. One mutable buffer, invalidating on wrap and explicitly flushing each range.
2. Two mutable buffer names alternating on wrap, preserving the same map flags.
3. Three coherent persistent pages with a fence before page reuse. This mode
   prints SKIP if EXT_buffer_storage is unavailable.

The physical RG Slide (Mali-G57, GLES 3.2 r40p0, 16-byte alignment) passed
all three modes. The local run used cross-target Clang and LLD with the device's
system EGL and GLES libraries at runtime. The NDK command above is the
portable build recipe.

This isolated driver test does not execute Cara's allocator, state cache or
guest CPU. A passing result cannot establish a speedup. Leave the Slide's
validated persistent default in place. For gameplay comparisons hold JIT,
same scene, both displays, audio, 1× resolution, 100% guest CPU and no frame
skip constant. Verify matching screen outputs and compare wall time and tails
before separately repeating a winning GPU variant with FastInterp.

## Physical RG Slide Gadd replay

The previously installed Android QA build ran six fresh copies of the same
Gadd checkpoint. The configuration selected JIT, fixed guest CPU and speed
limit at 100%, GLES Atlas at 1× and adaptive frame skip off. Packed layout,
raster state and packed fetch reuse stayed on in both modes.

Two instrumented runs produced identical RGBA bytes and guest ticks at
refreshes 120 and 720. The upper LCD changed between captures. The lower LCD
was solid #312842 in both, so changing lower-screen content remains untested.
Persistent writes totaled 239,761 with zero recorded page waits when enabled
and zero writes when disabled.

Four separate timing runs used persistent, mutable, mutable, persistent order
with LCD capture and detailed renderer tracing off. Each run reported 720
consecutive intervals through refresh 721. Discarding the first 120 per run
left 1,200 pooled samples per mode. Values are milliseconds per refresh.

| Buffer mode | Mean | Median | p99 (nearest rank) | Worst |
| --- | ---: | ---: | ---: | ---: |
| Persistent | 29.862 | 29.682 | 36.007 | 41.924 |
| Mutable | 29.903 | 29.689 | 35.987 | 40.984 |

The median difference was smaller than run-to-run variation and reversed
direction across pairs. Neither mode reached 16.7 ms. These results support
keeping defaults unchanged. This QA build logged an input overlay loading
error at startup but completed all six replays. It did not exercise the
current checkout, FastInterp or two-name rotation during gameplay.
