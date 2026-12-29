# Cara on Mac

Open Cara to choose a game. Choosing a game resumes its last automatic checkpoint when available. Hold Shift while opening the game to start fresh. Use **Open Game**, **File > Open** (Command-O), or pass an explicit game path to the local launcher.

**Cara > Settings** (Command-comma) offers:

- **FastInterp**, the default on builds without Dynarmic.
- **JIT (Dynarmic, experimental)**, the Apple Silicon developer build default.
- The compatibility interpreter.
- Keyboard and controller bindings for the game buttons, Circle Pad and C-stick. Select an action and choose **Change binding**. For a controller stick, move right and then down. Escape cancels capture. Save keeps the settings; Cancel leaves the file unchanged.

Saving control mappings queues a reload at the game’s next normal input update, so the current game uses the new controls. CPU engine changes apply when the next game is opened; saving Settings does not replace a running CPU. Accuracy fixes the guest CPU and speed limit at 100%. Performance allows an adaptive or fixed guest clock, a speed limit, and adaptive frame skip. Mac gameplay uses the same bounded refresh pacing as iOS. Guest GPU completion timing applies when you reopen the game, while clock and speed changes apply after you save Settings. CPU JIT is independent of shader JIT, which remains disabled in this Mac product.

Global settings live in `config/sdl2-config.ini` inside the app's game data directory. Editing CPU and input choices preserves the other sections. A packaged local app uses `~/Library/Application Support/Cara` unless packaged with an explicit data directory. In-game saves are separate from automatic checkpoints and manual save states. Compatible Apple v2 states can move between FastInterp and JIT. See [save state compatibility](save-states.md).

## Per-game settings

Choose **Settings** before opening a game to edit the defaults. During play, **Cara Settings — This Game** saves a separate copy of your graphics, controls, CPU, performance and [instant resume](mac-resume.md) choices for the current game. In **Display**, choose a layout before saving. Cara also remembers the current screen order, FPS bar visibility, and picture-in-picture size and position. Adjust those in the game window before saving the profile.

Games with a saved profile keep those choices when you edit the defaults. Select **Use Global Settings…** in that game's settings to remove the copy and return to the default layout and current global settings. Reopen the game to apply changes to the CPU engine, internal resolution or GPU timing.

Profiles use the game's numeric title ID in `config/games/<title-id>.ini`, so moving a game file does not lose its settings. Games without a usable title ID use global settings. Diagnostic replays ignore these profiles.

## Experimental M1 CPU JIT

The optional backend recovers the previously prepared and locally exercised Dynarmic ARM64 integration. Its pinned dependency and exact local compatibility changes are recorded in [the dependency manifest](evidence/m1-dynarmic-source-manifest.json). It does not enable the global CPU/shader JIT build flag or change the iPad build.

The earlier diagnostic build executed a real game and passed 49 actual adapter/factory/archive checks. Those historical receipts are distinct from validation of this Mac settings integration. The earlier game comparison also found different SVC tick visibility and workload behavior between engines. It is not a controlled speedup or universal compatibility proof. JIT remains experimental.

Build and package locally:

```sh
python3 tools/build_mac_sdl.py --atlas --cpu-jit --build-dir /absolute/path/mac-build
python3 tools/package_mac_app.py --build-dir /absolute/path/mac-build --output /absolute/path/Cara.app
```

Use `--no-cpu-jit` for a build without Dynarmic. Its JIT menu item is unavailable. The packaging helper verifies the build audit, signs the local app, and grants the JIT entitlement only to a CPU JIT build. This is a local developer app using the installed SDL and libpng libraries, not a notarized redistributable release.

## Release packages

GitHub's **Release packages** workflow builds the arm64 Mac app with the optional experimental CPU JIT included and an unsigned arm64 iOS GLES3 IPA. The Mac app starts with Dynarmic JIT on a fresh profile and uses arrow keys for the D-pad and Circle Pad defaults. Custom bindings remain intact.

The Mac ZIP contains a native launcher, private copies of its non-system libraries (including SDL3 when using sdl2-compat), and their licenses. Python, Homebrew and Xcode are build-time tools only. The package audit checks every linked library, verifies signatures and executable hashes, and actually runs the native launcher/core with an empty home directory and a system-only PATH. The supported macOS minimum is calculated from the packaged binaries rather than assumed from the launcher.

Publish a GitHub release from a tag containing this workflow to build and attach `Cara-macOS-arm64-JIT.zip`, `Cara-iOS-arm64-GLES3-unsigned.ipa`, audit reports and `SHA256SUMS.txt`. Both builds must pass before the upload job runs. A published prerelease follows the same flow. A manual run without `release_tag` produces Actions artifacts only; supplying an existing release tag builds that exact tag and updates only these generated assets. Tags predating the packaging tools must be replaced by a new release tag containing them. Existing Android and signed iOS assets are not renamed or deleted.

There are no Apple distribution credentials configured. The Mac app is ad-hoc signed and is not notarized. The unsigned IPA needs signing with the user's own credentials or sideloading service; it is not an App Store or immediately installable distribution-signed IPA. This pipeline does not contact a physical iPad.

## Save states and keyboard input

With a game open, use **File > Save State > Slot 1–10** and **File > Load State > Slot 1–10**. Command-Shift-S saves slot 1; Command-Shift-L loads slot 1. The window title confirms the slot; errors appear in a dialog without silently closing the game. States are separate from a game's normal save files and require the same compatible engine build, CPU backend, and system mode. Build updates can invalidate states; keep normal in-game saves.

Keyboard input releases on focus loss and reconciles held keys with SDL's current keyboard state after event polling. A key still physically held stays held across a scene; a missed release no longer leaves a direction latched. Script-owned diagnostic input is excluded.

## Record gameplay

With a game running, choose **File > Record MP4…** (Shift-Command-R) and
pick a destination. Choose **File > Stop Recording** or use the same shortcut
to finish. Closing the game also finishes the recording. Allow the movie to
finish saving before quitting.

The Mac OpenGL app records the game window's rendered image and SDL game
audio directly to H.264 and AAC. Both screens appear in their current layout.
Desktop windows, menus and microphone input are excluded. Recording keeps the
initial output dimensions and fits the game image inside them after a resize.
Readback can slow rendering. The recorder can drop movie frames when encoding
falls behind. It leaves guest timing and the frame skip setting alone.

## Screen layouts and FPS

Open **Layout** and choose **Stacked**, **Side by Side**, or **Picture in
Picture (16:9)**. In PiP, hold Option and drag the smaller screen to move it.
Choose a small, medium, or large inset, or reset its size and position.
Normal clicks control the touch screen wherever it appears. Stacked uses
your saved Display scaling setting. Side by Side and PiP fit their layouts
to the window.

Press **Tab** or choose **Layout > Swap Screens** to exchange the screens.
To use a controller, go to **Cara > Settings > Controls**, select **Swap
Screens**, click **Change binding**, press and release a spare button, and
save. Pick a button that isn't already assigned to the game.

For a widescreen movie, choose PiP before recording. The MP4 uses a 1920 ×
1080 canvas with both screens in their original proportions. Enlarge the window
before starting for more source pixels. **Layout > Show FPS** adds a dark bar to
the picture and the MP4. It shows game FPS, emulation speed, and the current
guest CPU clock as a percentage of the original clock. The CPU figure tells
you how fast Cara clocks the emulated processor. It does not measure Mac
CPU usage. Layout and FPS choices last for the current app session.

## Internal resolution

In **Cara > Settings > Display**, enable **2× Native Resolution** and reopen
the game. OpenGL renders 3D scenes at twice the width and height. This can
cost more GPU time. Leave it off for the default 1× resolution. Lossless
scaling independently controls how the finished picture fits the window.

## Recording on iPad and iPhone

During a game using OpenGL ES, open **Menu > Record MP4**. Choose **Stop
Recording** to finish. Look in **Files > On My iPad > Cara > Recordings**
or the equivalent folder on iPhone. Closing the game or leaving the app
also ends the recording.

The default MP4 is 1920 × 1080. The upper screen keeps its original shape
and the touch screen appears in the lower right. Rotating your device,
swapping screens or changing the play layout leaves the movie layout alone.
The recording includes game audio and excludes touch controls, system status,
menus and microphone audio.

Choose **Settings → General → Recording** before starting the next recording.

- **Record in 1080p PiP** is on by default. Turn it off to stack both screens
  at the source resolution (400 × 480 at 1×).
- **Limit PiP video to 30 fps** reduces capture work before reading back the
  two screens. It does not cap gameplay. Leave it off to capture every
  presented frame the recorder can handle.
- **PiP on the left** moves the inset to the lower left.
- **FPS bar in PiP recordings** shows game FPS, emulation speed and guest
  clock after the first performance sample. The on-screen bar is independent.

Recording can slow gameplay. The encoder can drop video frames if it falls
behind. A 1080p file scales the game image without changing the game's
internal resolution.

## Sync in-game saves with iPhone or iPad

In the native Mac SDL app library, click **Save Sync… → Choose Folder…**.
Select the same trusted folder you chose on iOS, one level above **Cara Saves**.
Use matching game versions and save paths. Finish syncing on one device and
wait for the folder provider to upload and download changes before playing on
another. A folder update alone does not confirm delivery.

Cara checks the folder before starting a game. While connected, it skips Mac
Instant Resume. Load progress through the game's own menu. After a guest save
commit and 120 quiet frames, Cara checkpoints local saves between core runs
and publishes in the background. A clean close also waits for the final
checkpoint. Large libraries can pause play during capture or delay launch and
exit. Games that omit the commit signal may only publish on close.

While the library is open and active, Cara checks small version files every
15 seconds. A quiet folder does not trigger another full save copy. Cara
retries incomplete downloads, refuses to roll back to an older visible
version and leaves conflicts for you to resolve. On iPhone and iPad, an
imported title save blocks automatic loading of an older Instant Resume
checkpoint for that title. Newer checkpoints, unrelated titles and the
option to manually load older states are preserved. Separate extdata
changes cannot always be attributed to a particular game.

Incoming changes apply only while stopped. Use **Save Sync… → Sync Now** to
check again. Cancel a conflict to preserve both versions. Selecting a version
chooses the whole save set for all games, including deletions. Local replacements
are backed up under **SaveBackups** in the Cara data directory. Choose
**Disconnect** for offline play. Disconnection keeps both local and folder data.
Automatic checkpoints from before connection may still exist after disconnect.

This uses the iOS in-game save and extdata channel only. It excludes save states,
ROMs, controls and cheats. The separate Metal test host and diagnostic runs do
not participate. This is folder replication with no remote lock. Never play the
same save on two devices concurrently. Keep independent backups.

The ROM-free macOS test uses temporary roots and a local folder. It exercises
bookmarks, idle updates, unchanged checks, incomplete downloads, older folder
views, capture order, conflicts, resume eligibility and disconnect without
requiring iCloud. It does not prove that a provider will deliver files
within 15 seconds.

```sh
clang++ -std=c++20 -fobjc-arc -Iemulator/src -framework AppKit tests/mac_save_sync.mm \
  emulator/src/cara/native_mac/mac_save_sync.mm emulator/src/ios/save_sync.mm \
  -o "$TMPDIR/cara-mac-save-test" && "$TMPDIR/cara-mac-save-test"
```

A separate development harness also round-tripped a synthetic save from Mac
to a physical M4 iPad Pro and back to a fresh Mac process. The iPad changed
the save and the restored file matched its SHA-256 digest. The harness copied
the shared folder manually and injected temporary roots. It did not exercise
the shipping game UI, real game saves or iCloud delivery.
