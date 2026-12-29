# M4 shader, vertex and scheduler experiments

December 29, 2026. Physical iPad Pro 11-inch (iPad16,3). A development build from the working tree based on 4230be66 used native GLES3 at 1×, FastInterp, 100% fixed guest clock, 100% speed cap, audio and no adaptive presentation. Debugger checks and sharing were configured in this private build. The public build disables them. Do not use these numbers as a release benchmark.

Each cell is emulation-thread CPU milliseconds per refresh, followed by elapsed p99 in milliseconds. Separate runs use separate processes. Each switch was tested alone. Comparisons are exploratory and subject to device load and temperature.

| Scene | Control | Reuse identical shader words | Map fallback registers once per draw | Borrow the scheduled timer |
|---|---|---|---|---|
| Luigi, file select into lab | 10.006 / 27.71 | 10.560 / 27.39 and 10.339 / 27.89 | 9.950 / 26.35 | 10.008 / 27.77 |
| LBX, Navarro’s shop | 4.937 / 34.73 and 4.904 / 34.55 | 4.945 / 34.95 and 4.888 / 34.38 | 4.902 / 35.18 | 4.918 / 34.71 |
| WarioWare Gold, stadium introduction | 7.236 / 20.56 | 7.289 / 20.92 | 7.308 / 20.59 | 7.312 / 20.62 |
| Mario Kart 7, Toad Circuit | 5.213 / 20.42 and 5.150 / 20.08 | 5.132 / 20.06 and 5.134 / 19.92 | 5.097 / 19.80 | 5.188 / 21.10 |

## Reproducing the measurements

Use the private harness with CARA_CPU_BACKEND=fastinterp, CARA_PROFILE_GUEST_CPU_PERCENT=100, CARA_ADAPTIVE_GUEST_CPU=0, CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1, CARA_PACED_BENCHMARK=1, CARA_MAX_SPEED_PERCENT=100, CARA_BENCHMARK_AUDIO=1, CARA_REFRESH_TIMING=1, CARA_HOST_CPU_TIMING=1. Warm up separately. The driver reported zero program binary formats. A second launch does not establish that a disk binary cache was restored.

- Luigi used an initialized File 1 with A every 150 refreshes starting at 60. Compare 540 and 960. Exclude the first empty-profile run and the control that created a save. The first launch took 1150.499 ms at refresh 531. This does not isolate the cost of shader compilation. The final lab panel below the dialogue was flat, so the file-select capture is the useful lower-screen check.
- LBX used the private shop checkpoint, no buttons and circle movements 170:320:1:0,410:540:0:1,770:860:-1:0. Compare 150 and 960.
- WarioWare used A every 85 starting at 90. Compare 2580 and 3960. These captures showed the introduction. Do not claim microgame coverage.
- Mario Kart used the per-title race checkpoint and held A from 1 to 960. Compare 230 and 960.

Every retained comparison matched guest ticks, per-core ticks and PCs, PICA draw requests, command lists, post-IRQ draw requests and top swaps in every 120-refresh window. Both LCDs matched exactly at both capture points, with zero capture GL errors. This checks repeatability against Cara, not original hardware accuracy.

## Decision

Keep all three changes experimental. CARA_PICA_REUSE_WORDS skipped identical shader writes without changing mirrored writes, offsets or batching. Mario Kart's mean thread cost improved slightly but its repeat had an 85.67 ms first refresh versus 54.18 ms for the paired control. LBX hit 542.09 ms at refresh 60 on one run. A repeat peaked at 45.34 ms. The cause remains unknown.

CARA_PICA_DRAW_IO only affects software vertex processing. Mario Kart had 102 CPU draws and 176405 GPU draws. The other three had zero CPU draws, so their movement is noise for this experiment. CARA_TIMING_BORROW_TIMER avoided copying a shared timer reference without changing the event queue. None earned a production default. Next measure GPU draw setup and readback directly. The aggregate GPU wait field was zero and cannot rule out driver waits within other calls.

Private experiment patch, scripts, counters and captures stay on the Fast drive. No game assets, screenshots or save data belong in the repository.
