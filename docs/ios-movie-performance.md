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
CaraInterp, GLES at 1×, fixed guest CPU and speed cap at 100%, audio on and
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

## iPhone 17e follow-up

The phone ran the same executable as the M4, signed for a separate development
container. The cold first boot reached a different scene and had a 1,101 ms
interval at refresh 531. Exclude it from the paired comparisons. On warm
boots the controls and recordings submitted 3,000 presentations, 2,257,297
GPU vertex draws and 1,165,427,622 vertices. Both raw LCDs at refreshes 2706
and 3000 matched the M4 control byte for byte. The 1080p runs used the FPS
overlay and recorded game audio. No guest clock reduction or frame skip.

The initial sequence ran at 54.91 refreshes/s off, 35.58 on and 47.46 off.
The video contained 2,995 frames. The changing control rules out treating
this sequence as a clean measure of recording cost. After a pause the
reverse order produced 37.08 on and 40.73 off. The phone reported serious
thermal pressure at all six samples in each of those runs. The case came
off during the test series.

### Case off

The following runs used 100-second idle gaps and sampled the app's thermal
state five times during the replay and again at the end. The 30 fps option
limits video sampling only. Game speed is measured in emulated refreshes
per wall second, independent of the encoded video frame rate.

| Recording | Refreshes/s | Median ms | p99 ms | Worst ms | Slowest 120 mean ms | MP4 frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Off | 41.12 | 24.99 | 33.19 | 59.89 | 29.64 | — |
| PiP with 30 fps limit | 38.40 | 26.61 | 35.99 | 64.41 | 31.51 | 2,338 |
| PiP at presentation rate | 34.25 | 30.64 | 38.19 | 61.67 | 34.48 | 3,000 |

All three reported serious thermal pressure at each sample. The 30 fps
video limit ran first, followed by off, then full-rate PiP. These single
runs do not isolate temperature, background load or a case effect. The
phone did not match the M4's sustained pace. Keeping all 3,000 video
frames while the game advances more slowly is still a gameplay regression.

### Phone compositor trials

The lower-priority RGBA8 Core Image context managed 34.63 refreshes/s,
with 39.69 ms p99 and a 36.86 ms slowest 120-refresh average. We dropped
it because both tail measures got worse.

The next trial rendered the wide phone composition into video-range NV12
buffers for H.264. At 1920×1080 this changes nominal output storage from
8.29 MB to 3.11 MB per frame before padding. This is a format comparison,
not measured memory traffic. Stacked recording still needs packed BGRA
for its direct pixel writes. iPad and Mac keep their existing formats.

Full-rate NV12 recorded 3,000 frames at 36.44 game refreshes/s, p99
37.79 ms and slowest 120 mean 32.68 ms. Worst interval rose to 68.11 ms.
The first 600 averaged 54.22 versus 45.54 with BGRA. The last 600 averaged
34.05 versus 33.11. The average overstates the sustained benefit.
Both LCD samples matched, and decoded upper and lower screen regions
had mean absolute RGB errors below 4 on a 0–255 scale against the raw
reference at both checkpoints.

With no launch override for movieLimit30, the NV12 trial produced 2,469
frames in 82.97 seconds. Gameplay averaged 36.16 refreshes/s, p99 38.68 ms,
worst 56.13 ms and slowest 120 mean 34.84 ms. This fell behind the 30 fps
BGRA trial. Keep the existing BGRA path and leave NV12 out of the release.
These are sequential tests with variable thermal limits, not a general
ranking of pixel formats.

### Release default

Register movieLimit30 on phones so a saved choice still wins. The first
frame always goes to the writer. Later presentations before the next
video deadline skip capture work only. Leave iPad at presentation rate.
To reproduce, omit the movieLimit30 launch argument on a fresh profile.

On the final pair the off control averaged 40.60 refreshes/s, with 33.67 ms
p99 and a 29.80 ms slowest 120 mean. With the default recording settings
and FPS overlay the result was 35.26 refreshes/s, 38.44 ms p99, 60.38 ms
worst and 35.07 ms slowest 120 mean. The last 600 averaged 39.06 off vs
33.35 on. Both runs remained at serious thermal pressure. The control ran
on the preceding QA binary with the recorder inactive. The new build made
a 2,527-frame 1080p MP4 starting at zero with a 42 ms difference between
video and audio durations. Both sampled LCD pairs matched the control.
The 30 fps video limit reduces capture requests, but its earlier gain
did not repeat at the same magnitude. The observed 13% gameplay deficit
remains open. Profile sustained gameplay with and without composition
from a nominal thermal start before making any performance claims.
