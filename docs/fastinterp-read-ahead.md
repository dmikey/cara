# Link replay and ROM read-ahead

## What changes

On macOS, the direct RomFS reader tracks small successful absolute reads of read-only native files. When the combined seek and read take at least 4 ms, a serial utility queue records the aligned file offset. On reopen, the worker uses positioned reads to warm at most 16 ranges of up to 128 KiB each. A launch followed by a save restore can open the same file several times, so successful warmups of the same file are suppressed for 30 seconds. A newly learned page invalidates that suppression.

Overlapping hints warm each 64 KiB page once, in first-use order. A test with 16 consecutive hints now issues nine reads covering 17 pages, saving 960 KiB of requested reads. A single hint is unchanged. The test measures requested bytes, independent of filesystem caching and physical device traffic.

The worker discards the bytes. Gameplay still uses the original synchronous reads, errors, data transformations and emulated delays. Compressed readers, writable files and custom file providers do not participate. The worker owns a duplicate descriptor and never moves the game's file cursor. The cache contains offsets only, keyed by device, inode, size and modification time. A missing cache or a failed worker read leaves the ordinary path available.

Use `CARA_ROM_READ_AHEAD=0` for a storage control without read-ahead. To test the helper from a macOS SDL build, build and run `cara-rom-read-ahead-self-test` in a writable working directory. The test includes a simulated slow seek, duplicate offsets, a final partial page, malformed metadata, a symlink, file resizing and closing the original descriptor before the queue drains.

## Evidence and limits

The M1 OpenGL Link replay reproduced a 20.027 ms backend read of 64 bytes at refresh 1288. The whole refresh took 30.046 ms. There was no nearby earlier read to predict the seek on first encounter. In a separate prototype the background worker spent 24.728 ms on a 128 KiB range at refresh 1169. That refresh took 16.690 ms and 1288 took 16.676 ms. The next unprimed control hit a warm OS cache, so this is evidence of overlapping storage work, not a controlled estimate of savings.

## Measuring audio on iOS

Timed replays still play audio and collect counters. The audio queue query, route lookup and atomic JSON write run after the end timestamp. Interactive diagnostics retain the original reporting interval. With the same 31 shader pairs and both screens matching, the SE3 Link run averaged 19.584 ms every sixtieth refresh with periodic diagnostics, 16.681 ms with diagnostics off and 16.632 ms with reporting deferred. The number of those refreshes over 19 ms fell from 43 to zero in both controls. Full-run p99 was 19.622, 18.091 and 19.167 ms respectively. Keep these results separate from everyday gameplay, where the QA probe is normally disabled.

## End-to-end verification

The final learning test injected a single 20 ms delay inside the test build's seek, then copied only the resulting offset metadata to the replay profile. On the repeat with no injection the worker spent 26.992 ms on a real read, three subsequent opens were suppressed, and the foreground seek plus read took approximately 17 µs. Refresh 1288 completed in 16.656 ms. Over refreshes 301–3000, wall p99 was 16.707 ms and process CPU averaged 6.633 ms. All 3,002 guest ledger records and both LCDs at 300, 950, 1500, 2200 and 3001 matched JIT. The synthetic learning run verifies detection, not first-run speed. No game-specific offsets or test delays are part of the shipped source.

On the separate M1 register comparison, the relative and indexed builds both used the layout with the dispatch field at byte zero. The relative variant spent 6.476 ms of process CPU per refresh against 5.377 ms for JIT. The gap remains 1.099 ms. The relative build retired 41.59 million instructions per refresh in the 2400–2800 sample versus 28.87 million with JIT. The six experimental immediate memory specializations saved only 0.33% of instructions in a separate trial and did not lower CPU time. They were discarded. Keep indexed dispatch as the default.

## SE3 final comparison

The private app used native GLES at 1×, 100% guest CPU, frame skip off and the first-field dispatch layout with inlined operand helpers. Audio playback stayed enabled. Both screens matched at every sampled checkpoint, guest timing windows agreed, and the source archives matched within each game. These are short unplugged runs, not a battery-life estimate. Thermal state remained nominal. The battery gauge moved from 55% to 50% during the series.

| Game | Periodic report p99 ms | Deferred report p99 ms | Deferred FPS | CPU ms |
| --- | ---: | ---: | ---: | ---: |
| Link | 19.622 | 19.167 | 59.811 | 6.600 |
| Mario Kart 7 | 19.108 | 18.373 | 59.726 | 6.423 |
| Kirby Planet Robobot | 23.672 | 21.999 | 59.771 | 6.866 |

The earlier register-only runs did not show a consistent speedup. These p99 differences include removing diagnostic work from the measurement. All three end-of-run audio reports contained nonzero samples. Kirby still had a 59.691 ms hitch at refresh 835.
