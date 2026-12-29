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

- **Record gameplay on iPhone and iPad.** New in 0.1.1, **Menu → Record MP4**
  captures both screens and game audio without the touch controls. Tap
  **Stop Recording**, then open **Cara → Recordings** in Files to share your clip.
- **Browse your library.** Search games, mark favorites and pick your own
  cover art. **Check File** explains common launch problems. Where available,
  compatibility notes show which device and part of the game we tested.
- **Pick up where you left off.** Instant Resume keeps automatic recovery
  points separate from your numbered saves. Look for the picture and date
  to find a moment you remember. Keep using in-game saves for long-term progress.
- **Play your way.** Save settings for individual games. On iPhone and iPad,
  hide touch controls when a gamepad connects. On Mac, iPhone and iPad,
  turn on **Right stick as stylus** and press the stick to tap or hold to drag.
- **Choose a sharper picture.** Try 2×, 3× or 4× 3D resolution, custom PNG
  textures or smoother edges. Return to 1× if a demanding scene slows down.
- **Prepare familiar scenes.** Cara can use time between frames to prepare
  effects from previous sessions. [Shader settings and tested profiles](docs/apple-predictive-shaders.md)
  explain where this runs automatically.
- **Play straight from supported archives.** The Apple apps open compatible
  single-game ZIP and 7z archives and Azahar’s `.z3ds` and `.zcci` cartridge
  images. See the [compressed cartridge guide](docs/native-mac-dev.md#zip-cartridge-images).
- **Choose how each game plays.** Accuracy uses the original 3DS CPU clock and
  normal game speed. Performance can adjust the emulated CPU clock and combine
  screen updates when the host falls behind, while the game’s rendering still runs.
- **Play together.** Use password-protected private rooms with supported in-game
  local wireless multiplayer. Online Rooms is available in development builds.

- **Organize your handheld library.** On iPhone and iPad, find a recent
  game by its gameplay picture, check playtime and group games into collections.
  Open **Game details** to choose a genre, cover and banner.
- **Arrange both screens.** In **Display → Edit screen layout**, drag and resize
  each screen. Keep separate arrangements for touch, controller and external displays.
- **Go back a few seconds.** Enable **General → Rewind memory**. Use the game
  menu or assign a two-finger swipe. Larger histories use more memory.
- **Share a highlight.** Enable **General → Recording button**. Tap once to
  record and again to save the MP4 and open the share sheet.

These Apple features describe the development builds. Store versions can differ.
On iPhone and iPad you can also sync compatible saves through iCloud Drive.

### Apple development builds

- **Recognize an amiibo.** On an NFC-capable iPhone, open **Settings → General → Scan amiibo** with no game running. Cara shows the name and series offline for bundled figures. It checks [AmiiboAPI](https://amiiboapi.org/) for new models and caches artwork by public model number. The tag’s unique serial number stays on your device. Scanning is read-only.
- **Share saves between devices.** Choose the same [Save Sync folder](docs/mac-settings.md) on your Mac and mobile device. Let the folder finish syncing before switching devices.
- **Play nearby.** In builds with sharing enabled, [pair two Apple devices](docs/apple-nearby-play.md) with a code for local multiplayer. Physical match testing is pending. [Download Play](docs/download-play-progress.md) cannot launch a guest game yet.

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
