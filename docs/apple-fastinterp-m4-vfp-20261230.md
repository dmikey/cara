# Apple CaraInterp: M4 four-lane VFP check (2026-12-30)

## Scope

Private QA app only. The public iOS build and normal Cara app were not changed. This tested the existing `CARA_FASTINTERP_VFP_SIMD=3` mode against mode 0; it did not add a new handler or enable the mode by default.

The pinned upstream Azahar FastInterp is already bundled in Cara at revision `6b4e7f2e694514fdf2f72dc20368609b7cd4912e` (GPL-2.0-or-later; see `docs/fastinterp-upstream.json`). [Azahar 2127.0](https://github.com/azahar-emu/azahar/releases/tag/2127.0) calls out the interpreter introduced in [PR #2376](https://github.com/azahar-emu/azahar/pull/2376). Its primary decoded-record architecture is already present here. The previously suggested Azahar `4a147c5` commit changes translations, not FastInterp. GitHub's path history after the initial FastInterp PR shows only a license-header change before this check.

## Matched M4 check

- Physical M4 iPad, private `org.cara.m4games.d1229` QA app, `Luigi.3ds`, fixed local save and fixed A presses at refreshes 60, 210, 360, 510, 660, 810.
- Both runs: CaraInterp + native GLES3, 1×, 100% guest CPU, 100% cap, adaptive CPU/presentation and frame skip off, audio processing/output on, paced 960 refreshes.
- Mode 0 ran first, mode 3 second. Neither used recording. The same save file hash was retained. Each finished with code 0 and identical 494,531 GPU vertex draws / 289,404,174 vertices / zero CPU vertex draws.
- Final stacked 400×480 RGBA capture matched byte for byte (SHA-256 `708506aa06ea807f917cf2302d7860df90911f416d9b722595e977a623ff2787`), with no GL error. The top shows Luigi dialogue. The lower panel is the same mostly uniform dark scene in both runs; this endpoint does **not** validate active lower-screen gameplay.

| Window | Mode | p50 ms | p99 ms | Worst ms (refresh) | Emulation thread CPU ms/refresh | Process CPU ms/refresh |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Opening 1–600 | 0 | 16.731 | 28.664 | 57.740 (310) | 8.441 | 9.421 |
| Opening 1–600 | 3 | 16.711 | 28.300 | 48.815 (310) | 8.395 | 9.404 |
| Active 601–960 | 0 | 16.715 | 17.857 | 18.491 (877) | 11.728 | 13.110 |
| Active 601–960 | 3 | 16.717 | 17.576 | 18.195 (877) | 11.531 | 12.919 |

The active window shows ~0.19 ms less process CPU per refresh with mode 3, while whole-frame pacing remains near the 16.7 ms cap. The first-order A/B comparison and one title cannot establish that the startup tail changes came from VFP; shader and driver caches may have warmed. Do not turn mode 3 on by default from this check. Repeat B/A on the same scene and verify another VFP-heavy title with active lower-screen content first.

Private raw captures and timings: `/Volumes/Fast/Cara-Apple-FastInterp-1230/m4-mode0` and `m4-mode3`; do not publish ROM, save, or raw traces.

## App Store-safe direction

Cara's existing predecoded handlers require no executable-memory permission. Retained instruction-level samples identify repeated decoded operand and source-register reads, plus the common dispatch-table pointer load, as broad handler costs (`docs/host-pc-sampling.md`). Existing AL dispatch, ALU pairing, tick buckets, RAM burst, and VFP vector paths already address parts of this. A next change should target a common measured handler family and compare full-frame process CPU against unchanged guest work and both LCDs; a microbenchmark alone is insufficient. Keep flags, memory order, ticks, faults, and event boundaries exact.
