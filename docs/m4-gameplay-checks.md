# M4 gameplay checks

Use the private app with disposable save data. These measurements used the 11-inch M4 iPad Pro (iPad16,3), Cara development build 14, FastInterp, native GLES3 at 1×, sound enabled, fixed guest CPU 100%, speed limit 100% and no adaptive presentation. They apply to the exact USA title IDs below. They are separate from the M1 library sweep.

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
