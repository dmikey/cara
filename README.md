# Cara

<img src="docs/artwork/cara-citrus-readme.png" alt="Cara app icon" width="104" align="right">

**Play your Nintendo 3DS games on iPhone, iPad, Mac, Android and Linux.**

Cara is a free, open-source emulator. Bring your own games, arrange both screens
the way you like and pick up where you left off. No ads, subscriptions or account required.

[Download on the App Store](https://apps.apple.com/app/cara-emulator/id6838367217) ·
[Other downloads](https://dmikey.github.io/cara/#get-cara) ·
[GitHub releases](https://github.com/dmikey/cara/releases) ·
[Changelog](CHANGELOG.md) ·
[Google Drive saves](#google-drive-saves) ·
[Documentation](#documentation) ·
[Report an issue](https://github.com/dmikey/cara/issues)

## FastInterp2 for Apple silicon

**More time for every frame.** FastInterp2 is Cara’s second-generation 3DS
CPU core for Apple silicon. It’s built for smooth play on iPhone and iPad
without JIT or special setup.

The original FastInterp decoded game instructions once and reused them.
FastInterp2 can also run common pairs of instructions in one pass. Your game
keeps its original timing, and your device has more time to draw both screens.

## What’s new in Cara 0.1.2 for iPhone and iPad

- **Pick up where you left off.** See your last save in Continue Playing, resume a game or rewind a tricky jump.
- **Make both screens fit.** Drag and resize each screen. Keep separate layouts for touch, a controller and an external display.
- **Record in 1080p.** Keep playing in portrait while Cara records a widescreen video with both screens and game audio.
- **Find your next game.** Browse by playtime or collection and check how a game ran on a tested device.
- **Play at your pace.** Fast-forward through familiar scenes, choose a performance profile or let Cara tune supported games.
- **Scan an amiibo.** On a compatible iPhone, see the figure’s name and series or use it in games that support read-only scanning.
- **Get help in a game.** Open **Menu → Report a problem**, review what you’re sharing and return to play.

This update also restores missing 3D scenes in *LBX*, shortens startup pauses in
*Luigi’s Mansion: Dark Moon* and fixes graphics errors in *Hyrule Warriors Legends*
and *Metal Gear Solid 3D*. [See all changes](CHANGELOG.md)

<details>
<summary><strong>Explore features and settings by platform</strong></summary>

Menu paths below are for iPhone and iPad unless noted.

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

- **See what works before you play.** Cara includes offline test results for 138 game editions. In Game details, **Playable** means we
  tested early gameplay. **Starts** means we checked the opening only. The
  label names the device we tested. **Not tested yet** means we don’t have
  results for your version.
  [How we test games](docs/m4-gameplay-checks.md)
- **Organize your library.** Track playtime, mark favorites, and choose covers and
  backgrounds. Browse by genre, create a collection or try **Most played**,
  **Played this week**, **Never played** and **Ready to resume**.
- **Check a game file.** Open **Game details → Check File** to spot incomplete,
  encrypted or unsupported files. Use **Add Games** to install compatible
  game updates and downloadable content (DLC).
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
| **Library & storage → Clear Shader Cache** | Remove cached shaders without affecting games, artwork or saves. |
| **Controls → Performance bar** | Show game FPS, emulation speed and guest CPU clock. |
| **Advanced → Audio stretching** | Smooth out audio when emulation speed varies. |

### amiibo and multiplayer

- **Scan an amiibo on a compatible iPhone.**
  Choose **Settings → General → Scan amiibo** with no game open to see a
  figure’s name and series. Cara recognizes bundled models offline and looks
  up new models and artwork by public model number through [AmiiboAPI](https://amiiboapi.org/).
  The unique tag serial stays on your device.
- **Use a figure during play.** Activate the game’s reader, then choose
  **Menu → Scan amiibo**. Choose **Remove amiibo** to lift it. This is
  [read-only identification](docs/apple-handheld-validation.md). Games that
  require authentication or writing to the figure are unsupported.
- **On Android**, supported games open a file picker when they request an amiibo. Choose a compatible `.bin` file from Cara’s amiibo folder.
- **Local multiplayer.** Create a private room and share the password with
  friends. Each player needs a compatible copy of the game.

### Record a clip or report a problem

- **Record a clip.** Choose **Menu → Record MP4**, then **Stop Recording**.
  Share the video or find it in **Files → Cara → Recordings**. Touch controls
  stay out of the video. iPhone defaults to 30 fps to leave more room for the game.
- **Report a problem.** Cara fills in the game title. You can include both
  screens and up to 30 seconds of performance data. Review everything before
  tapping **Send report**, or choose **Back to game** without sending.
  You can also use the [private report form](https://carareports.therad.ninja/).

</details>

## Platforms

| Platform | What to expect |
| --- | --- |
| **iPhone and iPad** | Touch controls and OpenGL ES. No JIT required. iPhone support starts with iPhone 13 and iPhone SE (3rd generation). |
| **Mac** | Native app for Apple silicon, starting with the M1. Uses OpenGL with FastInterp and optional Dynarmic JIT in JIT-enabled builds. |
| **Android** | ARM64 builds with OpenGL ES and Dynarmic JIT. Our handheld tuning includes the Unisoc T820-based RG Slide. |
| **Linux** | x86-64 build with FastInterp and desktop OpenGL. |

Game compatibility, performance, and available features vary by platform.

## Google Drive saves

Move your **in-game progress** between iPhone, iPad and Android. Sync is manual.
Use a Cara build with **Google Drive saves** on both devices. Games and
[save states](#portable-save-states-v2) stay separate.

1. **Install Google Drive** from the [App Store](https://apps.apple.com/app/google-drive/id507874739)
   or [Google Play](https://play.google.com/store/apps/details?id=com.google.android.apps.docs).
   Open Drive and sign in with the same account on both devices.
2. **On iPhone or iPad**, open **Files → Browse → … → Edit**, turn on
   **Google Drive** and tap **Done**. [Apple’s Files guide](https://support.apple.com/en-us/102238)
   shows where to find it. If Cara already uses an iCloud folder, disconnect
   folder sync in Cara before switching.
3. **Start on the device with your latest progress.** Save from the game’s own
   menu, then close the game. Open **Google Drive saves** using the table below.
   Create **Cara Saves.zip** in Google Drive **once** and wait for it to upload.
4. **On the other device**, open the same ZIP in Cara. Review the changes,
   sync, then start the game normally and load your in-game save.

| Device | Where to go in Cara | First device only | Use the same ZIP again |
| --- | --- | --- | --- |
| iPhone or iPad | Settings → Library & storage → Google Drive saves | Create save file | Sync existing save file |
| Android | Library → ⋮ → Google Drive saves | Create new save ZIP | Open existing save ZIP, then Sync now when available |

**When switching devices**, save and close the game, sync on the device you
just used, wait for Drive to finish, then sync on the next device before playing.
If progress differs, choose the device copy or the ZIP copy you want to keep.
That choice applies to **all conflicting files**. Cancel if you’re unsure.
Keep the ZIP private. [Save and recovery details](docs/save-states.md#moving-in-game-saves-with-google-drive)

## Portable save states v2

A save state captures the exact moment you paused. Compatible builds on
Apple silicon Macs, iPhone, iPad and 64-bit ARM Android devices can share
these snapshots. Copy the `.carastate` file separately and keep the original
until you’ve checked your progress. Both devices need v2 support,
the same game revision, matching game data and the same 3DS system mode.

To upgrade a supported older state, load it with the original CPU backend,
check your progress and save to a new slot. Cara checks replacement files
before committing them and keeps a local recovery copy. Keep your regular
in-game saves too.

[Upgrade or recover a save state](docs/save-states.md#portable-v2-on-apple-silicon-and-android-arm64)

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
[How FastInterp works](docs/fastinterp.md) ·
[Metal renderer notes](docs/native-metal-build.md) ·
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
