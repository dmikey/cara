# Capturing both LCDs without delaying gameplay

The 1080p recorder samples the stacked LCD framebuffer, independently of
the device layout and touch controls. It preserves the 5:3 main screen and
4:3 lower screen. It excludes the two 40-pixel gutters in the source at 1×.
Recording preferences apply at session start.

## Why the first version slowed down

On an M4 iPad Pro, the first full-rate recording of the Dark Moon opening
averaged 54.75–54.78 refreshes/s without the FPS overlay, versus 59.72–59.76
without capture. Adding the overlay gave 54.92–55.09. The FPS bar uses the
same sampling interval as the live HUD and does not reset the counters.

A separate instrumented replay measured mean elapsed costs after frame one.
Reading back both LCDs on the game thread took 3.07 ms. On the serial writer
queue the Core Image render took 1.21 ms and submitting the encoded frame to
AVFoundation took 0.13 ms. These spans overlap. Submission does not include
all the later encoding work. A diagnostic that only wrote the first video
frame but kept copying the LCDs ran at 57.72 refreshes/s. Also composing
the subsequent frames without submitting them gave 57.12. These controls
are for attribution only.

The stacked recorder reached 57.28. Mapping a pixel pack buffer in a
second GL context dropped to 51.20–51.64. Mapping it one presentation
later in the same context gave 51.45. Both paths were rejected. Disabling
frame reordering and setting a 12 Mbps H.264 target with the original CPU
readback gave 56.30. Neither capture-rate reduction nor a guest clock
change is required to use the shared-buffer path.

## Shared surfaces

At 1× and 2× the GLES presentation thread blits the LCDs into a small
ring of Core Video surfaces. Each has a GL completion fence. The first
sample is submitted immediately so an instant stop has a frame. Subsequent
presentations poll in order without waiting. The writer retains the pixel
buffer until Core Image has consumed it. A slot cannot be reused until the
writer releases it. A busy ring skips a movie sample, never a guest draw.
The optional 30 fps limiter runs before issuing the copy.

The source pixel budget is about 3.7 MiB at 1× or 8.8 MiB at 2×, excluding
alignment, driver storage, writer output and encoder buffers. At larger sizes
or if surface allocation fails, the recorder uses the existing CPU readback.
Stacked mode also uses CPU readback. No surface pool is needed with recording off.

## Reproduction

Use a private development profile with a warm Dark Moon USA cache. Run
FastInterp, GLES at 1×, fixed guest CPU and speed cap at 100%, audio on and
adaptive presentation off. Start from normal boot, use scripted A presses
at refresh 60 then every 150 refreshes through 2760. Use 1440 refreshes
with a capture at 740 or 3000 with a capture at 2706. Save the final LCD
pair as well. Repeat with CARA_RECORD_NEXT_GAME=1. Select movieStacked NO
and movieShowFPS YES or NO using launch arguments. Leave movieLimit30 off
for full-rate checks.

Compare refresh-timing.csv and benchmark-status.json. Count video samples
with ffprobe, check start time, audio and video durations, and compare
both raw LCDs at matched refreshes. Decode the actual movie to check inset
position, orientation and overlay. H.264 pixels are lossy. These short
paced results do not measure uncapped throughput, energy consumption,
sustained thermal behavior or performance on other devices.

## Matched 1,440-refresh check on M4

| Mode | Refreshes/s | p50 ms | p99 ms | Worst ms | Video frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| Off | 59.754 | 16.70 | 26.74 | 56.06 | — |
| 1080p PiP | 59.692 | 16.59 | 24.84 | 55.90 | 1,440 |
| 1080p PiP with FPS | 59.702 | 16.63 | 24.82 | 55.98 | 1,440 |

Both sampled LCD pairs matched the control byte for byte. Both videos
started at zero. The largest audio and video duration difference was 18 ms.
The original three-slot prototype missed two video frames while starting
the encoder. The bounded five-slot 1× pool captured all frames in these
runs. Do not infer a speedup from a single p99 comparison.

## Longer replay through Gadd's lab

The 3,000-refresh run averaged 59.613 refreshes/s off and 59.757 with
1080p PiP and the bar. p99 was 21.69 vs 21.44 ms. The control had a
189.75 ms outlier versus 56.69 ms worst with recording. There were 17 vs
19 intervals over 25 ms. Refresh 2706 took 16.07 vs 16.82 ms, and the
five-refresh span 2704–2708 totaled 83.565 vs 84.368 ms. The average does
not establish zero cost on individual frames.

Both LCDs matched the control exactly at 2706 and 3000. The MP4 contained
3,000 H.264 frames and AAC audio. The decoded video showed the lab, the
lower screen and the performance bar. Video and audio durations differed
by 24 ms. The Mac recording smoke test also passed.
