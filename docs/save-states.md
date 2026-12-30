# Save states

While a game is running, open **Menu → Save state** or **Menu → Load state** and choose one of ten slots. Saving replaces that slot. Loading discards progress since the checkpoint. In-game saves remain separate and should still be used.

## Recovery after an unexpected exit

Cara keeps two automatic resume generations per game. If the app closes unexpectedly, opening that game can resume from the latest valid checkpoint. A checkpoint is quarantined while it loads, so a crash during loading will not retry the same file on the next launch.

If two automatic-resume attempts end unexpectedly before either session has played for a minute, Cara pauses automatic resume for that game. It starts the game normally and keeps the interrupted checkpoints for manual recovery. On iPhone and iPad, open **Game details → Save states** to choose one. After a clean exit or a minute of healthy play, automatic resume becomes available again. This protection does not remove in-game saves or manual state slots.

Interrupted checkpoint files are retained in the game's private Resume folder as `latest.recovery-1`, `latest.recovery-2`, `previous.recovery-1` and `previous.recovery-2`. They are not automatic resume candidates. Keep a copy before manual repair or changing builds.

States are compressed `.carastate` files in Cara's user-data `states` directory. Slots are separated by game title; homebrew without a title ID uses its executable hash. State files contain game memory and must not be committed to this repository.

A state restores the emulated ARM CPUs, timing events, RAM/VRAM, kernel objects, service state, PICA registers and shader programs, and HLE DSP state. Decoded interpreter blocks and host GPU caches are rebuilt. Operations run on the emulation thread between guest slices. They do not allocate executable memory or enable JIT.

## Portable v2 on Apple silicon and Android arm64

**Availability.** Both devices need a build with v2 support. App Store 0.1.1 predates this feature. The file extension remains `.carastate` for both versions.

1. Make a regular in-game save. Copy the state and back up the game's save data before changing builds.
2. For a supported v1 state, load it with the original CPU backend in a v2-capable build, then save to a new slot. Skip this step if the state is already v2.
3. Transfer a copy of the new state. Keep the original on the first device until you have loaded the copy and verified your progress.
4. Open the same game revision with matching game data and system mode on the other device, disconnect multiplayer and load the state. If it is unavailable, keep the original and check both builds before trying again.

A counter program transferred between M1 JIT and physical M4 FastInterp in both directions. The same test also passed between iPhone 17e FastInterp and RG Slide Android JIT. Android support is experimental. These tests use a software display and a disposable program. Individual commercial games may still have compatibility issues.

### Compatibility and recovery

Use the same game executable, game revision, system mode and matching game data. Disconnect multiplayer first. On supported little-endian Apple and Android arm64 builds, FastInterp and native JIT write CARAST02. The destination chooses its own CPU. The original engine fingerprint is diagnostic. iOS still runs FastInterp. Other targets retain the v1 policy.

Loading alone never rewrites the file. For v1, the backend must match. Cara accepts the current fingerprint and its exact pre-v2 equivalent for the same toolchain and core. Android arm64 also recognizes the previous Android wrapper with the same engine and build settings. The two historical Apple writer/backend exceptions in state_format.h remain Apple-only. Upgrade v1 on the original platform before transferring. For unsupported files, keep the original and its matching app build. Never change the header to force a load.

Before a v2 replacement Cara rereads the staged file. The original v1 slot is retained as a .v1-backup sibling. Subsequent v2 replacements keep one .previous sibling, after checking the previous file's identity and checksum. A preservation failure stops replacement. To recover, copy the sibling to a fresh slot with the correct game ID and .carastate extension while Cara is closed. These siblings are local files outside the normal slot list. Keep a separate backup of the user directory, including regular game saves. A device loss, app deletion or filesystem failure can take local copies with it.

The 256-byte v2 header contains the schema vector at offset 184. The digest covers the header with the digest field zeroed and the compressed payload. The payload remains one Boost graph with shared identity across CPU, services, memory and kernel. Review every serializer change, bump affected schema revisions and add tested readers before accepting a changed layout. Unknown revisions fail closed. Only load trusted local files. A checksum detects corruption but does not establish the author.

The file envelope checks format, exact size, Zstandard frame size, SHA-256 checksum and compatibility before applying an archive. The current session is captured for rollback if deserialization fails. Writes use a temporary file and atomic replacement. Loading does not rewind files already written by a game's own save commands.

## Release requirement

The release workflow runs the Apple arm64 save-state check before Mac packaging and before TestFlight or release publication. A failure blocks those paths. Reproduce it on an Apple silicon Mac after the native JIT build with:

```sh
cmake --build work/build-mac-release --target cara-portable-state-test -j2
python3 tests/portable_state_gate.py work/build-mac-release/bin/cara-portable-state-test
```

The test starts fresh processes for JIT and FastInterp, compares 85 guest values before resuming, checks that the counter advances, exercises v1 envelopes, verifies backup bytes and tests rejection and rollback. Its v1 envelopes use the current graph. Before changing that graph, retain a private historical fixture, verify it with both physical devices, and provide an upgrade reader or reject the change. CI does not establish game compatibility or replace that device test.

## Validation

On an Apple silicon Mac, exercise the Apple and simulated Android header policies with synthetic data. These tests cover backend pairs, schema changes and v1 identity checks. They do not deserialize a guest or run Android code on a device.

```sh
for policy in TEST_APPLE_POLICY TEST_ANDROID_POLICY; do
    clang++ -std=c++20 -D"$policy" -Iemulator/src tests/mobile_state_header_test.cpp -o "$TMPDIR/$policy" && "$TMPDIR/$policy" || exit 1
done
```

### Physical mobile counter test

In Old 3DS mode the iPhone 17e → RG Slide → iPhone 17e counter advanced from 31 to 62 to 93. In New 3DS mode the reverse trip, RG Slide → iPhone 17e → RG Slide, advanced from 31 to 61 to 91. All four transfers preserved the input bytes and restored all 85 recorded values before execution resumed.

On the Slide, a previous Android JIT writer built from revision `351389a3` produced a v1 counter state. The new JIT reader restored all 85 values, advanced the counter, saved v2 and kept a byte-identical `.v1-backup`. FastInterp rejected that JIT v1 file. The Android JIT regression suite also passed 12 repeated loads, numbered slots, corrupt-file rejection and rollback after late deserialization failure.

Configure an Android arm64 test build with `-DCARA_ANDROID_STATE_TEST=ON -DCARA_ANDROID_CPU_JIT=ON`. Leave the first option off for normal Gradle builds. In each of the iOS and Android CMake build directories, run `cmake --build . --target cara-mobile-state-test`. It uses the production core and a software LCD. It is excluded from normal builds. Sign the test app with its own development bundle identifier. Never use a production app container.

1. Start the iOS test app with `CARA_STATE_RUN=first`. Each launch requires a fresh alphanumeric name. Collect `Documents/first` after `result.txt` reads `PASS`.
2. On Android, create a private disposable test directory. Copy the Android test executable, the iOS bundle’s `counter.elf`, and the first output file as `middle/input.carastate` there. Run `CARA_TEST_TRANSFER=1 CARA_TEST_JIT=1 ./cara-mobile-state-test ./counter.elf ./middle`. Require a zero exit status and collect `middle`.
3. Copy the middle output to `Documents/last/input.carastate` inside the iOS test app. Terminate the previous test process and launch with `CARA_STATE_RUN=last`. Collect `Documents/last` after `PASS`.
4. Run `python3 tests/mobile_state_roundtrip.py first middle last`. It verifies both input copies, v2 headers, checksums, game identity, backend changes, all 85 restored guest values and resumed counter progress.

Repeat from Android with `--from-android` and fresh run directories. To exercise New 3DS, set `CARA_TEST_NEW_3DS=1` on every launch and pass `--new-3ds` to the checker. To use Android FastInterp, omit `CARA_TEST_JIT` and pass `--android-fastinterp`. Keep all test outputs outside the checkout.

### Core regression tests

`cara-save-state-self-test` uses an original ARM ELF generated by `tools/make_test_elf.py`. It checks CPU/RAM/timing restoration, VRAM and vertex-program restoration, deterministic continuation, repeated loads, incompatible/corrupt input rejection, and rollback after a late archive failure. It requires no commercial ROM or firmware.

`cara-save-archive-relocation-self-test` checks actual SaveData, SDMC, SDMC write-only,
SystemSaveData, extdata and shared-extdata archive/factory serializers, plus an open
`IOFile`. Run it through `python3 tests/save_archive_relocation_test.py EXE OUTPUT_DIR`
or CTest's `cara-save-archive-relocation` test. The runner creates authored files in
private directories, saves under root A and restores in a fresh process under B.
It tests both A still existing and A being absent, verifies all writes go to B,
and checks that A's original files and external-root sentinels remain unchanged.

Archive and factory host paths now use the same `%CARA_USER_DIR%` serialization
wrapper as open files. Previously, a restored open file could rebase to B while
its archive retained A: reopening a file could write the old tree or fail if it
was gone. This is reproduced with the ROM-free fixture. It does not establish
the cause of any particular game's missing save. Paths outside the current user
root retain the existing wrapper's behavior; old state archives are not searched
or rewritten to guess a replacement root. `SetUserPath` behavior is unchanged.

Serialization is restored from Citra MMJ revision `11b01c0a28e4441dc8902ea2ea88d9bcaf1efbc4`, immediately before MMJ removed it in `e85a43cf92e446b4ac4af99a22b53655ea12b92e`, and adapted for Cara's four-core scheduler, FastInterp, native file I/O and GLES renderer. Original Citra copyright and GPL notices are retained.

## Moving in-game saves with Google Drive

Save inside the game and close it. In Cara, open **Google Drive saves** in
Settings → Library & storage on iPhone or iPad, or in the Android library menu. Create
**Cara Saves.zip** once and choose Google Drive in the system file picker.
On iOS, enable Drive in Files first and disconnect Cara’s folder sync.

After playing, sync that same ZIP. Wait until Drive finishes uploading.
On the other device, sync before opening the game. Check which copy you
want to keep if both changed. Avoid playing on both devices at once.
A file unique to one side is copied to the other. Deleting it on one side
doesn't remove it from both. Start the game normally to see the imported save.

This is manual file sync. Cara verifies local document writes. Only the
Drive app can confirm delivery to another device. The ZIP is unencrypted.
Keep it private. It includes game saves and extra data, excluding ROMs,
emulator save states and settings. It preserves paths, so the two games
must use matching save locations. Keep backups before switching devices.

### Testing

On Apple silicon, run `bash tests/run_mobile_save_exchange.sh` with
`JSON_JAR` set to the local org.json jar and `JAVA_HOME` set to a JDK 17
folder. This exercises both document readers and writers with disposable
saves. Android header policy is simulated on the host. Before release,
check a real Drive upload and download both ways, reload inside the game,
and test older states with backups on actual devices.
