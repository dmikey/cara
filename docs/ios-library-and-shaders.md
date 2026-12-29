# Game details on iPhone and iPad

Choose **Check File** in game details. Cara reads the game headers and checks that the required sections fit in the file. A recognized file can still have problems later in the game. Normal launches run the check before replacing a running session. A 7z launch uses the archive loader directly to avoid extracting twice. Use **Check File** separately for a 7z archive.

If Cara reports an incomplete file, copy the original again. If an archive contains a game installer instead of a cartridge image, open the supported base game directly. An encrypted dump and a missing title seed have separate messages.

## Compatibility

Checking or opening a game identifies its regional title ID. Reports are bundled with Cara and work offline. They describe only the named scene, build and hardware. A Mac result tells you what was tested on Mac. It does not predict iPad speed. No report means the title has no matching entry.

The first reports cover the US versions of Luigi’s Mansion: Dark Moon on iPad Pro M4, and Hyrule Warriors Legends and Metal Gear Solid 3D on Mac M1. A change to the file size or modification date invalidates the saved identification. Check the file again after replacing it.

Cover art is independent of compatibility. Custom images take priority over downloaded covers, which take priority over the embedded icon. Reset artwork to remove your choices. Updating a report does not reset artwork. Downloaded artwork has a 256 MiB disk limit. Custom artwork stays outside that limit.

## Predictive Shader Compilation

New settings use [Automatic game tuning](apple-predictive-shaders.md). To make your own choice, turn off **Automatic game tuning** in **Settings → Display**, set **Predictive Shader Compilation** and reopen the game. On iOS OpenGL ES devices using a source cache, Cara uses the order in which previous sessions encountered shader pairs. It tries one relevant program at a time when there is time before the next refresh. Gameplay still selects the exact shader it needs. A missing prediction uses normal compilation.

This cannot predict unseen effects on the first launch. A separate change simplifies vertex programs whose jumps depend on values fixed for a draw. That change also works with an empty Cara cache.

### M4 measurements

Private build based on build 9 with the updated renderer, FastInterp at 100% guest clock, native resolution, 100% speed limit and no frame skipping. The same 960-refresh replay through file selection and Gadd used a learned, mixed 84-program archive. Both LCD captures at refreshes 600 and 960 and guest workloads matched across seven runs. The filtered predictor prepared 47 relevant programs and skipped 37 alternatives. Neither filtered run overran its scheduled wake during a predictive link.

| Run | First PICA activity after log start | Process CPU per refresh | p99 refresh | Worst refresh |
| --- | ---: | ---: | ---: | ---: |
| Control C | 445.1 ms | 11.103 ms | 27.969 ms | 46.730 ms |
| Filtered A | 426.6 ms | 10.987 ms | 28.055 ms | 45.201 ms |
| Filtered B | 410.3 ms | 11.155 ms | 27.999 ms | 45.345 ms |

The first PICA marker measures startup from the start of logging. CPU numbers cover the replay window, which excludes synchronous startup work. Process CPU overlapped across runs. Battery life was not measured. The tests used the private environment override before adding the Display switch.
