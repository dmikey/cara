# M4 gameplay checks

Use the private app with disposable save data. These measurements used the 11-inch M4 iPad Pro (iPad16,3), Cara development build 14, CaraInterp, native GLES3 at 1×, sound enabled, fixed guest CPU 100%, speed limit 100% and no adaptive presentation. They apply to the exact USA title IDs below. They are separate from the M1 library sweep.

## How to read the results

Cold means Cara did not restore pipelines for the game. Warm means a new process loaded a nonempty pipeline cache. The driver cache remained intact throughout. Preparation time precedes the refresh clock. The reported CPU, submission and shader fields overlap. A large draw submission time can include driver work or a wait and does not prove GPU saturation.

Each pair uses the same scripted input, timing windows and two LCD capture points. Compare guest ticks, PCs, draw requests, command lists and presentation first. Compare both panels independently, excluding borders. A flat panel by itself cannot establish a match. Human review of both runs is required before labeling gameplay. Matching pixels show repeatability, not reference accuracy. Raw traces, filenames, checkpoints and screen images stay on the private drive.

The importer expects sibling folders under a private run directory with device details.json in their parent. Each contains plan.json, benchmark-status.json, runtime-status.json, audio-status.json, frame-timing.json, refresh-timing.csv, emulator.log, benchmark-frame.{json,rgba} and parity-N-benchmark-frame.{json,rgba}. N is the earlier capture refresh. Use an aligned start at 1 plus a multiple of 120. The last refresh is included. Whole-replay timing is retained for runs with an excluded lead-in.

## New Super Mario Bros. 2 Gold Edition

Use an initialized save past the welcome prompt. Run 5,400 refreshes. Press A every 80 starting at 90 through 5,300. Press Start for six refreshes at 600, 2,100 and 3,300. Hold right on the circle pad during [3920,4000), [4340,4690) and [4870,5160). Both runs showed the jump toward the Goomba at 4,500 and a retry with four lives at 5,400 in World 1-1. Both LCDs and the full guest ledger matched.

```sh
python3 tools/import_m4_pair.py --cold "$RUN/M3" --warm "$RUN/M4" --title 0004000000137E00 --scene gameplay --first 4321 --confirmed-input --database "$WORK/review.json"
```

The 1,080-refresh gameplay means were 16.714 and 16.715 ms. The slowest refresh across each entire run was 891.08 ms at 3,086 cold and 593.30 ms at 272 warm. The latter persisted with zero recorded in-window shader compilation after 79 programs were restored in 38.98 ms. The surrounding 120-refresh window averaged 5.22 ms in submission. Instrument the driver boundary before attributing the entire spike to compilation.

## WarioWare Gold

Reject W1 vs W2. The first created save data. The second already had it. Guest timing diverged by 120 and draw counts by 240. One run showed a transition at 6,900 and microgame 2 at 7,560 while the other showed the cave scene. A separate test checkpoint was correctly refused because the previous game owned the slot.

With an initialized save, run 3,960 refreshes with A every 85 starting at 90. Inspect 2,580 and 3,960 on both LCDs. The first capture showed the Keep out! prompt and playable lower screen. The second reached microgame 4 with two lives. Cold and warm guest ledgers and both LCDs matched. Both means were 16.71 ms. Restoring 42 programs did not improve gameplay p99 (20.76 vs 20.80 ms).

```sh
python3 tools/import_m4_pair.py --cold "$RUN/W4" --warm "$RUN/W5" --title 00040000001D1C00 --scene gameplay --first 2401 --confirmed-input --database "$WORK/review.json"
```

## LBX USA (0004000000147100) — missing upper 3D layer

Use the private Navarro’s shop checkpoint in the same engine build. For new cross-title runs set CARA_PROFILE_PER_TITLE=1 on both save and load. This isolates diagnostic checkpoints from each other. The original single-file route remains the default. A checkpoint can initialize GLES twice. Record restored programs per pass and charge both prewarm durations.

Replay 960 refreshes with no button presses and circle movements 170:320:1:0,410:540:0:1,770:860:-1:0. Inspect both LCDs at 150 and 960. The default packed path repeated the same broken upper image cold and warm. The HUD and map survived. Keep this pair out of the gameplay passes.

* Disabling VS uniform reuse or disabling vertex upload, order and index reuse did not restore the scene.
* CARA_PACKED_VERIFY=1 checked 80,313 packed draws with zero mismatches against VertexLoader. This compares host bytes before upload. It cannot verify the actual shader input, index texture or transformed position.
* CARA_GPU_PACKED_INPUTS=0 restored Van, the other characters and the entire shop. The game used 96,918 GPU vertex draws and zero CPU vertex draws. This control expands attributes on the host. Against CARA_CPU_VERTEX=1 each upper capture differed on four pixels out of 96,000 by at most one RGB level. Both lower captures matched exactly. Movement changed both the character and map.
* Discard the fetch-reuse comparison because both launches returned the same PID. Require separate launches and independent caches when changing the shader decoder.

The evidence isolates packed vertex delivery. It does not establish a compositor bug or justify a title-specific CPU override. Check active layout uniforms, uploaded indices and post-transform positions on the device before choosing a fix.

### Packed GLES correction and regression check

On the M4, the black frame was already missing scene contributions before the HUD. In the diagnostic sequence the same upper-panel sample cleared on draw 0 in both paths. Draw 4 (612 vertices) and draw 19 (705 vertices) changed it only in the decoded control. Layout and sampler queries found the expected units and no GL error. Reading back positions on draw 4 returned the preceding HUD values in the broken run. Stale feedback alone cannot establish why a driver failed to emit vertices.

The same packed input rendered correctly when the triangle reference and current vertex shared a single call site. Both evaluations still run for the second and third vertex. Only the current vertex supplies the final position, and the quaternion sign correction still uses the first vertex. This is consistent with compiler pressure from duplicating a large guest program. The driver's internal limit is unknown. Keep the change local to iOS GLES packed programs reading at least nine input registers, the width reproduced here. Keep separate shader caches across source changes.

The 960-refresh diagnostic replay used 96,934 GPU vertex draws including 80,329 packed draws, with zero CPU vertex draws. Guest counters and both LCDs at 150 and 960 matched the decoded GPU control. Compare the same engine and checkpoint with the shader cache disabled in both runs. Set CARA_GPU_PACKED_INPUTS=0 only for the control. Use the walk above, inspect Van and the lower map, then run the following check.

```sh
python3 tests/m4_packed_gameplay.py "$RUN/packed" "$RUN/decoded"
```

The clean M4 build from a normal boot reached the shop with the floor, shelves, characters and map visible. The 16,800-refresh segment recorded 1,322,698 GPU vertex draws and no CPU vertex draws. The 960-refresh walk then matched the reference on both screens with cold and warm Cara caches. Cold mean/p99/worst was 16.716/34.975/36.812 ms (refresh 300), warm 16.722/34.549/40.012 ms (refresh 1). Both runs issued 96,934 GPU draws including 80,329 packed draws and zero CPU vertex draws. The warm checkpoint restored seven programs per initialization. This covers the shop and movement, not a full playthrough.

## Private M4 build 26

The engine reported `1b4cb7f9`. Tests used the same 1× GLES, CaraInterp, 100% guest clock and speed cap, sound on and frame skip off. Each run used a new process. Only the private application's title-specific shader file was cleared for cold runs. Leave the system driver cache alone. Use the importer above after watching both screens and confirming that inputs affected play.

Do not combine `CARA_TEST_PRESS_A_FRAMES` with `button_a` segments. The first script owns A throughout the run, so later holds will be ignored. A grid test with this conflict left the kart stationary. The importer now rejects that combination and the analogous Start conflict. For runs that diverge, `mismatched_window_ends` identifies the affected counters and `identical_lcd_frames` records exact, nonuniform screen matches independently. Neither grants a gameplay pass.

### Mario Kart 7 USA

Use six-refresh A segments starting every 75 refreshes from 90 through 2490, then hold A from 2550 to the end at 3720. Leave the legacy A script empty. Inspect refresh 3110 and the final frame. Mario advanced through the course with the lower map tracking him from seventh to eighth. All four LCD comparisons matched. Guest tick counters differed in the windows ending at 120 and 240. The remaining windows matched, including the PICA counts. This normal boot is diagnostic only.

During refreshes 2881–3720 the cold median, p99 and worst were 16.74, 19.92 and 51.76 ms. Warm restored 84 programs and measured 16.75, 19.53 and 20.69 ms. These numbers include capture overhead. A single cold/warm pair cannot establish a change in optimization policy. Use the [separate warmup qualification](apple-predictive-shaders.md) for that.

### Star Fox 64 3D USA revision 3

Run 3600 refreshes. Tap A for six refreshes every 53 beginning at 114, tap Start for six at 205, 415, 1795, 2200 and 2650, and hold right from 2520 to 3588. Inspect 3200 and 3600. Both runs showed the craft at the right edge of the upper screen and the lower screen progressed to the training message. The lower image matched at 3200. Both upper images and the final lower image differed between runs. The guest counters also differed. Do not infer a renderer defect or a tuning win from these runs.

Across refreshes 3001–3600 the cold median, p99 and worst were 16.50, 23.00 and 108.28 ms. Warm restored 52 programs and measured 16.51, 22.52 and 26.14 ms. Training only, campaign untested.

### Fixed-checkpoint gameplay

Each pair below starts from a byte-identical private checkpoint, checked again after both replays. Use `CARA_PROFILE_PER_TITLE=1`, then `CARA_PROFILE_LOAD=1` in fresh processes for 960 refreshes. Leave the per-title shader file empty before the first replay and keep the resulting cache for the second. Both loads reinitialize GLES. Count the restored programs once per pass and charge time for both passes. Both captures of each LCD matched exactly within every pair, as did all eight 120-refresh workload windows. Times include the first refresh and captures. These are scene checks, not full-game ratings.

| USA game | Cold p50 / p99 / worst (ms) | Warm p50 / p99 / worst (ms) | Programs restored per pass |
| --- | --- | --- | --- |
| Mario Kart 7 | 16.75 / 20.37 / 116.67 | 16.77 / 20.06 / 47.98 | 41 |
| Kirby Triple Deluxe | 16.75 / 20.51 / 89.61 | 16.74 / 20.05 / 64.23 | 66 |
| Star Fox 64 3D rev 3 | 15.59 / 22.80 / 28.93 | 16.32 / 22.65 / 39.16 | 18 |

- Mario Kart 7 used the route above to save at 2880. Hold A from 1 to 960. Check the kart, rank and course map at 230 and 960.
- Star Fox used the training route above and saved at 3000. Check the ship moving right to left and the trainer speaking on the bottom screen.
- Kirby used the Star Fox A cadence until 3500, Start at 205, 415, 1500 and 1980, and right at 2600–2770 and 3000–3490. The normal boots collected three stars versus zero. Save at 3000 for the controlled test. Check Kirby floating and turning, with the bottom screen showing seven lives.
- For Star Fox and Kirby after restore, tap A for six every 53 from 35, hold right at 1–500 then left at 550–900. Check 240 and 960. All segment end points are exclusive.
