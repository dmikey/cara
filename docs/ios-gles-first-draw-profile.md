# M4 Luigi first-draw profile

Source baseline `d9ff5f05`, 1200-refresh replay on the M4 iPad. FastInterp, 100% guest CPU clock, GLES, 1×, audio on, pacing on, adaptive frame skip off. The Cara shader cache was cold; the system driver's private cache was not controlled. Raw traces and game data remain private on the Fast drive.

| Cold observation | Value |
| --- | ---: |
| Worst refresh 531 | 1102.68 ms |
| Refresh 538 | 890.56 ms |
| 25 vertex compilations | 54.01 ms |
| 44 fragment compilations | 101.70 ms |
| 54 links | 80.06 ms |
| 47 first-draw spans | 1801.66 ms |

At the first burst around refresh 531, 37 compile calls took 94.5 ms, 27 links took 41.4 ms, and 26 first draws took 917.1 ms. At the second burst around refresh 538, 15 compile calls took 49.9 ms, 19 links took 34.4 ms, and 20 first draws took 816.3 ms. The driver first draw dominates these two hitches; reducing GLSL translation alone cannot remove them.

A warm run recorded 6.33 ms across first draws and about 59.8 presented FPS, but the two runs diverged because the cold run created a guest save. It is **not** a matched performance comparison. A private shared-context prototype previously showed that priming the correct blend, attachment, and depth state can reduce first-draw cost on a different Luigi replay. Its external QA state file is unsuitable for release. The next candidate learns first-draw state locally, validates it against exact cached source pairs and driver identity, then primes only supported states on a private shared context. Adoption requires matched cold/warm replays with both LCDs and guest work checked, including startup and whole-run tails.

## Private learned-state replay, December 30

The opt-in candidate learns the first supported draw state for a source pair without a title-specific file. Its bounded sidecar checks the complete source key against the saved archive, a driver and OS identity, a checksum, and allowed GLES enums. The shared context uses an isolated 1×1 framebuffer and zero uniform buffer, publishes programs after `glFinish`, and the renderer rechecks exact source strings before adopting. The normal foreground compile remains available if priming is late or fails. The public setting remains off.

One 1200-refresh learning run in the separate QA app wrote 47 supported hints. Its next launch loaded 47 and logged all 47 primed by 1.28 seconds. The learned run and this warm run had matching refresh-540 and final images. They were warm and do not establish the cold benefit.

For the stronger comparison, two **new private bundle identities** received identical copies of the local Luigi save, source archive, and 47-hint sidecar. Each ran the same 1200-refresh, 1× FastInterp/GLES replay with guest CPU 100%, audio and pacing on, frame skip off. The primer ran **first**, then the disabled control. Both recorded identical guest-tick and PICA-draw ledgers at every 120-refresh checkpoint. The driver-private cache and thermal state were not independently reset or controlled. Each cell is one run, so the result needs repetition on other titles and devices before default enablement.

| Metric | Primer first | Control second |
| --- | ---: | ---: |
| Whole run, seconds | 20.18 | 22.03 |
| Refresh p50 | 16.72 ms | 16.71 ms |
| Refresh p99 | 26.15 ms | 28.66 ms |
| Worst refresh | 92.14 ms at 13 | 1037.51 ms at 310 |
| Slowest rolling 120-refresh mean | 17.40 ms | 33.06 ms |
| Refresh 531 / 538 | 17.83 / 17.91 ms | 17.79 / 17.89 ms |
| First 360 process CPU / refresh | 6.64 ms | 7.53 ms |
| First 360 draw submission / refresh | 0.42 ms | 5.46 ms |
| First 360 shader compile / refresh | 0.04 ms | 0.68 ms |

In the fresh primer run, the worker logged **47 ready of 47** by 3.39 seconds and at least **40 adopted** by 5.79 seconds. The control still hit the large refresh-310 draw stall even though it ran second. This is evidence that matching the saved draw state matters beyond linking shaders. The worker's own CPU and GPU time, first-draw totals within these fresh runs, and a driver-private cache reset were **not measured**. The whole-refresh and process-CPU figures include overlapping work; they do not establish how much GPU work moved. Existing `gpu_wait_ms` counters reported zero and are not a complete measure of GLES driver waits. Startup work did not disappear entirely: the primer run's worst refresh was 92 ms at refresh 13. Keep the candidate opt-in pending suspension and broader-title checks.

Both screen panels matched byte for byte between the fresh runs at refresh 540 and 1200. At 540 the top/bottom SHA-256 prefixes were `786ac00f952b7c76` / `271911ff1f13c10d`; at 1200 they were `fb03f9bfd1a02b7d` / `ffbe9826b052888b`. Both panels contained non-flat image data at both checkpoints. The private QA data and raw traces remain on the Fast drive and are excluded from Git.
