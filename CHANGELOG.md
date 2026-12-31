# Cara changelog

## Latest changes

- Cara’s no-JIT CPU interpreter is now called CaraInterp. Existing settings still work.

### Apple devices

- Record both screens in a 1080p widescreen MP4 on iPhone and iPad. Choose which side shows the smaller screen and whether to include the FPS bar. Your play layout stays the same. On iPhone, recordings default to 30 fps to leave more time for gameplay. You can turn off the limit in General.

- Choose which parts of the in-game display to keep in Settings → Appearance. The status light, clock, battery icon and battery percentage each have their own switch.
- Added more iPad gameplay results to game details.
- Added release checks to keep experimental Download Play and public sharing out of the App Store build.
- See whether a game starts or is playable on the device we tested. The game card keeps the technical measurements out of the way.
- Save states appear when there are entries to show. Cara still verifies each state before loading.
- Report a problem from Cara on iPhone, iPad and Mac. During play on iPhone and iPad, preview both screens and the last 30 seconds of performance data. Report a problem is first in the game menu. Cara fills in the game title and resumes play after delivery.

- On iPhone and iPad, see how far we got in a game right under its title. Tap for test results. Local cartridges and supported CIA games can match a report before you play.
- Kept local multiplayer and removed Online Rooms from the iPhone and iPad menus.

- Fixed the missing 3D scene in LBX on iPad while keeping vertex processing on the GPU.

- Compare gameplay with cold and warm shader caches in the library. Reports retain the slowest refresh from the full replay, including the lead-in.
- Unsupported amiibo save operations now report an error to the game. Scanning remains read-only.

- Added offline test reports for 138 game IDs. New Mac benchmark runs can record refresh timing and peak memory.
- Added three smart collections and kept Continue Playing thumbnails visible over per-game backgrounds.
- Save Sync checks for new versions while the library is open. Older automatic checkpoints are skipped for titles with newly imported saves.
- Added a Download Play discovery check and an offline RetroAchievements lookup for developers. Guest launch and achievement unlocks are unavailable.

- About now opens in front of the Mac library.
- On iPhone and iPad, Continue Playing can show your latest compatible save picture.
  Browse by playtime, genre, custom collection or games ready to resume.
- Restore older saves from Save History. Optional in-memory Rewind steps back
  through recent snapshots. Saving these snapshots may briefly interrupt gameplay.
- Move and resize each screen for touch, controller and external display layouts.
  Navigate Cara menus with a gamepad. Choose two-finger shortcuts, haptics,
  Fast Forward speed and a performance profile in General.
- Add a recording button during play and share a finished MP4.
- **Scan amiibo** on iPhone shows a figure card. New models can appear without an app update. Previously downloaded pictures are cached for offline use.
- Mac Save Sync can use a shared folder with iPhone and iPad.
- Added nearby pairing to development builds with sharing enabled.
- The Apple package installer can stage complete DLC packages independently
  from game updates. Existing DLC is protected from replacement.

- Browse covers in the new Mac library. Search, see recent games, mark favorites, check a file and change its artwork.
- Instant Resume and periodic recovery now work on iPhone and iPad too. Save slots show dates and pictures for new captures.
- Use a controller’s right stick as a stylus. Click it to tap or hold it to drag. On mobile, find the option to hide touch controls under **Controls**.
- Choose a 3D resolution from 1× to 4×. Optional effects include gentler LCD colors, smoother edges and side-by-side output for games that supply a second view. LCD colors are approximate.
- Install extracted PNG texture packs by game ID. Mac opens the texture folder. On iPhone and iPad use **Library & storage → Import texture pack**.
- Manage previously seen shaders and clear the cache without removing games, covers or saves. [Automatic tuning and limits](docs/apple-predictive-shaders.md).

### iPhone and iPad

- Choose **Check File** in game details to check for damaged or unsupported games and see why a file cannot open.
- See offline compatibility notes and test results for identified games. Each report names the hardware and scene tested.
- Cached covers and custom images load independently of online artwork searches. A failed download can be retried on a later library refresh.
- Use **Automatic game tuning** in Display or turn it off to set **Predictive Shader Compilation** yourself.

### Mac

- **Instant Resume** saves your progress when you close a game or switch to another. Hold Shift while opening a game to skip resuming once.
- Save separate graphics, controls, layout and performance settings for each game in **Cara Settings — This Game** during play.
- With Instant Resume on, Cara periodically saves checkpoints separately from your numbered slots. After a crash, reopen the game to resume from the latest usable checkpoint.

### Save states

- Move a compatible `.carastate` checkpoint between an Apple silicon Mac running JIT and an iPhone or iPad running CaraInterp. Both devices need a v2-capable build, the same game revision, matching game data and the same 3DS system mode.
- Upgrade a supported v1 checkpoint by loading it with its original CPU backend and saving again. Use a new slot to keep both versions available.
- Cara now checks a new state before replacing a slot. It keeps the original v1 file during an upgrade and one previous copy on later v2 replacements. [Migration and recovery instructions](https://github.com/dmikey/cara/blob/main/docs/save-states.md).

### Graphics

- Reduced long startup pauses on iPhone and iPad and restored a missing loading icon in Luigi’s Mansion: Dark Moon.
- Fixed video memory transfers that triggered address errors in Hyrule Warriors Legends and Metal Gear Solid 3D.
- Fixed a red and blue channel swap in Mac OpenGL captures.
- Fixed a memory fill that Cara rejected when it ended exactly at the edge of video memory.
- Reduced repeated vertex work in the Mac OpenGL renderer for scenes that don’t use lighting.

## 0.1.1

### iPhone and iPad

- Record both screens and game audio to MP4 without the touch controls. Choose **Menu → Record MP4** during play, then **Stop Recording**. Find the clip in **Cara → Recordings** in Files.
