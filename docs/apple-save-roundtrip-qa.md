# Apple save-state round trip

The Mac harness used checkout `4230be66`, existing Apple silicon core libraries and a headless software LCD renderer. The physical M4 iPad ran private build 26 with FastInterp and GLES. Its runtime reported engine revision `1b4cb7f9`. These are local core and device checks. The commercial-game results cover startup and loading screens. They do not establish recovery during a race, preservation of on-disk game progress, or compatibility with every previous release.

## Protect the original data

Use a disposable offline QA container on each device, separate from personal saves and sync. Use the same trusted game revision and system mode throughout. Copy each checkpoint into an empty test location. Never replace a preexisting comparison checkpoint. Keep game images, states, backups, device logs and frame captures private. A state contains game memory and can refer to external files. Restoring one does not undo changes to emulated SD or NAND storage.

## Mac migration and recovery

For a repeatable baseline, follow the [portable release test](save-states.md#release-requirement) on an Apple silicon Mac. The additional local checks used the following procedure.

1. Generate a counter ELF with `python3 tools/make_test_elf.py counter.elf`. Run the software-rendered `cara-save-state-self-test counter.elf OUTPUT_DIRECTORY` twice with fresh output directories. Leave `CARA_TEST_JIT` unset for FastInterp and set it to `1` for JIT.
2. For the legacy writer, build the same test with the pre-v2 `emulator/src/core/savestate.cpp` from `fbb9397b` against the same core and generated fingerprint. Keep that executable separate. This exercises the former writer with the current serialization graph. It does not reproduce a complete archived build.
3. Set `CARA_TEST_TRANSFER=1` and create a v1 file with the legacy executable on each backend. For each run, copy that output into both `input.carastate` and `output.carastate` in a fresh directory. Run the current test on the original backend. Check the untouched input and `output.carastate.v1-backup` byte for byte against v1. Confirm that the new output starts with `CARAST02`.
4. Copy each migrated output into a fresh process as `input.carastate` on the other backend, then transfer its output back. Compare the producer's `saved.txt` and consumer's `restored.txt` before continuation. Verify backend IDs at byte offset 180, with 0 for FastInterp and 2 for JIT.

Both backends passed deterministic continuation, 12 repeated loads each, numbered slots, slot bounds, previous-copy preservation, corrupt replacement refusal, malformed and incompatible input rejection, and rollback after late deserialization failure. Both v1 backups matched exactly. All six migration and transfer comparisons matched all 85 observed values. The counter advanced after restore.

## Mario Kart 7 USA

1. On the M4, use original 3DS mode, 100% guest CPU speed, GLES at 1× and an empty diagnostic directory. Set `CARA_BENCHMARK_FRAMES=600`, `CARA_STATE_TEST_SAVE_FRAME=240` and `CARA_STATE_TEST_LOAD_FRAME=300`. Inspect `save-state-test-status.json` and the final benchmark status. Copy `device-test.carastate` out after the run.
2. For the Mac check, use a diagnostic harness based on `save_state_self_test.cpp`. Use the actual game instead of the counter ELF. Omit synthetic memory markers and counter assertions. After loading the game, call `LoadStateFromPath` with the M4 file. Count top-screen callbacks in `PresentSoftwareFrame`. Record all 16 registers and CPSR for each of four CPU objects, plus `CoreTiming().GetTicks()`. The global timer remained zero during this single-core run, so it cannot establish progress.
3. Advance 20 frames, record the state and call `SaveStateToPath` to a new file. Run 10 more frames, reload that file and check exact register and active-timer equality. Advance 20 more frames. Compare the top LCD bytes every 10 frames. Repeat in a fresh process with the other backend.
4. To test the return trip, copy the Mac JIT output into an empty `Documents/cara/profile-comparison.carastate` on the QA iPad. Set `CARA_PROFILE_LOAD=1`, `CARA_PROFILE_PER_TITLE=0` and `CARA_BENCHMARK_FRAMES=360`. Unset the state-test and profile-save variables. Check for a successful result, continued rendering and a later game screen.

The M4 reported a successful load at frame 300 and finished 600 frames with result code 0. Both Mac backends imported the M4 state and passed their own save and reload. The three 69-value snapshots matched across Mac backends. Active ticks advanced from 1,072,467,440 to 1,161,838,060 and then to 1,251,208,680. All five sampled top LCD frames matched byte for byte across backends. Frame 40 reproduced frame 30 after replay. The logo and loading indicator were visible.

The return trip passed. The Mac JIT output was copied back and compared byte for byte before loading. The iPad ran 360 refreshes with no pause or load error. At refresh 20 the upper screen showed the loading logo and the lower screen was black. At 360 the upper screen showed title artwork and the lower screen showed the selectable game modes. This was a direct transfer, so it does not verify iCloud delivery.

## New Super Mario Bros. 2 USA

In New 3DS mode the Mac JIT saved at frame 300. A fresh FastInterp process matched all 69 register, status and global tick values at import and 20 frames later. Both local save and reload checks passed. The sampled top screen stayed static, so this test establishes CPU and timing continuity only.
