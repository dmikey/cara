# Apple handheld development checks

These changes are development features. No store submission is implied.

## Hardware checks

On the M4 iPad Pro, the development library build completed 960 paced Dark Moon
refreshes in 16.0693 seconds. FastInterp, OpenGL ES, 1×, fixed 100% guest CPU,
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
