# Owner-chain observer: synthetic CPU component result

The standalone component passed once against the actual production observer
header. This follows the frozen [source-only schema](gadd-owner-chain-trace-source-20261212.md);
its “not compiled” wording records the earlier source-review stage. The Android
JNI/renderer hooks remain **unbuilt and physically untested**. No speed gain or
default activation is claimed, and the installed private APK remains the old
`5521aebe` build.

All 16 clearly synthetic cases passed with ASan and UBSan. Apple clang 21.0.0
and an explicit, hash-bound MacOSX27.2 SDK were used. Compilation took 1.727 s;
the helper took 0.576 s. Both stages exited 0, were reaped without forced cleanup,
and had no surviving owned processes. The original installed-app/gameplay-lock/
foreign-compiler host guard remained enabled. No old 104/4,480-case suite was
repeated. No emulator, GL/JNI, Android build, device or native gameplay ran.

The cases cover disabled non-observation, copied Surface lifetime and no retained
reference, signed rectangles, different same-base views, row/field caps, foreign
and post-seal hooks, selected-vs-overridden binding metadata, transfer closure,
incomplete exit, backward frames, explicit unsupported coverage, balanced declined
transfer, known absent stage zero vs unknown handle, and a controlled
read-before-seal/CAS-after-seal interleaving on the actual admission atomic.
The latter checks the primitive's controlled interleaving; it is not formal race
proof. Synthetic IDs/layouts do not establish real producer placement, JNI/GL
thread ownership, actual resource lifetime, pixels or performance.

The next proposed build is only the existing Android workflow's Atlas/GLES32
matrix, with `device_release=false`, `probe_only=false`, `preview=false`. The jobs debug-sign their APKs and upload the expected APK/symbol Actions artifacts.
No workflow permission/job changes, distribution signing, public release, store
upload or install are implied.
CMake already compiles all three renderer callsite files and Android JNI source.
The new header is included directly and is also covered by the core's recursive
video_core header fingerprint input. Its natural new fingerprint must come from
that real build; a genuine compatible seed is required later. Source/ABI headers
or old archives must not be patched to bypass that requirement.

[Manual component summary](evidence/owner-chain-source-20261212/COMPONENT-SCALAR-REPORT.json)
contains only selected results and proof hashes. Raw host receipts and outputs
remain local. Independent source/plan review and an explicit parent release are
still required before any remote build, install, seed or native measurement.
