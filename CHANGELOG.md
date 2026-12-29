# Cara changelog

## Latest changes

### iPhone and iPad

- Choose **Check File** in game details to check for damaged or unsupported games and see why a file cannot open.
- See offline compatibility notes and test results for identified games. Each report names the hardware and scene tested.
- Cached covers and custom images load independently of online artwork searches. A failed download can be retried on a later library refresh.
- Try **Predictive Shader Compilation** in Display to prepare previously seen graphics effects between frames. This option is off by default.

### Mac

- **Instant Resume** saves your progress when you close a game or switch to another. Hold Shift while opening a game to skip resuming once.
- Save separate graphics, controls, layout and performance settings for each game in **Cara Settings — This Game** during play.
- With Instant Resume on, Cara periodically saves checkpoints separately from your numbered slots. After a crash, reopen the game to resume from the latest usable checkpoint.

### Save states

- Move a compatible `.carastate` checkpoint between an Apple silicon Mac running JIT and an iPhone or iPad running FastInterp. Both devices need a v2-capable build, the same game revision, matching game data and the same 3DS system mode.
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
