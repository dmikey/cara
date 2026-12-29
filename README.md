# Cara

<img src="docs/artwork/cara-citrus-readme.png" alt="Cara app icon" width="104" align="right">

**Fast, accurate, portable Nintendo 3DS emulation.**

Cara is an open-source emulator core and app built on Citra MMJ’s mobile
foundation. We tune Cara for Apple hardware first and develop it for macOS,
iPhone, iPad, Android, and Linux. FastInterp lets iPhone and iPad run games
without JIT, while Cara’s graphics work focuses on smooth play and accurate
game behavior.

[Download Cara 0.1.1 for iPhone and iPad on the App Store](https://apps.apple.com/us/app/cara-emulator/id6838367217) ·
[Other downloads](https://dmikey.github.io/cara/#get-cara) ·
[GitHub releases](https://github.com/dmikey/cara/releases) ·
[Changelog](CHANGELOG.md) ·
[Documentation](#documentation) ·
[Report an issue](https://github.com/dmikey/cara/issues)

## Features

- **Save and resume.** Rewind a mistake or pick up where you left off.
- **Report a problem.** In Game details on iPhone or iPad, choose **Report a problem**.
  During play, use **Menu → Report a problem** to include both screens and the last
  30 seconds of performance data. Cara fills in the game title. Review what you want to share,
  then tap **Send report** to return to your game. **Back to game** closes the form without sending.
  You can also use the [private report form](https://carareports.therad.ninja/).
- **Per-game settings.** Customize controls, graphics and screen layouts.
- **Speed and battery.** Fast-forward through familiar scenes or turn on Battery Saver.
- **Game library.** Browse favorites, track playtime and choose cover art.
- **MP4 recording.** Capture both screens and game audio without touch controls.
- **amiibo.** Scan figures on compatible iPhones or load tag files on Android.
- **Local multiplayer.** Play supported wireless games with friends.

Features vary by device and build. Some are still in development.

<details>
<summary><strong>Explore features and settings by platform</strong></summary>

**Using the iPhone or iPad App Store release?** In 0.1.1, choose **Menu → Record MP4**
to capture both screens and game audio without the touch controls. Choose **Stop Recording** to save your clip in **Files → Cara → Recordings**.

The guide below covers the latest development builds. Some options are still
coming to the App Store. Menu paths are for iPhone and iPad unless noted.

### Pick up where you left off

- **Instant Resume** saves your place when you stop or switch games. Turn it on
  in **Settings → General**. After an unexpected exit, reopen the game to try
  the last usable checkpoint. On Mac, hold Shift while opening to skip resume once.
- **Rewind** lets you retry a tricky jump. Choose **General → Rewind memory**
  (128, 256 or 512 MB), then select **Rewind** in the game menu. Capturing a
  rewind point can briefly pause play. Rewind is unavailable in multiplayer.
- **Save History** shows local recovery points alongside your numbered slots.
  Use the pictures and dates to find a moment, then restore it without replacing
  a manual slot. Keep regular in-game saves for long-term progress.
- **Save Sync** lets Mac, iPhone and iPad share compatible saves through a
  [shared folder](docs/mac-settings.md) such as iCloud Drive. Let it finish
  syncing before switching devices. See [portable save states](#portable-save-states-v2).

### Set up each game

- **See what works before you play.** In Game details, **Playable** means we
  tested early gameplay. **Starts** means we checked the opening only. The
  label names the device we tested. **Not tested yet** means we don’t have
  results for your version.
  [How we test games](docs/m4-gameplay-checks.md)
- **Find your next game.** Browse Played this week, Custom settings and Unfiled. Continue Playing keeps the latest save picture in front of your chosen background.

- **Library.** Search, favorite games and choose cover art. On iPhone and iPad,
  browse **Continue Playing**, track playtime and organize games by genre or
  collection. Open **Game details** to change the banner or use **Check File**
  to diagnose launch problems. Compatibility notes identify the device and scene tested.
- **Per-game settings.** Open **Game settings** during play or **This Game**
  in [Mac settings](docs/mac-settings.md#per-game-settings) to customize one
  title without changing your defaults.
- **Controls.** Remap buttons, import touch skins and hide touch controls when
  a gamepad connects. On Apple devices, enable **Right stick as stylus**,
  click the stick to tap or hold it down to drag.
- **Screen layouts.** In **Display → Edit screen layout**, drag and resize
  both screens. Save separate layouts for touch, controller and external displays.
  Mac also offers stacked, side-by-side and 16:9 picture-in-picture layouts
  with a movable inset and a **Swap Screens** shortcut.
- **Game files.** Apple builds open compatible single-game ZIP and 7z archives
  and Azahar’s `.z3ds` and `.zcci` images. [Supported archives](docs/native-mac-dev.md#zip-cartridge-images)

### Settings worth trying on iPhone and iPad

| Where to look | What you can do |
| --- | --- |
| **Appearance → In-game status** | Show or hide the status light, clock, battery icon and battery percentage separately on iPhone and iPad. |
| **General → Fast Forward button** | Show a shortcut beside the clock. Choose 1.25×, 1.5×, 2× or Unlimited under **Fast Forward speed**. Actual speed depends on the game and device. |
| **General → Two-finger swipe up / down** | Assign each direction to open the menu, toggle Fast Forward or rewind. Fast Forward needs a speed limit enabled. |
| **General → Button feedback** | Choose light, medium or strong taps on devices with haptics. |
| **General → Recording button** | Tap once to capture both screens and game audio, then again to save and share. Choose **Record next game from first frame** before launch to capture the opening. Mac has **File → Record MP4**. |
| **General → Record in 1080p PiP** | Record widescreen video with the touch screen in either lower corner, regardless of your play layout. Include an optional FPS bar or switch back to stacked screens. |
| **General → Performance profile** | Pick Balanced, Battery Saver or Maximum Performance before launching a game. |
| **Advanced → Play mode and Emulation** | Accuracy keeps the guest clock and speed at 100%. Performance lets you adjust the clock, speed limit and **Adaptive Frame Skip**, which combines display updates while keeping game rendering intact. |
| **Display** | Choose 1× to 4× 3D resolution, approximate original LCD colors, smooth edges or side-by-side 3D for games that supply a second view. |
| **Display → Automatic game tuning** | Let Cara decide when to prepare familiar effects between frames, or turn it off to set [Predictive Shader Compilation](docs/apple-predictive-shaders.md) yourself. |
| **Display → Native (Fit) or Lossless** | Fit each screen to its layout or scale the final image at 2× or 4×. This setting is independent of 3D resolution. |
| **Library & storage → Import texture pack** | Load an extracted PNG texture pack for a game. On Mac, open the game’s texture folder. |
| **Controls → Performance bar** | Show game FPS, emulation speed and guest CPU clock. |
| **Advanced → Audio stretching** | Smooth out audio when emulation speed varies. |

### amiibo and multiplayer

- **Scan an amiibo on iPhone.** In an NFC-enabled build on a compatible iPhone,
  choose **Settings → General → Scan amiibo** with no game open to see a
  figure’s name and series. Cara recognizes bundled models offline and looks
  up new models and artwork by public model number through [AmiiboAPI](https://amiiboapi.org/).
  The unique tag serial stays on your device.
- **Use a figure during play.** Activate the game’s reader, then choose
  **Menu → Scan amiibo**. Choose **Remove amiibo** to lift it. This is
  [read-only identification](docs/apple-handheld-validation.md). Games that
  require authentication or writing to the figure are unsupported.
- **On Android**, supported games open a file picker when they request an amiibo. Choose a compatible `.bin` file from Cara’s amiibo folder.
- **Play together.** Use password-protected private rooms for supported local
  wireless games. On supported Apple development builds, use a code to
  [pair nearby devices](docs/apple-nearby-play.md).
  A full nearby match on physical devices is still unverified.
  [Download Play](docs/download-play-progress.md) is a private experiment. Single-copy Mario Kart 7 is not supported.

</details>

## Platforms

| Platform | What to expect |
| --- | --- |
| **iPhone and iPad** | Touch-first app with FastInterp and OpenGL ES. iPhone support starts with iPhone 13 and iPhone SE (3rd generation). |
| **Mac** | Native app for Apple Silicon, starting with the M1. Uses OpenGL with FastInterp and optional Dynarmic JIT in JIT-enabled builds. |
| **Android** | Experimental ARM64 builds with OpenGL ES and Dynarmic JIT. Our handheld tuning includes the Unisoc T820-based RG Slide. |
| **Linux** | x86-64 developer build with FastInterp and desktop OpenGL. |

Game compatibility, performance, and available features vary by platform.
Native Metal is in development for Apple devices through separate experimental
builds. Reusing Cara’s core in Delta is a development goal.

## Portable save states v2

Save on an Apple silicon Mac with JIT and pick up on an iPhone or iPad with
FastInterp, or go the other way. Both devices need a build with v2 support,
the same game revision, matching game data and the same 3DS system mode.
The file extension stays `.carastate`.

To upgrade a supported older state, load it with the original CPU backend,
check your progress and save to a new slot. Cara checks replacement files
before committing them and keeps a local recovery copy. Keep your regular
in-game saves too.

[Upgrade or recover a save state](docs/save-states.md#portable-v2-on-apple-silicon)

## Launch Cara from Daijishō on Android

1. Open Cara and use **Add Folder to Library** to give it access to your
   game folder. Switch back to Daijishō with Cara still open in the background.
2. In Daijishō, go to **Settings → Library → Add a player** and name it
   **3ds - Cara**. Set **Player am start arguments** to:

   ```text
   -n org.cara.emu/org.cara.emu.ui.EmulationActivity
   -a android.intent.action.VIEW
   -d {file.uri}
   -e GamePath {file.uri}
   --grant-read-uri-permission
   ```

3. Set **Player accepted filename regex** to
   `(?i)^.*\.(3ds|cci|cxi|3dsx)$`. Leave **Kill package processes before am
   start** off and save.
4. Edit the **Nintendo 3DS** platform, select **3ds - Cara** as its
   **Default Player**, then add and sync your game folder if needed.

For a debug APK, change only the package before the slash to
`org.cara.emu.debug`. For **Cara Mali Preview**, use `org.cara.emu.malipreview`.
If a game file cannot be read, reopen Cara and check that the same game
opens from its library before trying Daijishō again.

[Daijishō player setup](https://github.com/TapiocaFox/Daijishou/wiki/How-to-Use-Daijish%C5%8D#players)

## Documentation

[Build Cara](docs/build.md) ·
[Save states](docs/save-states.md) ·
[Mac settings](docs/mac-settings.md) ·
[3DS system activity](docs/3ds-system-activity.md) ·
[Build status](https://github.com/dmikey/cara/actions/workflows/build.yml)

[Architecture](docs/technology.md) ·
[FastInterp](docs/fastinterp.md) ·
[Metal development](docs/native-metal-build.md) ·
[Android tuning](docs/rg-slide-rendering.md) ·
[Performance and testing](docs/validation.md)

When reporting a problem, include your device, OS version, Cara build,
game title and region, and the steps to reproduce it.

## Credits and license

Cara builds on [Citra](https://github.com/citra-emu),
[weihuoya’s Citra MMJ](https://github.com/weihuoya/citra), and
[Azahar](https://github.com/azahar-emu/azahar), including
[warmenhoven’s FastInterp](https://github.com/azahar-emu/azahar/pull/2376).
Save-state support builds on work by Hamish Milne and other Citra contributors.
See the [research credits](docs/research-references.md) for additional references.

Contributor: Derek Anderson.

Cara’s app icon was inspired by Human Trash from the RetroHandhelds.gg Discord.

Cara is licensed under **GPL-2.0-or-later**. Upstream copyright notices and
third-party licenses are preserved.
[License](LICENSE) · [Notices](NOTICE) · [Source provenance](emulator/VENDORED_SOURCE.json)

Cara is an independent preservation project. Use game dumps from your own cartridges.
