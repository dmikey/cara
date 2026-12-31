# Apple handheld development checks

These changes are development features. No store submission is implied.

## Hardware checks

On the M4 iPad Pro, the development library build completed 960 paced Dark Moon
refreshes in 16.0693 seconds. CaraInterp, OpenGL ES, 1×, fixed 100% guest CPU,
adaptive presentation disabled. The two stacked RGBA screens matched the earlier
control byte for byte at refreshes 600 and 960. This measures a warm replay,
not rewind overhead, cold startup or a performance profile comparison.
Core NFC reported reading unavailable on that iPad.

On the M1, the library's previous modal loop blocked the standard About panel.
The UI regression test opens the actual panel, checks that the visible panel
receives keyboard focus and that no modal session is active, and closes the library.
The same test checks settings save, cancel, keyboard and controller mapping.

## Reproduction and scope

- Run the Mac core with an isolated CARA_USER_DIR and
  `--mac-ui-self-test <output-directory>`. Check about_in_front in ui-result.json.
- Build `tests/ios_figure_identity_test.cpp` with C++20 and `-Iemulator/src`.
  It tests response parsing, not a physical tag. On an NFC-capable iPhone
  sign with a TAG-enabled provisioning profile. Use General → Scan amiibo
  with no game running. In a game, activate the game's reader, open the Cara
  menu, scan, then choose Remove amiibo to simulate lifting the figure.
  This reads a public model and UID. No authentication or figure writes are
  implemented. Guest state snapshots may contain the scanned identity.
- Run `python3 tests/apple_cia_launch_test.py <mac-core>` on an isolated Mac.
  Authored fixtures cover startup, replacement updates, malformed DLC,
  first DLC installation, refusal to overwrite DLC, and base save preservation.
  A real DLC entitlement and in-game discovery are separate checks.
- Rewind uses compressed snapshots spaced roughly five seconds apart. Its
  memory limit covers retained blocks and rollback, not temporary encoder and
  emulator workspace. It defaults off. Test foreground recovery, a load from
  history, the undo action and a low-memory warning with disposable saves.
- Separate game resume points use disk. They do not keep multiple emulator
  instances active. Save folder transfer and conflict checks were local.
  Live cross-platform cloud sync, Download Play, and RetroAchievements have
  not been verified. External screen transitions, controller-only navigation,
  physical haptics and MP4 sharing still need hands-on testing.

### Figure catalog

The offline data is a reduced copy of [N3evin/AmiiboAPI](https://github.com/N3evin/AmiiboAPI) with its MIT license. The Settings card checks the maintained catalog after a scan when the last successful copy is over a day old. Artwork comes from 8bitDream/AmiiboAPI on GitHub using only the public model ID. A catalog match does not imply support for a particular game, tag format or writing to a figure.

On Mac, run from the repository root in a disposable build directory or store the outputs outside the checkout.

```sh
curl -fsSL https://amiiboapi.org/api/amiibo/ -o ../live-figures.json
clang++ -fobjc-arc -std=c++20 -framework Foundation -Iemulator/src tests/ios_figure_catalog_test.mm -o ../catalog-test
../catalog-test ../live-figures.json emulator/src/ios/Figures/Figures.json
```

The test matched Waluigi (0014000002670102) in 930 bundled and 954 downloaded records. It rejected truncated JSON, duplicate identifiers and malformed rows. On hardware, scan twice, try Scan another, then disconnect the network and check the saved art and name again.

## December 29 development checks

Run `bash tests/run_apple_feature_checks.sh` on a Mac with Xcode, Python 3 and Homebrew zstd. Set `ZSTD_PREFIX` to an existing zstd installation to use another location. The suite uses temporary files and synthetic data. It does not launch a game or access a device.

The M4 received regular Cara build 18 in place over build 17. The app launched, and its library folder retained all three games. The signed binary included the private room and nearby host controls and omitted Online Rooms. The game details screen still needs an on-device visual check.

| Area | Evidence and remaining limits |
| --- | --- |
| Compatibility | All 138 bundled IDs have summaries. Six have matched M4 gameplay runs. The remaining 132 have no matched M4 gameplay pair. The Mac scanner test read the real LBX and WarioWare headers. A fixture covered the CIA lookup. Archives may still require Check File or first launch. |
| Gameplay | [M4 tests](m4-gameplay-checks.md) cover the LBX shop, WarioWare microgames and Mario World 1-1, Mario Kart 7 racing, Kirby Triple Deluxe and Star Fox training. They do not establish full-game compatibility. |
| Timing | LBX averaged 16.72 ms per refresh. The 272.64 ms interval at 2401 in the longer walk followed a synchronous diagnostic save at 2400. The shorter replays still show alternating long and short intervals. The refresh timer includes the previous pacing sleep. Measure LCD presentation separately before attributing those intervals to rendering. |
| Library and saves | Local checks covered file identification, metadata, playtime, resume, rollback, rewind storage and sync conflicts. Verify iCloud delivery between devices, prolonged rewind and recovery on memory pressure separately. |
| Controls and graphics | Mac layout, stylus and graphics policy tests passed. Check physical controller navigation, haptics and external display transitions on hardware. Automatic predictive scheduling is qualified for one Dark Moon M4 configuration. Report coverage does not imply automatic tuning. |
| Recording and accessories | Local MP4 encoding and figure catalog checks passed. Verify sharing on device. NFC figure reading needs a compatible iPhone. Physical writes are unsupported. |
| Multiplayer and achievements | Local packet and discovery tests passed. Verify a two-device match. Download Play still needs transfer and launch. RetroAchievements supports offline identification only. |
