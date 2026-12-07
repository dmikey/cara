# Hardware investigation

Last updated: 2026-11-12.

Working record for the static, no-host-JIT iOS renderer. Keep measured behavior,
upstream findings, and proposed explanations separate. Update this document when
an experiment changes the diagnosis; a higher speed counter alone is insufficient.

## Targets and clocks

- Target measured here: physical M4 iPad 11, GLES3, FastInterp and sound enabled.
  The runtime reports 7,817,756,672 bytes of physical memory; this is the OS
  reported value, not a SKU-capacity assertion. Sustained GPU frequency is not
  recorded.
- The guest CPU and the host CPU are different execution architectures. FastInterp
  executes precompiled handlers and caches decoded instruction data. It does not
  generate executable ARM64 code from a game.
- PICA vertex programs translated into GPU shaders are a separate path from host
  CPU JIT. Preserve hardware vertex and fragment processing while reducing their
  CPU staging, conversion and synchronization costs.
- Cara's scheduling reference is `BASE_CLOCK_RATE_ARM11 = 268111856` in
  `emulator/src/core/core_timing.h`. Display refresh accounting uses approximately
  59.834 Hz in `emulator/src/core/hw/gpu.cpp`. These are emulator implementation
  constants, not measurements of the iPad clock.
- The HUD's **guest CPU 50%** is an emulated clock setting. It is neither M4 CPU
  utilization nor GPU utilization. Adaptive mode currently reacts to total
  `RunLoop()` work, including rendering. It can reach its floor while rendering
  remains expensive. Do not identify that floor as the cause of a slowdown without
  an adaptive-off, fixed-clock comparison.
- **100% speed** means native emulated refresh throughput at the selected guest
  clock. It does not establish native guest CPU performance at a reduced clock,
  or 60 unique game-animation frames per second.
- Xenoblade reached approximately full emulation speed in the tested sequence.
  That establishes a useful workload baseline, not a guarantee for every game's
  CPU instruction mix or GPU workload.

## Measurement rules

1. Record title ID, scene, progression, guest clock, adaptive setting, audio,
   renderer, engine revision, pacing and thermal state.
2. Separate opening videos from interactive gameplay. Monster Hunter Stories'
   opening is FMV. The user's entry sequence was **A three times, then hold
   Start**; confirm the resulting screen before taking gameplay measurements. Dialogue
   afterwards also waits for A; a red downward prompt is visible. A direct
   developer-tools screenshot confirmed that this was a dialogue wait, not a
   frozen framebuffer.
3. `guest_cpu_ms_per_frame` wraps guest execution plus synchronous HLE/rendering
   calls. It is not isolated ARM interpreter time. Draw timing includes nested
   upload and submission phases. Never add nested timings together as independent
   costs.
4. Keep profiling readbacks out of normal runs. `CARA_GPU_WAIT_TIMING=1` inserts
   `glFinish()` and changes overlap; its result is the remaining completion wait,
   not total GPU execution time. Earlier uploads/readbacks can already synchronize.
5. Compare equivalent windows and draw/vertex counts. Matching refresh numbers
   alone do not establish deterministic replay or identical game progression.
6. Keep commercial ROMs, saves, captures and raw game buffers private. Commit
   original regression fixtures, scalar results and source provenance.

## Confirmed M4 GLES observations

| Observation | Evidence and interpretation |
|---|---|
| `GL_MAX_TEXTURE_SIZE = 16384` | Read on the physical iPad. Check actual device limits at runtime. |
| Vertex input atlas width is 128 RGBA32F texels | Current implementation choice, not a hardware constraint. |
| Expanded vertex policy is 65,536 | A full sixteen-register layout uses 8,192 rows / 16 MiB. The largest complete triangle list below this cap has 65,535 vertices. |
| Full-register theoretical atlas capacity is 131,072 vertices / 32 MiB | Derived from the measured texture limit and current packing. It is not a validated single-draw policy or a claim about all GPU resources. |
| Large transform-feedback captures returned zero outputs starting at vertex 4,092 | Also reproduced using a synthetic vertex-ID shader. Nonzero draw starts affected capture too. This is an observed capture anomaly, not proof of a hardware vertex-processing limit. |
| Bounded feedback captures validate the full atlas | 3,072 vertices per capture with an explicit logical vertex base; all outputs in 41,967- and 65,535-vertex fixtures are compared with the interpreter. Regular rendering does not use transform feedback. |

The upload pool retains three frame banks with an existing 64 MiB budget per
bank. This is a pool budget, not an upper bound on total process/GPU memory or
in-flight driver allocations.

## GLES input architecture

The iOS GLES path expands triangle indices on the CPU, preserving each triangle's
logical vertex ordinal. Indexed triangles and strips/fans now upload each distinct
source vertex's packed float4 attributes once per draw, plus an R16UI lookup
texture. The fused GPU shader resolves that lookup before fetching attributes.
Ordinary non-indexed triangle lists retain the dense input path.

The fused vertex shader reruns the first vertex of each triangle when needed to
align quaternion signs before interpolation. The new representation preserves
that ordinal, first-vertex behavior, shader evaluation and clipping/depth rules.
It reduces repeated CPU packing and transfer data; it does not implement a native
indexed draw or cache transformed vertex outputs.

A bounded u16 source map uses per-draw epochs, including an explicit wrap reset.
Input storage and index storage both count against the existing three 64 MiB
upload banks. Dense and indexed size classes remain separate. Unsupported draws
retain the existing CPU fallback; pool exhaustion retains orphan uploads.
`CARA_GPU_INDEXED_INPUTS=0` selects the earlier dense representation for diagnostic
comparisons. The indexed path is enabled by default. Raw-byte GPU decoding is a
separate, later step with additional format tests.

## Dark Moon: measured rendering costs

Title `0004000000055F00`. A 41,967-vertex draw exceeded the old 16,384-vertex
policy, producing four CPU vertex fallbacks per refresh. Raising the supported
GPU batch limit removed those fallbacks; CPU vertex shader time fell from about
17.7 ms per refresh to zero. Earlier and later scene observations showed roughly
51.1 ms versus 26.8 ms per refresh; those were not deterministic matched replays.

Comparable boot windows ending at refreshes 720 through 1,200, all at a 50% guest
clock, then measured:

| Candidate | Refresh time | Vertex preparation | Upload | Approximate speed |
|---|---:|---:|---:|---:|
| Large GPU batches | 27.16 ms | 10.03 ms | 3.93 ms | 61.5% |
| Direct physical RAM lookup | 25.05 ms | 7.14 ms | 3.95 ms | 66.7% |
| Direct lookup + packed inputs, final safe cache | 24.16 ms | 6.18 ms | 3.97 ms | 69.2% |

Each 60-refresh window had 32,720 GPU draws and about 17.785 million expanded
vertices. Surface downloads still cost about 4–4.6 ms per refresh. Vertex counts
varied slightly, so these are comparable observations, not exact replay proof.
The user confirmed correct scenery, lighting and sound on the packed-input build.

The final RAM cache stores an atomic region ID and resolves immutable descriptors
that borrow owner fields. Backing sizes are validated and descriptors rebuilt
when loading a state. Do not cache raw backing pointers across state restoration,
or share a mutable pointer/start/end tuple between renderer workers. Four-worker
lookup, bounds, aliasing and save-state regressions cover this path.

A separate forced-completion diagnostic added about 1.45 ms of end-of-refresh
GPU waiting. Do not subtract that from total refresh time and call the remainder
CPU-only execution. The diagnostic was disabled again afterward.

Engine revision for the final safe-cache result:
`ede7c0fb7f53babe8c11f43fd5de3a334e793dc0`.
[All three GitHub jobs passed](https://github.com/dmikey/cara/actions/runs/43151562488).
Private scalar evidence is retained in `outputs/evidence/cara-render-input-validation.json`.

## Monster Hunter Stories: current leads

Title `00040000001BC500`, confirmed in the loader/session log.

- The non-profiled session lowered adaptive guest CPU from 100% to 50% after
  sustained overload. This establishes controller behavior, not isolated CPU load.
- That log contained 1,853 `Missing pixel_format reinterpreter: 17 -> 0` warnings.
  In Cara's surface enum this is **D24S8 depth/stencil to RGBA8**.
- `FormatReinterpreterOpenGL` returns early for `CARA_IOS_GLES`, so the desktop
  conversion shaders are not registered on iOS. They cannot simply be enabled:
  their stencil sampling / texture-buffer or texture-view assumptions must be
  adapted to the actual GLES implementation.
- The fallback attempts surface validation through RAM. GLES depth flushes have
  a separate restriction, so a warning alone does not prove a CPU readback or its
  cost, and can also indicate a correctness problem. Trace the selected path,
  conversion frequency, bytes and timing in actual gameplay.
- Opening-FMV timings are not a substitute for that gameplay profile. The user
  entered the game after the profiling restart; capture that session's windows.

Interactive gameplay was captured after the user advanced past FMV. The last
8 windows in this baseline averaged 32.05 ms per refresh, with 6.00 ms preparing
vertices and 16.32 ms inside vertex-upload GL calls. CPU vertex interpretation
cost only 0.109 ms; surface-download calls were zero in these windows. These
nested timings do not isolate driver CPU execution from GPU synchronization.

The three 64 MiB upload banks were all full (192 MiB retained pool storage).
Per refresh, about 284 GPU draws produced 138 orphan-upload fallbacks and 160
storage allocations. This is a concrete allocation-churn lead, separate from the
missing format conversion. A controlled trial uses the existing
`CARA_VERTEX_UPLOAD_BANK_MIB=128` setting (up to 384 MiB retained pool storage),
while recording allocation counts, upload duration, game workload, footprint and
thermal state. A faster counter without comparable gameplay is not sufficient.

The 128 MiB-bank trial reduced sampled upload time to 8.49 ms, with about 28
orphan fallbacks per refresh instead of 138. Retained pool storage reached
384 MiB and sampled process footprint was about 1.08 GiB. These were not exact
matched frames: one window ended at 70% guest clock and vertex workload differed.

The opening scene was initially described as frozen: the image stopped while the
HUD, guest PCs and draw submissions continued. It reproduced with 64 MiB banks,
a full guest clock, and both FastInterp and DynCom. **The user then confirmed that
pressing A advances the scene in both engines. This was an input/dialogue wait,
not a reproduced emulator hang.** Do not use it as evidence that either CPU backend,
cache capacity, or underclocking caused a freeze. Verify prompts and game input
before diagnosing a hardware deadlock.

The fresh 64 MiB / 100% guest-clock input-wait control averaged 100.88 ms per
refresh: 18.74 ms preparation, 59.55 ms upload, 0.705 ms CPU vertex shading,
approximately 890 GPU draws and 2.213 million expanded vertices per refresh.
These numbers show that the stationary scene can still submit substantial GPU
work, but they are not the requested moving-gameplay baseline. A fixed-clock
FastInterp comparison in an advancing 3D scene is required next.

The upstream [Stories equipment-upgrade report](https://github.com/azahar-emu/azahar/issues/195)
was closed as stale without a confirmed fix. Its trigger differs from this opening
scene and is not the input wait observed here.
[Azahar #2272](https://github.com/azahar-emu/azahar/pull/2272) implements
`APT::GetAppletProgramInfo` and fixes applet framebuffer capture; the unimplemented
APT call occurs in Cara's log, but no evidence connects it to the measured slowdown.

Upstream also has a
[D24S8-to-RGBA8 GPU shader](https://github.com/azahar-emu/azahar/blob/master/src/video_core/host_shaders/format_reinterpreter/d24s8_to_rgba8.frag).
It samples depth and stencil separately. The legacy equivalent exists in Cara,
but its desktop stencil-texturing assumptions are not a portable GLES3 iOS fix.
Adapt and validate that operation rather than enabling unsupported API calls.

Earlier runtime reports lacked an embedded engine revision and CPU-backend name.
The focused upload diagnostic now records the selected backend, SCM revision,
engine state/build fingerprint, host physical RAM and upload-bank budget. The SCM
revision can describe the base of a modified checkout; preserve the actual build
fingerprint and launch settings instead of inferring installed-code identity from
checkout HEAD alone.

### Focused upload diagnostics

`CARA_FRAME_TIMING=1` records total upload bytes, orphan-upload bytes, actual
`glTexImage2D` / `glTexSubImage2D` call counts, and separate elapsed scopes for
orphan upload, storage allocation with no input data, and pooled subimage updates.
These scopes are nested inside total upload time and can include driver/GPU waits.
They do not alone establish CPU busy time or total GPU execution time.

`CARA_VERTEX_REUSE_TRACE=1` additionally counts distinct source vertex indices
within each accepted input preparation. It records expanded versus unique counts
and their packed-attribute byte totals. This probe adds CPU work; use it to choose
an input-layout experiment, then turn it off for performance comparisons. A
unique-input upload would also need an index stream, row padding and a validated
GPU lookup; the byte difference is an opportunity estimate, not a measured speedup.

At the user's confirmed advancing 3D scene with FastInterp, 64 MiB banks and a
100% guest clock, eight windows averaged 72.94 ms per refresh: 41.06 ms upload,
12.75 ms vertex preparation, 6.39 ms draw submission and 0.213 ms CPU vertex
interpretation. About 24,895 of 33,704 GPU draws per 60-refresh window used the
orphan path. Scenes and camera changed, so this is a diagnosis of that sample,
not a matched performance comparison against the earlier adaptive-clock runs.

### Verified Cheval-scene reuse sample

A direct device screenshot identified the requested Cheval dialogue scene. Five
consecutive 60-refresh windows had 25,400 GPU draws each, a 100% guest clock,
FastInterp selected, 64 MiB banks and no thermal warning. With the reuse probe on:

- Mean refresh: 59.24 ms; preparation: 12.05 ms; total upload: 29.57 ms.
- Orphan-storage upload: 26.67 ms; pooled subimage update: 2.87 ms; fresh empty
  storage allocation: 0.004 ms. All are elapsed GL-call scopes, not CPU samples.
- Actual attribute transfer: 9,298,329,600 bytes per 60-refresh window, or about
  **148 MiB per refresh**.
- Expanded inputs: 65,565,600 vertices per window; distinct source vertices:
  10,695,200, or **16.3% unique**. Invalid probe draws: zero.
- Packed unique attributes plus a modeled 32-bit index stream would be about
  **28 MiB per refresh**, before new row padding: approximately 81% fewer transfer
  bytes. This is a layout estimate, not a measured implementation or FPS gain.

The upload path, not CPU shader interpretation, dominates this sample. Reusing
unique inputs is a more fundamental target than continually increasing retained
pool memory. Preserve first-vertex quaternion alignment and the expanded draw
ordinal when testing the new representation. Compare performance with the probe
disabled after correctness validation.

### Indexed-input implementation: physical-device validation

The implementation was first tested with `CARA_GPU_INDEXED_INPUTS=1`, with the
reuse probe disabled. The user confirmed that Stories is playable with adaptive
guest CPU and that scenery, music and voices remain correct. This is a specific
scene/device observation, not full-game compatibility or fixed-clock full speed.

The initial adaptive sample ended at a 50% guest clock. Five recent windows
included one 60% window and four 50% windows: mean refresh time 20.09 ms,
preparation 4.07 ms and upload 6.26 ms. There were no orphan fallbacks or fresh
storage allocations in those windows, with the original 192 MiB total pool budget.
Mixed guest clocks and different draw counts prevent a matched timing comparison
against the earlier 100% dense sample. The HUD capture showed 88% speed at a 50%
guest clock; do not describe it as 100% guest CPU execution.

A subsequent adaptive-off sample in the same dialogue had a much larger workload:
about 2.29 million expanded vertices per refresh. Five windows at a 100% guest
clock averaged 60.82 ms, including 13.39 ms preparation and 24.28 ms upload.
Transfer volume averaged approximately 45.2 MiB per refresh, including the index
texture. Some orphan fallbacks returned. This establishes that reducing duplicate
inputs does not eliminate overload at full guest clock; it is not an exact replay
of the earlier 1.09-million-vertex sample. Adaptive mode was restored afterward.

The M4 GPU oracle passed dense fixtures and indexed 41,967-vertex / 257-source
and 65,535-vertex / 65,535-source fixtures, including permuted records, quaternion
alignment, colors, clipping and packed inputs. Native tests cover repeat reuse,
reset, the full u16 index domain and epoch wrap. The ARM/Thumb differential and
old/New-3DS save-state regressions passed, as did the iOS no-host-JIT symbol audit.

Private raw reports are retained under `/private/tmp/cara-stories-indexed-*`;
commercial screenshots and game data are not committed. A future speedup claim
needs both representations measured with the reuse probe off, identical clock
policy and a restored checkpoint or otherwise equivalent draw workload.

### Packed-byte decoding experiment

The iOS frontend now enables packed inputs by default;
`CARA_GPU_PACKED_INPUTS=0` restores indexed float inputs for comparisons. It merges overlapping
physical byte ranges, copies interleaved source bytes without per-vertex conversion,
and supplies offsets, strides, formats and component counts to the GPU. The shader
reads an RGBA32UI texture and decodes signed byte, unsigned byte, signed short and
float32 values. Default attributes are constant records. Expanded triangle ordinals
and quaternion alignment remain unchanged.

Sparse ranges are bounded to 8 MiB and cannot exceed decoded unique-input storage
plus the constant records. Unsupported or excessive ranges use the indexed-float
path. Float and integer textures occupy separate pool classes. The iOS frontend uses
80 MiB per bank when packed inputs are enabled and reported physical RAM is at
least 6 GiB; lower-memory devices retain 64 MiB. Explicit launch overrides take
precedence. Host CPU executable code is never generated.

`CARA_PACKED_VERIFY=1` compares staged inputs with VertexLoader for every unique
source vertex of each accepted draw. It adds significant CPU work and must be off
for timing. The physical M4 passed an independent 3,072-vertex format/alignment
oracle and the large indexed shader fixtures through the packed decoder. A rendered
Stories sample reached 366,426 verified draws with zero mismatches. The user
confirmed the scene looked correct before capturing the comparison checkpoint.

`CARA_PROFILE_CHECKPOINT=1` exposes a dedicated capture action; it writes
`profile-comparison.carastate` without using normal save slots. `CARA_PROFILE_LOAD=1`
restores that checkpoint at launch using the usual title/build/backend validation.
Compare both representations in the same binary at fixed 100% guest clock, with
verification disabled and equivalent warm-up/measurement windows. A bounded run
pauses at its end; that deliberate pause is not a game freeze.

Prior art: the inherited desktop renderer and
[Azahar OpenGL vertex setup](https://github.com/azahar-emu/azahar/blob/master/src/video_core/renderer_opengl/gl_rasterizer.cpp)
pass packed attributes to native GPU vertex fetch. Cara's GLES adaptation uses
shader byte fetching to preserve access to the triangle's first vertex. This is
separate from PICA shader decompilation, which was already accelerated.

#### Matched Stories checkpoint results

The checkpoint's actual screen, verified by screenshots, is Lilia's **“Hey you two!
Over here!”** dialogue in the rendered opening, not the requested Cheval line.
All following runs restore the same checkpoint in one engine build, use a 100%
guest clock, and measure refreshes 301–1200 after 300 warm-up refreshes. The initial
series muted audio output while continuing DSP and audio callbacks; audible-output
confirmation is recorded in the private evidence report. No decoder shadow checks
run during the timing comparison.

| Path / per-bank cap | Mean refresh time | Input preparation | Upload calls | Upload fallbacks per refresh |
|---|---:|---:|---:|---:|
| Indexed float / 64 MiB, two runs | 49.85 / 49.91 ms | 11.78 / 11.80 ms | 19.88 / 19.85 ms | 40.67 |
| Packed GPU / 64 MiB, two runs | 41.29 / 41.56 ms | 5.62 / 5.68 ms | 15.77 / 15.87 ms | 3.20 |
| Packed GPU / 128 MiB, two runs | 39.78 / 40.58 ms | 5.50 / 5.72 ms | 15.39 / 15.57 ms | 0 |
| Packed GPU / 96 MiB | 40.30 ms | 5.61 ms | 15.49 ms | 0 |
| Indexed float / 64 MiB, screenshot control | 49.42 ms | See private report | See private report | 40.67 |
| Packed GPU / 80 MiB, screenshot control | 40.73 ms | 5.74 ms | 15.65 ms | 0 |

Each measured series had identical draw/vertex workloads: averages of 47,203.33
GPU draws and 118,640,268.4 expanded vertices per 60-refresh window. Input transfer
fell from 2,555,966,498 to 899,113,745 bytes per window (64.8% less). The two initial
64 MiB comparisons show approximately 20% higher refresh throughput; the selected
80 MiB screenshot pair improves throughput by 21.3%. This heavy fixed-clock scene
still runs below full speed. Refresh throughput is not unique animation FPS.

The full RGB screenshots at refresh 1200 are byte-identical between indexed float
and packed GPU decoding. This is a strong check for the captured frame, alongside
the GPU oracle and live input verification, not full-game compatibility proof.
Larger pool caps retained about 207 MiB total in this scene versus the former
192 MiB cap; 80 MiB per bank removes fallbacks without adopting the 128 MiB limit.
Small differences between 80/96/128 MiB runs do not establish a reliable speed
ranking, so the smallest tested cap that eliminates fallbacks is selected.

`tools/benchmark_gpu_inputs.py` automates checkpoint backup, process restart,
fixed-clock replay, warm-up exclusion, report collection, optional screenshots,
workload matching and restoration of adaptive play. Outputs must remain private;
engine compatibility checks are retained. The benchmark engine fingerprint is
`49815e4f2669e0432549caa0fcd35edf742e966c6a1f2417dcc67e7902dbeb5c`.
Frontend default changes do not change that engine fingerprint or invalidate this
checkpoint. Engine changes may still require recreating it; do not override checks.

#### Audible replay and scripted progression

The final audible-output checkpoint pair measured **49.61 ms indexed float versus
40.85 ms packed GPU**, a 21.4% throughput improvement at 100% guest clock. Both
reported active speaker output, nonzero audio samples and no audio-backend error.
Their RGB screenshots at refresh 1200 are identical. This does not prove
subjectively glitch-free audio at reduced emulation speed.

A separate pair replayed A presses at refreshes 300, 600 and 900, then measured
refreshes 301–1800 through later dialogue/camera changes. It measured **38.45 versus
32.49 ms**, an 18.3% throughput improvement. Draw and expanded-vertex counts match,
and the final RGB screenshots are identical. This extends the check beyond the
initial stationary dialogue, but does not cover every area or battle.

#### Candidate architectural limits

Input deduplication does not cache transformed GPU vertices. In the initial
checkpoint, 118.64 million expanded inputs correspond to 19.94 million distinct
source records per 60-refresh window. The fused shader additionally reruns the
first triangle vertex for the other two vertices. GPU transform reuse is therefore
a promising next experiment, but these counts alone do not establish GPU execution
time or a whole-frame speedup. A pre-transform pass must preserve output precision,
quaternion alignment, clipping and guest memory coherence; its extra submissions
and render-target switches may cost more than it saves on small draws.

`CARA_HOST_CPU_TIMING=1` samples the emulation thread's CPU clock and whole-process
user+system CPU time once per timing window. These are separate from elapsed phase
scopes: thread CPU includes interpreter, renderer and driver work on that thread;
process CPU sums work across all app threads and can exceed elapsed time. A gap
between thread CPU and elapsed time indicates off-CPU time, not uniquely GPU work.
The GPU fixture report also records draw-buffer and color-attachment limits for
planning a GLES pre-transform experiment. Keep these measurements separate from
Instruments sampling, which remains unavailable in the earlier USB test.

### Resident vertex-input experiment

`CARA_VERTEX_UPLOAD_REUSE=1` retains exact CPU byte shadows with each pooled
packed-input/index texture. Before uploading, it compares the current complete
payload against that texture's shadow and skips only matching writes. Shader
uniforms, layout, draw order and transforms still update normally. This does not
cache transformed vertices or depend on guest RAM dirty tracking. Reallocation,
new textures and orphan fallback force fresh uploads; pool eviction releases both
shadows. Padding is initialized so irrelevant bytes cannot cause false misses.
Shadow payload sizes cannot exceed the corresponding texture storage; vector
capacity may retain allocation growth. Pool entry and dimension limits bound
this additional host memory, which is not included in the GPU pool counter.

The preceding packed-decoder comparison measured 49.559 ms elapsed / 44.980 ms
emulation-thread CPU / 48.080 ms process CPU for indexed floats, versus
40.840 / 36.273 / 37.992 ms for packed bytes. Thread CPU includes renderer and
GL driver work as well as ARM interpretation; these are not GPU-utilization
measurements or a sampled call graph. This motivates testing fewer driver uploads.

An initial resident-input comparison was rejected: the user was pressing A,
and the two runs reached different dialogue/camera moments. Its apparent speed
improvement is not a matched result. Benchmarks now use explicit scripted input
and suppress skin game inputs while measuring. The menu remains available, and
normal touch controls return when normal play is relaunched.

For deterministic advancing-scene comparisons, use
`tools/benchmark_gpu_inputs.py --press-a-frames 300,600,900 --frames 1800
--host-cpu-timing --screenshots` with packed 80 MiB configurations differing only
in `reuse`. Each A press lasts six emulated refreshes. Compare draw/vertex counts,
engine fingerprints, final pixels, audio status, memory and thermal state before
selecting a default. Never count an FMV or mismatched camera as the same workload.

Engine changes still invalidate old build-specific checkpoints. The diagnostic
`CARA_PROFILE_SAVE_FRAME` can capture a fresh compatible checkpoint automatically;
`CARA_TEST_HOLD_START_FRAME` holds Start for 120 refreshes. Both default off.
For this build, a boot run with A at 300/600/900 and Start at 1200 first captured
at frame 2400; a second run from that intermediate checkpoint with the same
schedule reached the rendered opening and captured again at 2400. Verify the
actual screenshot and checkpoint file before timing. Do not bypass compatibility
checks or publish the private checkpoint.

The isolated, scripted 1,800-refresh comparison (first 300 excluded, sound on,
100% guest CPU) matched all draw/vertex counts and final full RGB pixels:

| Path | Elapsed per refresh | Upload | CPU comparison/copy | Emulation-thread CPU |
|---|---:|---:|---:|---:|
| Packed inputs, upload every use | 40.632 ms | 14.818 ms | 0 ms | 35.654 ms |
| Packed inputs, exact upload reuse | 25.278 ms | 0.416 ms | 0.536 ms | 22.408 ms |

This is 60.7% higher throughput in the measured advancing opening sequence,
not a claim of locked 60 FPS or full-game compatibility. Uploaded bytes fell from
853.65 MB to 26.38 MB per 60-refresh window (96.9% fewer). Each window averaged
44,888.2 GPU draws and 113,006,607.24 expanded vertices in both paths. Process
footprint at the end rose from 1,019,561,496 to 1,116,161,608 bytes (about 92 MiB);
thermal state remained nominal. Audio was active during both runs. CPU staging
still happens: this avoids redundant uploads, not all CPU vertex preparation.

The iOS frontend enables reuse on devices reporting at least 6 GiB physical RAM
when packed inputs are enabled. Smaller devices retain the no-shadow path until
measured. `CARA_VERTEX_UPLOAD_REUSE=0` explicitly disables it for comparisons.
The core remains opt-in through the same environment setting.

### Grass gameplay replay

The Secret Path grass scene is a separate, user-captured gameplay checkpoint,
not the opening dialogue. The private Slot 1 file was copied and verified before
restarting. An initial launch was rejected by the title check because the recent
bookmark pointed to Dark Moon; subsequent runs pin the existing Stories filename
with `--rom 'Monster Hunter Stories (USA).3ds'`.

The frontend now reapplies its selected CPU policy immediately after loading a
profiling state. Otherwise a state captured with adaptive CPU at 50% could retain
that scaling while the newly initialized HUD says 100%. The earlier opening
checkpoints were captured at 100%; this correction is required for the grass
checkpoint. Save-state compatibility checks remain unchanged.

`--circle-segments 300:600:0:1,600:900:0:-1,900:1200:0:1` scripts walking, with neutral
input between segments. Segments must be ordered, nonoverlapping and within the
run; axes must be finite and in [-1,1]. The screenshot confirms movement into
the Secret Path clearing. With first 300 refreshes excluded and sound enabled:

| Grass gameplay, 100% guest clock | Elapsed | Emulation-thread CPU | Input preparation | Upload |
|---|---:|---:|---:|---:|
| Packed inputs, upload every use | 48.480 ms | 43.686 ms | 6.357 ms | 18.486 ms |
| Packed inputs, exact upload reuse | 33.539 ms | 28.987 ms | 6.483 ms | 2.379 ms |

Both runs matched 54,913.6 GPU draws and 137,045,135.2 expanded vertices per
60-refresh window, with identical final full RGB screenshots. Reuse avoided
869.85 MB of the 1,042.57 MB upload payload per window, but movement changed more
inputs than the stationary scene. Thermal state remained nominal; both audio
reports were unmuted with last_error=0. The 44.6% throughput gain does not reach
native refresh speed. Most remaining elapsed time is still CPU work on the
emulation thread; guest_cpu_ms includes synchronous renderer/service calls and
must not be presented as pure ARM interpretation time.

The next candidate is exact-byte-validated reuse of prepared triangle/index
streams. This targets the measured preparation cost while leaving guest clock,
shader evaluation, effects and draw order intact. It is not implemented in this
measurement. Keep the grass checkpoint and the opening checkpoint separately.

### Device tooling

CoreDevice screenshot capture works without adding GPU readback to Cara:

```sh
xcrun devicectl device capture screenshot --device DEVICE --destination /private/tmp/cara-frame.png
```

Use a known screenshot to identify FMV, rendered cutscenes, dialogue waits and
controllable gameplay. Keep captures private.

After USB-C connection, Instruments discovery listed the iPad online, but both
Time Profiler and CPU Profiler recordings timed out waiting for the device to
boot. No native CPU sample trace was collected. CoreDevice process inspection,
file transfer and screenshots continued to work. Do not describe the built-in
phase timings as a sampled call graph. Recheck the transport before future native
CPU/GPU profiling and target the exact Cara PID rather than every `cara-ios`
process, since comparison apps can share the executable name.

A candidate GPU implementation is to copy stencil into a separate scratch
attachment, reconstruct its eight bits through stencil-tested color passes, and
sample/encode the depth component in a fragment shader. Validate exact bytes,
channel order, all stencil values, depth boundaries, subrectangles, scaling and
GL state restoration before enabling it. This is a proposal, not a shipped fix.

## Upstream hardware work to evaluate

| Work | Status and relevance |
|---|---|
| [Azahar #2095](https://github.com/azahar-emu/azahar/pull/2095), commit `5ddbaeae237954d1f9c1843e6cf75d8b160c2601` | Merged upstream, not ported. Fixes GPU interrupt queue handling and models completion delays from hardware measurements. Upstream specifically reports improved Dark Moon behavior without the old render-thread delay workaround. Timing estimates are experimental; compatibility improvement is not proof of an M4 FPS gain. |
| [Azahar #2318](https://github.com/azahar-emu/azahar/pull/2318), commit `c688076ac96491bd0d390fc8e6d8325fd3fb420f` | Merged upstream, not ported. LUTs, batching and SIMD for command processing; upstream reports 0.5–1 ms per frame in its workload. Measure Cara independently. |
| [Azahar #1587](https://github.com/azahar-emu/azahar/pull/1587), commit `47cd41cc58a4671147ad5f7727fc7ccb0b194826` | Adapted for Cara's RAM ownership and state lifecycle. Upstream reported small gains; Cara's vertex-heavy scene benefited more. |
| [Azahar #2376](https://github.com/azahar-emu/azahar/pull/2376) | FastInterp is already bundled. The earlier upstream comparison found no FastInterp changes beyond Cara's pinned 2127.0-rc2 source. Recheck before a future update. |
| [Azahar #2316](https://github.com/azahar-emu/azahar/pull/2316) | Closed, unmerged early-depth proposal mentioning Dark Moon. Do not treat its claimed benefit as an accepted fix or remove fragment depth writes without validating PICA depth behavior. |

Cara currently signals 3D/transfer completion synchronously in its older GSP/GPU
implementation. Porting #2095 requires a guest-time event model, queue capacity /
dropped-vblank behavior, operation timing, and serialization of pending events.
Use scheduled guest ticks rather than host sleeps. Keep an immediate-versus-timed
comparison option while testing; cover all four CPU timers and reduced guest
clocks. Preserve native peripheral timing when adapting the CPU budget.

### Prepared index-stream reuse

`CARA_VERTEX_INDEX_CACHE=1` caches assembled triangle IDs, their relative R16UI
stream, bounds and unique count. Keys include physical index address, source
count, index width, topology and nonindexed vertex offset. Every hit compares the
full current source index bytes. Vertex attributes remain live, and transformed
shader output is never cached. Changed bytes invalidate immediately; hash lookup
is only for metadata and collisions still compare complete keys and bytes.

An LRU limits retained vector capacities to 32 MiB and 2,048 entries, with bounded
metadata overhead. Cache rejection preserves the uncached input vector. Native
checks cover changed bytes at the same address, changed metadata, shorter input,
all 65,536 u16 values, unrepresentable ranges, capacity accounting and eviction.
The renderer validates the source range and uses unaligned-safe u16 reads.

In the new-engine opening checkpoint (`0b3ecec92f2f6b8b083811fff67f56d5b88b8d3d5be14e1fb890304fbb8184a3`),
100% guest CPU and sound on, the 1,200-refresh comparison excluding the first 300
matched draw/vertex counts, transfer bytes and final full RGB pixels:

| Prepared index cache | Elapsed | Input preparation | Emulation-thread CPU |
|---|---:|---:|---:|
| Off, resident uploads retained | 26.505 ms | 6.748 ms | 22.939 ms |
| On | 19.494 ms | 0.709 ms | 16.928 ms |

The measured 36.0% throughput increase uses about 2.57 MiB of retained index data
in this scene. The warm window has 100% index-cache hits. Clock, raster, 22,000
ARM/Thumb differential cases, and old/New3DS save-state checks passed.

A new compatible Secret Path checkpoint was recreated automatically through the
opening prompts. The user-captured old-engine Slot 1 file remains backed up;
compatibility checks were not bypassed. Walking uses the same 300..600 forward,
600..900 backward, 900..1200 forward schedule, 100% guest clock and audible output:

| Prepared index cache, walking through grass | Elapsed | Input preparation | Emulation-thread CPU |
|---|---:|---:|---:|
| Off, resident uploads retained | 33.634 ms | 6.777 ms | 29.119 ms |
| On | 26.877 ms | 0.779 ms | 23.236 ms |

This is 25.1% higher throughput. Both paths match draw/vertex counts, uploaded
bytes and final full RGB pixels. The new checkpoint differs from the earlier
user-captured checkpoint, so compare this on/off pair rather than treating the
older grass timings as its baseline. Cache hit rate is about 99.94%, with about
3 MiB retained. Both audio reports are unmuted with no reported output error;
thermal state remained nominal. This is still below native refresh speed.

The iOS frontend enables the cache with packed inputs on devices reporting at
least 6 GiB physical RAM; an explicit `CARA_VERTEX_INDEX_CACHE=0` selects the
uncached path. The core remains opt-in. Retain the bounded fallback and verify
future dynamic-index workloads; do not extrapolate these hit rates to every game.

## Architectural prior art

Prioritize submission overhead and repeated vertex work, alongside a CPU polling
investigation. These are candidates with different correctness and measurement
requirements, not transferable performance multipliers:

- [PPSSPP graphics settings](https://www.ppsspp.org/docs/settings/graphics/)
  describes command buffering for CPU/GPU overlap and CPU skinning that can make
  draw combining easier. Combine only draws with equivalent shader, uniforms,
  textures, target, viewport, depth/stencil/blend behavior and primitive order;
  guest reads/writes and surface ownership transitions must flush pending work.
  Measure total frame time and latency, not merely fewer API calls.
- The same PPSSPP page records removal of its old vertex cache in 1.17: optimized
  decoding made its benefit small or negative, alongside graphics bugs. Cara's
  upload reuse is separately measured and compares exact bytes. The new index
  experiment compares source index bytes and metadata, retains no transformed
  outputs, and must include comparison cost and moving-scene misses in results.
- [On-the-fly Vertex Reuse](https://arxiv.org/abs/1805.08893) investigates local
  batching and reuse in parallel GPU geometry pipelines. Cara already avoids
  duplicate input uploads, but its expanded triangle shader still executes the
  PICA program repeatedly, including quaternion-reference vertices. Prototype
  reuse within a draw with all program/uniform inputs fixed; preserve PICA
  rounding, clipping, quaternion orientation and output packing. Reported paper
  gains are not Cara forecasts. Extra passes, storage and submissions may erase
  the benefit on a CPU-bound GLES path. The tested iPad exposes four GLES draw
  buffers/color attachments, so a single 22-float output pass cannot simply use
  six RGBA attachments.
- [Dolphin's idle-skipping history](https://dolphin-emu.org/blog/2019/05/07/dolphin-progress-report-february-march-april-2019/)
  motivates detecting guest polling loops, and also records false-positive bugs
  in older detection. Cara already idles a core when its kernel has no runnable
  thread. Repeated PCs in FastInterp alone do not establish an idle loop. First
  measure block/tick concentration and classify loads, stores, flags, MMIO side
  effects, interrupt masking, other cores and the earliest wake event. Any skip
  must preserve those effects and scheduler deadlines; do not add blanket busy-
  loop suppression or infer an ARM pattern from a PowerPC implementation.
- Dolphin's actual GPU texture decoder is in
  [TextureCacheBase::DecodeTextureOnGPU](https://github.com/dolphin-emu/dolphin/blob/master/Source/Core/VideoCommon/TextureCacheBase.cpp),
  using uploaded tiled data/palettes and compute, with a CPU fallback. Its
  VertexManager supplies upload buffers. Cara needs format-specific exact-byte
  tests and transfer/dispatch accounting before extending this beyond vertices.
- [Dolphin ubershaders](https://dolphin-emu.org/blog/2017/07/30/ubershaders/)
  address specialized-shader compilation stutter. That is useful for first-use
  stalls, but the measured warm grass replay has negligible compilation cost;
  it does not explain this sustained slowdown.

## Next experiments

1. Profile Stories in advancing 3D scenes and controllable gameplay; distinguish CPU vertex execution,
   attribute staging, format conversion, surface downloads, shader first use and
   ordinary command submission. Do not extrapolate Dark Moon's profile.
2. Test a GLES3 D24S8-to-RGBA8 GPU path with an original ROM-free byte oracle,
   then compare the same gameplay scene with it disabled and enabled.
3. Evaluate the upstream completion-timing/interrupt-queue model for Dark Moon,
   separately from conversion and clock policy changes.
4. Evaluate command-list batching using original command fixtures before a game
   comparison.
5. Prototype GPU decoding of original vertex bytes and indices to reduce the
   remaining CPU float expansion and upload volume. Retain a bounded, correct
   fallback for unsupported layouts; test signed formats, default attributes,
   duplicate register mappings, index limits and quaternion alignment.
6. Trace why individual surfaces cross to RAM. Avoid unnecessary transfers only
   when ownership/coherence proves the guest does not need their bytes. Never
   substitute stale data, drop depth/stencil contents or hide conversion failures.

Open questions: exact Stories conversion cost; whether completion timing changes
its workload; total GPU execution time versus CPU-driver stalls; M4 thermal and
memory behavior during sustained gameplay; and which costs remain at a fixed
100% guest CPU clock. Record negative experiments too.

## iPad persistent shader-cache capability (2026-11-12)

The iOS frontend still sets `use_shader_cache = false`. The upstream cache
contains program binaries, generated GLSL and shader-reference tables; simply
enabling it would use the old per-title format without Cara engine/driver
identity and save only during renderer destruction.

A physical M4 iPad GLES3 probe returned `GL_NUM_PROGRAM_BINARY_FORMATS = 0`.
The GPU fixture suite passed in that same run. This device/context cannot
export/reload program binaries through GLES; Android binaries cannot solve that.
The probe was a temporary frontend diagnostic on engine commit `742b539`,
with unchanged engine fingerprint and the normal final build restored afterward.
Reproduce on a current EAGL context with:

```cpp
GLint formats = 0;
glGetIntegerv(GL_NUM_PROGRAM_BINARY_FORMATS, &formats);
```

A future disk cache can retain Cara-generated source plus valid program-pair
references and prewarm them before gameplay. It must key by engine/layout and
renderer identity, bound and validate reads, write atomically, and persist before
iOS suspension rather than depending on a clean shutdown. This moves compile
work to loading; it does not eliminate compilation or explain the measured warm
grass slowdown. No persistent shader cache has been enabled in this change.


## GPU surface aliases and submission experiments (2026-11-12)

Dark Moon's opening repeatedly views the same RGBA8 bytes with different tiling
and stride. The source is a native-resolution 256×416 tiled surface at
`0x18000000`; the requested linear view is 128×384 at `0x18004000`. Normal cache
copy matching rejects the layout mismatch, and iOS has no applicable format
reinterpreter. The fallback downloaded 196,608 bytes twice per refresh before
uploading them again. A separate diagnostic `glFinish` probe attributed most of
that readback time to waiting for GPU completion, rather than copying the bytes.
That probe changes synchronization and is not a performance-comparison run.

The new GLES remapper computes the source texel from each destination texel's
physical guest byte address, including Morton order and the GL vertical flip.
It keeps eligible RGBA8 aliases on the GPU. Eligibility requires native scale,
dense rows, distinct textures, complete source containment and valid source bytes;
unsupported layouts and formats use the original fallback. Dirty ownership stays
with the authoritative source, and ordinary CPU/GPU writes invalidate aliases.
It neither substitutes stale pixels nor skips guest-visible memory writes.

Matched M4 iPad replay, 1,200 refreshes with the first 300 excluded, audible output,
FastInterp and 100% guest clock throughout:

| Dark Moon opening | Mean refresh time | Emulation-thread CPU | Downloads per 60 refreshes |
|---|---:|---:|---:|
| Existing path | 27.096 ms | 14.040 ms | 120 |
| GPU alias remap | 14.531 ms | 12.664 ms | 0 |
| Remap plus unchanged-uniform reuse and quaternion-only reference shader | 14.225 ms | 12.625 ms | 0 |
| Existing path, repeated after candidates | 27.430 ms | 14.195 ms | 120 |

The isolated remap improves throughput by 86.5% in this scene. Draw/vertex counts
and final raw 400×480 RGBA bytes match exactly. Raw framebuffer capture happens
after the measured run, before renderer destruction, avoiding UIKit/display color
conversion. This is a refresh-time result, not a claim that every game or scene
runs at 60 rendered frames per second. The remap run still exceeded the native
refresh budget in 72 of 900 measured refreshes; the uniform/reference variant did
so in 34 of 900. Thermal state remained nominal.

The on-device coherence suite covers all four tiled/linear layout pairs, the
observed nonzero byte offset, partial rectangles and unchanged neighbors, CPU
writes rejecting stale sources, and GPU writes invalidating a previously valid
alias. Generated original bytes are the reference; CPU RAM and staging buffers
are poisoned so an accidental old-data/readback path cannot pass. The same suite
round-trips every 16-bit value in RGB565, RGB5A1 and RGBA4 through GPU storage in
both layouts. Portable GLES color readback now uses RGBA/unsigned-byte plus exact
repacking for formats whose requested read pair is not guaranteed.

A lit transformed-vertex experiment was correct but slower: 27.041→33.025 ms
with identical workload and pixels. It stays disabled. GLES3 requires an extra
transform-feedback-to-texture transfer for this prototype's per-triangle output
lookup; a future Metal buffer path can test reuse without that transfer. Reducing
state calls, implicit buffer flushes and RAM bursts did not establish a reliable
scene-level win in the first sweep. They remain diagnostic options rather than
assumed improvements.


The optional FastInterp SIMD handlers combine independent scalar VMUL/VMLA work
inside precompiled ARM64 code. They do not emit executable instructions at runtime.
Fusion runs after decoding and retains every original slot, block boundary and
chain limit. An earlier prototype shortened decoded blocks and changed scheduler
return points despite matching instruction results; a mixed-budget trace test now
requires identical PC, registers, ticks, block ranges and execution counts.
Native tests cover floating-point rounding/flush/default-NaN modes, exceptional
values, operand dependencies, code invalidation, page crossings and tracked-memory
fallbacks. SIMD modes remain opt-in pending matched iPad game results.

The resident-block census found ordinary scans, copies and matrix/quaternion work,
not a proven interrupt-polling loop. Cara already advances idle cores to the next
scheduled event when no guest thread is runnable. No speculative idle-loop skipping
has been introduced. Resident execution counts are not statistical CPU time samples;
`tools/profile_cpu_stacks.py` provides a separate Instruments attach/export path.

## Uniform reuse and interpreter code layout (2026-11-12)

A new matched Stories grass replay used the shipping 80 MiB upload banks,
prepared indices, resident input reuse, native scale, audible output and 100%
guest clock. Each run used 1,200 refreshes with the first 300 excluded.

| Configuration | Mean refresh time |
|---|---:|
| Baseline, first / middle / last | 27.361 / 26.357 / 27.421 ms |
| Uniform reuse | 25.102 ms |
| Uniform reuse, independent repeats | 25.258 / 25.327 ms |
| Repeated baseline | 27.472 ms |
| State reuse alone | 27.142 ms |
| Quaternion reference slice alone | 27.462 ms |
| Packed fetch reuse alone | 27.155 ms |
| Combined graphics options, first / repeat | 24.672 / 24.849 ms |

Every completed configuration matched final raw framebuffer bytes and draw/vertex
counts. Uniform reuse is the clear isolated gain, approximately 8–9% higher
throughput against the repeated baseline. The small additional combined gain does
not justify enabling all experimental shader paths. Only uniform reuse becomes a
new iOS default; explicit `CARA_VS_UNIFORM_REUSE=0` retains the comparison path.

The cache compares meaningful boolean/integer/float fields exactly, including
floating-point bit patterns, and is invalidated when stream storage wraps. A
physical-iPad oracle now exercises production uploads and indexed GPU buffer
readback: unchanged values, individual mutations, signed zero, distinct NaNs,
fragment/light independence, accelerated wrap, and nonaccelerated wrap followed by
accelerated recovery. Run it before guest execution with
`CARA_UNIFORM_SELF_TEST=1`; `uniform-reuse-self-test.json` records the result.
The oracle restores guest inputs and forces subsequent blocks dirty.

Uniform-only `glBufferSubData` staging passed byte/range tests but caused severe
synchronous upload stalls in a diagnostic scene capture. It was rejected and
removed from the selected engine. Existing unsynchronized mapping remains.

An independent compiler experiment isolated ThinLTO removal from LLVM dispatch
tail merging. The interpreter object was confirmed native when testing the
machine-code flag. Normal ThinLTO had 159 indirect dispatch sites in a 42,084-byte
function; no-LTO had 158 sites / 41,896 bytes; no-tail-merge had 540 sites / 56,220
bytes. This changed code layout without emitting runtime code. Device controls:

| Compiler configuration | Baseline / uniform reuse |
|---|---:|
| No-LTO control | 26.552 / 25.110 ms |
| No-LTO plus no-tail-merge | 27.091 / 25.272 ms |

Outputs matched, and native instruction/timing tests passed, but no gain justified
promotion. Both compiler controls default off; normal ThinLTO remains selected.
Compiler-only comparisons retain an ABI-compatible checkpoint and preserve each
executable's SHA/UUID separately, since a source fingerprint alone does not
identify compiler switches.

Phase diagnostics now sample thread CPU and wall time for draw submission,
texture orphan/subimage upload, stream map/unmap and complete uniform upload.
`tools/summarize_phase_cpu.py` reports raw totals, sample counts and clock failures;
ratios use sums across complete windows. Off-CPU time includes blocking and host
scheduling and must not be labelled GPU execution time. These sampled diagnostic
runs are separate from uninstrumented speed comparisons.


The exact committed uniform-reuse build (`f96dd2a`) was rechecked on the same
Stories walking route at 100% guest clock with audio: 26.916 ms/refresh disabled
versus 25.330 enabled, or 6.3% higher throughput. These are display refreshes,
not unique game frames. The pair matched draw/vertex work and its final raw frame;
intermediate frames were not all compared. Luigi's opening cross-check measured
14.569 versus 14.337 ms/refresh with the same final-frame/workload checks.
All three GitHub jobs passed for that commit in run `43294787817`.


A default-off packed-input PBO experiment passed exact integer-byte readback on
the iPad across two buffer orphans, but was rejected on Stories. An 8 MiB
unsynchronized/orphaned unpack ring measured 26.010 ms/refresh versus 25.170 and
25.353 for surrounding CPU-pointer baselines, at 100% guest clock with audio.
All three runs matched workload and final raw pixels. Staging added a memcpy
and map/unmap; the data does not show an overall benefit. The production patch
was removed. Private measurements: `profiles/input-pbo/comparison`.

Two further interpreter dispatch experiments preserve real guest work:
`CARA_FASTINTERP_ADD_CMP_IMM=1` combines ADD immediate with an already decoded
immediate CMP/conditional branch, and `CARA_FASTINTERP_VCMP_VMRS=1` combines an
unconditional single-precision compare with its APSR flag transfer. Both are
initially disabled. They retain the original decoded slots, source ranges, block
limits and timer/chaining quantum, with summed canonical ticks. They do not skip
loop iterations. Native independent bit/arithmetic oracles and enabled/disabled
timer traces pass, including rotated immediates, overflow, NaNs, signed zero,
register aliases and block boundaries. Device speed remains to be measured;
resident block counts identify candidates but are not CPU-time shares.

Two bounded LLDB stack trials produced zero usable snapshots. Even a persistent
interactive CLI never completed the native attachment; it warned about a missing
on-disk device shared cache. Host Xcode/SDK 27.2 versus cached iPadOS 27.2.1 metadata
is a diagnostic lead, not an established cause. No stack percentages are reported.
The interactive candidate remains private; no additional debugger retries are
part of these matched speed comparisons.


The first paired-fusion iPad sweep found no meaningful Stories improvement:
25.246 ms/refresh baseline, 25.190 ADD/CMP, 25.258 VCMP/VMRS, 25.283 combined,
and 25.213 final baseline. All matched workload and final raw pixels at 100%
guest CPU with audio. Both remain disabled. The ADD handler was subsequently
simplified to read the two retained decoded slots directly, avoiding a runtime
rotate and redundant instruction reread; independent ADD and dead-flag ADD.S
oracles and timer traces pass. Its small native synthetic improvement is not a
game-speed claim.

Normal play has a persisted `maximumSpeedPercent` preference, now default 100,
with a frame-pacing policy independent of guest CPU underclocking. It counts all
advanced vblanks per frontend iteration and discards overdue pacing debt, so slow
frames or resume do not create catch-up bursts. Pause, load, counter reset and
speed changes rebaseline the schedule. Uncapped profiling remains explicit.
The pure policy has ROM-free deterministic tests; physical paced-run validation
is recorded separately from unpaced engine throughput.


Stories stopped during an automatic opening checkpoint at frame 600 with result
12: `Save-state service ns:s: unregistered class`. Normal capped play continued
past this point. The save traversal can reach nested kernel/service objects,
so the service label alone does not identify the missing type. ROM-free active
APT and retained NS sessions serialize correctly. Bundled Boost now includes
the failing dynamic type in this error; no speculative duplicate export was
added. A failed profiling checkpoint writes a failed receipt and no longer ends
emulation. Capture/replay reports include the actual ROM filename and tools reject
another game's reports, avoiding mislabelled evidence if a game is changed.

Further default-off diagnostics measure ordered (source vertex, triangle-first
vertex) locality for lit indexed rendering using LRU16/32 models. These are
models of potential vertex-shader work, not GPU execution measurements. A
source-only compiler switch, `CARA_FASTINTERP_PIN_PAGE_TABLE`, constrains the
ARM64 page-table base to x28 at dispatch; native memory-copy gains and larger
executor code size require a matched physical-device comparison before promotion.


The opening-state failure was identified on the iPad as
`FileSys::FixSizeDiskFile`, the fixed-size external-save-data backend. It now
exports and serializes its DiskFile base plus cached fixed size. A ROM-free test
using public ExtSaveData factory/archive APIs verifies polymorphic restore,
independent descriptor reopen, offsets, bounded writes including overflowing
lengths, resize refusal, flush and exact host bytes. The original fixture
reproduces the same missing-type error before the fix. No state-header guard
was relaxed.

An opt-in lit ordered-pair renderer (`CARA_GPU_LIT_PAIR_REUSE=1`) is prepared for
target validation. It caches (source, triangle-first source) records and exact
triangle-order elements, uses a separate RG16UI/EBO storage class, and selects
only modeled LRU32 savings of at least 25%. It preserves draw order and remains
off by default. Shared upload-bank dimensions prevent mismatched pool/use
arrays; native bounds/reclamation tests run against that same helper, including
all 70 classes and class 69. ASan/UBSan checks passed locally. Finite raster and
special-value GPU equivalence tests must pass before any speed result can be
accepted; modeled shader reuse is not a measured gain.


On the iPad, the fixed boot checkpoint saved at frame 600 and reloaded through
another 1,200 refreshes. Explicit lit-pair GPU fixtures then found a test-only
invalid indexed sampler query; using the active texture unit's GLES sampler
query fixed it. Enabled finite/interpreter, indexed raster and exact special
quaternion fixtures now pass, as do surface-coherence and uniform-reuse checks.

Correctness did not establish a speed gain. With the same grass checkpoint,
100% guest CPU and audio, lit-pair rendering measured 28.005 ms/refresh versus
25.068 and 25.321 baselines at 80 MiB/bank. All work and final pixels matched.
The new path filled the three-bank limit and incurred orphan allocations.
112/128 MiB removed those fallbacks but still measured 26.089/26.032 versus
24.713/25.186 baselines. Existing-path 80/128 MiB counters were identical through
all 20 windows, so the small baseline timing difference does not justify a
capacity change. Keep the existing 80 MiB selection and lit-pair mode disabled.

The page-table x28 compiler variant likewise had no stable game gain:
unpinned/pinned/unpinned measured 24.799/25.177/25.289 ms with identical checkpoint,
work and final pixels. Native scalar-copy gains do not generalize to this route.
A public iOS worker-QoS experiment successfully changed requested class21 to33
(return0), but default/interactive/default measured 24.645/25.200/25.165 ms.
Requested QoS does not identify the physical core. Both experiments stayed off
after that sweep.

Further diagnostic scopes partition emulation-thread CPU time exclusively among
RunLoop other work, CPU execution including memory, SVC/HLE, GPU command processing
and scheduled DSP HLE ticks. Nested GPU work subtracts from its SVC/CPU parents;
audio-queue callback CPU is outside these categories. These are CPU timings, not
hardware GPU execution. Raw counts, clock failures/overflow and a clock-read cost
calibration accompany the data. Diagnostics are opt-in and their frame times
must not be used as uninstrumented performance results.


The exclusive Stories grass capture at full guest clock and audio partitions
23.38 ms/refresh of RunLoop CPU into 12.03 ms CPU execution/memory and 11.08 ms
graphics-command CPU, with 0.10 ms SVC and 0.03 ms scheduled DSP work. Coverage
was 99.77% of thread CPU; no clock failures/overflow occurred. Clock-read cost
was estimated at 0.126 ms/refresh. The matched categories-off baseline was
25.252 ms/refresh wall time; diagnostic pixels and workload matched. These are
CPU measurements, not GPU execution timings.

Two independent default-off experiments now target that split.
`CARA_RENDER_BOOKKEEPING_REUSE` memoizes repeated pure format lookups within one
validation call, preserving format mutations and warning order. Optional
`CARA_RENDER_BOOKKEEPING_PROFILE` separates framebuffer/texture acquisition,
shader setup and dirty-region invalidation; reinterpretation timing is nested
and must not be added twice. `CARA_FASTINTERP_CONTIGUOUS_TRANSFERS` uses exact
16/32-byte copies for decoded contiguous register groups wholly within mapped
RAM, retaining existing PC/writeback and fallback behavior. Target comparisons
must use one binary and one newly compatible checkpoint, with independent
controls and identical rendered output before any default is changed.

The first same-build grass sweep measured 25.187/25.448/25.424/25.467/25.464
ms/refresh for baseline, lookup reuse, baseline, contiguous transfers and baseline.
All final pixels and workloads matched. Neither candidate demonstrated a gain.
Lookup reuse avoided about 87 searches per refresh; its baseline counters were
not enabled, so zero baseline counts do not establish absence of work. The bulk
transfer path handled about 19,977 transfers and 319,630 bytes per refresh.
Native copy-loop gains did not translate to this first game measurement.

A separate narrow diagnostic measured texture acquisition at 2.016 ms/refresh,
framebuffer acquisition at 0.170, shader setup at 0.064 and dirty invalidation at
0.220. Reinterpretation checks were 0.063 ms nested inside acquisition. Total
StateApply was about 0.22 ms, limiting the value of skipping an otherwise-empty
mipmap restore. These are instrumented wall timings, with overlapping nested
phases; do not sum them as exclusive CPU totals. Follow-up work resolves the
memory experiment at decode time and investigates safely reusing exact texture
lookups, with normal validation and alias/registration guards retained.

The second renderer candidate uses an eight-entry exact-surface lookup cache.
Admission requires unique highest-scale selection; hits require matching keys,
unchanged structural generation, registered identity, live watcher and valid
requested interval. Normal validation, mip/custom handling and usage tracking
remain intact. The iPad surface, vertex and uniform oracles passed, including
no-load lookup cases. A separate grass shadow replay verified all 1,701,670
proposed hits against original selection with zero mismatches. Final pixels
matched controls byte-for-byte and all 20 windows matched 16 workload counters.

The subsequent same-binary sweep measured 25.054/25.431/25.319/25.506/25.251
ms/refresh for baseline, exact lookup cache, baseline, decode-time contiguous
transfers and baseline. Guest clock was fixed at 100%, audio enabled, and host
pacing uncapped for all runs. Pixels and workload matched. Relative to the
adjacent baseline means, lookup caching was 0.97% slower and transfers 0.88%
slower. This single bracketed sweep demonstrates no gain; it does not establish
a precise regression magnitude. Both remain default-off. A 77% shadow hit rate
and faster native copy microbenchmarks were insufficient to improve gameplay.
Shader compilation and surface download were absent in these measured windows;
remaining work needs to target the CPU command/dispatch costs with game-level
evidence rather than add more cache bookkeeping on this path.


Apple builds now decode AAC-LC mono/stereo through AudioToolbox. Original synthetic
32/44.1/48 kHz fixtures match the same host's file-decoder PCM, including fragmented
input, resets and malformed-input recovery. On iPad, Pokemon X requested 48 kHz
stereo AAC and produced nonzero PCM with zero reported decoding errors; music
continued after a fresh-build save/load test, and the user confirmed hearing it.
The previous Apple build selected NullDecoder for these requests.

Normal pacing and Accuracy now default to 100% speed; Accuracy also fixes guest
CPU at 100%. Audio stretching defaults off but remains optional. Sustained 105%
emulation with stretching off overproduces samples for the fixed-rate audio FIFO,
whose full-buffer losses are not represented by underrun counts. With stretching
on, the tempo adjustment can affect music even without underruns. Explicit higher
speed limits remain available in Advanced. These defaults do not guarantee
artifact-free audio in scenes that cannot maintain real time.

## M4 Dark Moon opening, native Metal, November 20, 2026

The reference replay starts from a genuine Luigi's Mansion: Dark Moon
checkpoint and exercises 1,370 guest refreshes through the intro and a later
transition. It does not establish full Front Yard Gate coverage. Each comparison
uses FastInterp with guest CPU fixed at 100%, audio enabled, and normal pacing.
The native Metal runs create no EAGL context. The target is approximately 16.7 ms
per guest refresh throughout the replay, with both LCD outputs preserved.

### Renderer work already removed

| Configuration | Whole replay | Opening, refreshes 121–1140 | Final 170 refreshes |
| --- | ---: | ---: | ---: |
| Original Metal, detailed profiling | 54.51 ms | 58.92 ms | 21.10 ms |
| Metal with exact texture and fill reuse, detailed profiling | 20.75 ms | 20.35 ms | 17.07 ms |
| Metal with the same reuse, detailed tracing off | 20.52 ms | 20.13 ms | 16.89 ms |
| Matched GLES, detailed tracing off | 16.83 ms | 16.73 ms | 16.75 ms |

The texture path retains decoded levels for exact backing bytes and obeys the
existing GPU ownership checks. Reuse reduced mip-chain builds from 230,361 to
80. The completed-fill cache reused 21,850 of 21,856 GPU fills and still
published every guest write with its own ordered ownership range. Both LCDs and
terminal Metal metadata matched their respective controls byte for byte. Guest
and per-core ticks and PICA work counters matched in all windows.

Compatible-copy batching saved zero submissions in this scene. Letting the
consumer bind the exact color export directly removed 3,340 staging blits without
a measurable speed benefit. All 2,732 synchronous exports in that transfer
profile came from depth/stencil, taking 0.55 ms per refresh in the control.
Further GPU chaining needs to keep the depth-conversion error check and guest
visibility ordering.

[Renderer replay evidence](/private/tmp/cara-m4-luigi-texture-cache-1119-86/PROFILE.md) ·
[Transfer experiment](/private/tmp/cara-m4-luigi-texture-cache-1119-87/DECISION.md)

### Shader translation reuse across launches

Private 1119.89 caches translated Metal source and its binding metadata. The
first run records the exact shader pairs after gameplay. On a later launch,
the cache verifies its content digest and build, OS, and raw-index policy
identity. It compares the full original GLSL pair and vertex mode before
reusing a record. A miss translates through the normal path. Metal libraries
and render pipelines still use their checked creation path on demand. No
whole-cache compile or link pass runs at startup.

| Same private build | Recording run | Cached replay |
| --- | ---: | ---: |
| Mean across 1,370 refreshes | 20.77 ms | 19.03 ms |
| Opening mean, refreshes 121–1140 | 20.36 ms | 19.19 ms |
| Final 170 mean | 16.99 ms | 16.90 ms |
| Longest refresh in the replay | 565.91 ms | 78.83 ms |
| Refresh 1182 | 360.83 ms | 36.60 ms |
| Runtime shader translations | 99 | 0 |
| Exact disk hits | 0 | 99 |

Refresh 1182 translated 12 pairs in 322.87 ms during recording. All 12 hit the
cache on replay. The local cache was 22,861,380 bytes. Guest workload matched
in every window and both terminal Metal LCDs matched byte for byte. These are
ordered runs and driver cache warmth is unknown. The translation counts and
host scopes establish where the CPU work was removed. New pairs still pay
first-use translation. The cache is opt-in in the private build.

The first private 1119.88 attempt was rejected at startup by the legacy recipe
warmup guard before the comparison checkpoint loaded. Its process was closed
and the failure receipt was retained. The corrected guard admits the explicit
MSL-only read or record mode.

[Matched MSL replay](/private/tmp/cara-m4-luigi-msl-cache-1119-89/ACTUAL-REPORT.json) ·
[Startup guard failure](/private/tmp/cara-m4-luigi-msl-cache-1119-88/gate-msl-record/RESULT.json) ·
[Reviewed source patch](/private/tmp/cara-m4-luigi-msl-cache-1119-89/shader-cache.patch)

### Remaining FastInterp and renderer costs

In the detailed opening window before translation-cache activation, Metal used
8.00 ms of emulation-thread CPU for PICA command handling against 3.61 ms on
GLES. The CPU execution and memory category was 4.72 ms on Metal and 4.37 ms on
GLES. Metal additionally spent 3.43 ms of elapsed time waiting behind submitted
draws. CPU time and queue waits can overlap. This profile does not establish
how much of the shader-cache replay's remaining wall time is recoverable from
either bucket.

Retained M1 stack samples identified ExecuteBlock as hot. Representative
instructions suggest ordinary mapped loads, with no reliable per-instruction
cost breakdown. The guarded shifted-index LDR handler
passed its exact CPU, memory, and timer checks, with no reproducible speedup
in the mixed-handler tests. Its option remains off. No new FastInterp core
change was selected from the M4 renderer comparison.

[FastInterp research](/private/tmp/cara-fastinterp-74-research-20261118/REPORT.md) ·
[Shifted-index LDR result](/private/tmp/cara-fastinterp-ldr-lsl-20261118/REPORT.md)

The private 1119.90 index-scan experiment used a width-sized bitset for the
8-bit and 16-bit paths and counted distinct indices in the existing scan.
It preserved all 598,500 draw preparations, matching pixels and guest work.
Vertex-input elapsed time fell from 1.665 to 1.596 ms per refresh, while whole
replay time was 20.796 versus 20.789 ms and process CPU was 19.128 versus
19.294 ms. This did not justify enabling the option. The older GLES prepared
index cache achieved a larger improvement by reusing exact results across
draws. Native Metal currently reuses the uploaded resource after capture.
That does not eliminate the CPU scan that precedes upload reuse.

[Metal index-scan comparison](/private/tmp/cara-m4-luigi-input-scan-1119-90/ACTUAL-REPORT.json)

### Apple CPU scheduling

Public QoS APIs express latency and priority to the scheduler. They influence
performance-core and efficiency-core placement while the system retains
placement control. Cara's existing iPad probe sets the emulation worker to
user-interactive QoS. It successfully changed class 21 to 33 in the earlier
ordered sweep, and the default/interactive/default comparison measured
24.645/25.200/25.165 ms per refresh. That result did not establish a speed
benefit. The setting stayed off after that sweep. Keep the throughput-critical
producer out of the path of any low-priority task it must wait on.

[Apple game scheduling guidance](https://developer.apple.com/videos/play/tech-talks/110147/) ·
[Apple guidance on scheduling CPU work](https://developer.apple.com/documentation/xcode/scheduling-cpu-work-efficiently)

### Reusing native Metal index analysis

Private 1119.91 reused the first, last and distinct index results after
reading the authoritative input and comparing its full active byte range.
The bounded cache is keyed by guest address, count, and index width. The
existing index bytes, vertex attributes, draw order and GPU work stay in the
renderer path. Both controls hit the translated shader cache 99 times.

| Warm Metal | Reuse off | Reuse on |
| --- | ---: | ---: |
| Mean across the replay | 18.95 ms | 18.66 ms |
| Opening mean | 19.10 ms | 18.74 ms |
| Final 170 mean | 17.00 ms | 17.15 ms |
| Vertex input preparation elapsed scope | 1.67 ms | 1.07 ms |
| Process CPU across threads | 17.55 ms | 16.76 ms |
| Exact index-reuse hits | 0 | 420,253 |

The two runs preserved guest work and both terminal Metal LCDs. The opening
improved in this pair and the final stretch did not. The observed renderer
CPU improvement supports carrying the option into the next private test.
The arm order and uncalibrated instrumentation limit small elapsed-time
claims. Installation initially paused because the private process appeared
during the post-install check. Verification resumed on the existing install
after that exact process closed. Documents were preserved.

[Index reuse comparison](/private/tmp/cara-m4-luigi-index-memo-1119-91/ACTUAL-REPORT.json)

### Loading the translated cache off the draw thread

Private 1119.92 starts one background worker before checkpoint loading.
The worker reads, hashes, and parses the bounded MSL archive and returns
immutable records. It has no access to guest state, Metal pipeline selection,
or draw submission. The renderer takes the result when the first cached pair
is requested. Both comparison arms have index-result reuse enabled and report
99 exact MSL hits with zero runtime translations.

| Warm Metal | Load on demand | Load on background worker |
| --- | ---: | ---: |
| One-time render-thread archive load or wait | 14.540 ms | 0.003 ms |
| Longest refresh, in the first 60-refresh window | 88.84 ms | 76.21 ms |
| Mean across the replay | 18.70 ms | 18.67 ms |
| Opening mean | 18.79 ms | 18.74 ms |
| Final 170 mean | 16.83 ms | 16.81 ms |

Guest work matched per window. The final top and bottom Metal LCD images and
capture metadata matched byte for byte. This moves cache I/O and parsing off
the measured draw path. It leaves first-use shader translation on a cache miss
and demand-driven Metal library/pipeline creation in place. The pair does not
establish a steady-state throughput gain.

[Matched background load test](/private/tmp/cara-m4-luigi-msl-async-1119-92/ACTUAL-REPORT.json)

### FastInterp worker QoS on warmed Metal

A separate 1119.92 replay kept the texture and fill reuse, exact index analysis
cache, background shader-cache loading, and the same guest settings. Only the
emulation worker's QoS request changed. iPadOS accepted user-interactive QoS.
The worker reported class 33 after the request, from class 21, and the setter
returned 0. Neither run measured placement on a physical CPU core.

| Warm Metal | Default worker QoS | User-interactive worker QoS |
| --- | ---: | ---: |
| Mean across the replay | 18.67 ms | 18.56 ms |
| Opening mean | 18.74 ms | 18.69 ms |
| Final 170 mean | 16.81 ms | 16.88 ms |
| Longest refresh | 76.21 ms | 61.71 ms |
| Process CPU across threads | 16.91 ms | 16.93 ms |
| Opening guest CPU execution and memory | 4.76 ms | 4.78 ms |
| Opening PICA graphics-command CPU | 6.11 ms | 6.09 ms |
| Opening elapsed submission wait | 3.60 ms | 3.55 ms |

Both arms covered all 1,370 refreshes with FastInterp fixed at 100% guest CPU,
native Metal, and audio enabled. The guest and per-core tick counters, PICA work
counts, and final Metal LCD pixels and metadata matched. The ordered pair
showed a smaller maximum and a 0.11 ms improvement in the mean. This single
pair does not establish a repeatable throughput or CPU-time gain. The full
opening still exceeds 16.7 ms. User-interactive QoS is now the default request
for the iPad emulation worker. Set `CARA_WORKER_INTERACTIVE_QOS=0` to opt out.
The warmed profile keeps draw preparation and submission pressure ahead of
interpreter instruction changes as the remaining measured focus.

[Matched QoS replay](/private/tmp/cara-m4-luigi-msl-async-1119-92/QOS-REPORT.json)

Private 1119.93 verified both settings on the M4 with two 120-refresh
startup checks. With the variable unset, the worker reported class 33 and
the setter returned 0. With the variable set to 0, the worker stayed at
class 21. Both startup checks matched guest ticks, PICA command and draw
counts, and both terminal Metal screens. These checks verify the policy
and do not measure another performance delta.

[Default check](/private/tmp/cara-m4-worker-qos-default-1119-93/qos-default/RESULT.json) ·
[Opt-out check](/private/tmp/cara-m4-worker-qos-default-1119-93/qos-opt-out/RESULT.json)

### GLES carryovers and Metal submission prior art

The GLES implementation already demonstrated that exact prepared-index reuse
can drop opening input preparation from 6.748 to 0.709 ms per refresh. The
separate RGBA8 alias-remap experiment kept conversion on the GPU and removed
120 downloads per 60 refreshes, reducing that matched opening from 27.096 to
14.531 ms per refresh. Those runs predate the latest checkpoint and have
different observation settings. Their deltas cannot be added to the current
Metal budget. Metal's exact index-analysis reuse and retained texture/fill
outputs already carry over those two ideas. The current blocking exports are
depth/stencil, with their conversion error check still required.

Offline review of the warmed 1119.92 QoS arm found 460,703 published draws and
20,306 draw-group submissions across refreshes 121–1140. All 6,500 measured
submission waits were behind a draw producer, summing to 3.55 ms of elapsed
wait per refresh. The 32-draw publication array can explain at most 14,396 of
those groups as full. At least 5,910 submissions therefore held fewer than
32 draws. That bound does not identify the submit trigger or the GPU stage
that held up any particular wait.

Dolphin's Metal state tracker retires upload ranges from actual command-buffer
completion. It also adjusts its staged-upload strategy around CPU-visible
synchronization. Cara already uses owned submissions and retains dependency
checks. The next comparison should count why each draw group closes and
identify its producer when the queue blocks. Distinguish a full publication
array, an attachment/backing change, and an actual guest read or transfer
dependency. Use that evidence to keep compatible draws in the same encoder,
while preserving guest draw order, surface visibility and required
color/depth/stencil stores. A larger group limit alone cannot explain the
submissions below capacity. Earlier broad pass sharing changed pixels in
Toad Circuit, which makes per-boundary correctness important.

Panda3DS is the closest PICA-specific Metal reference for comparing shader
generation and bindings. 3dsrecomp provides a separate compute-vertex design.
Cara's earlier unique-vertex compute trial on Toad Circuit reduced redundant
transforms and opened additional render passes, with slower elapsed time.
A comparison of PICA shader work or pass lifetime is better supported here
than another generic switch to vertex compute.

- [Cara's warmed submission counters](/private/tmp/cara-m4-luigi-msl-async-1119-92/gate-qos/frame-timing.json)
- [Dolphin Metal state tracker](https://raw.githubusercontent.com/dolphin-emu/dolphin/master/Source/Core/VideoBackends/Metal/MTLStateTracker.mm)
- [Apple render encoder guidance](https://developer.apple.com/library/archive/documentation/3DDrawing/Conceptual/MTLBestPracticesGuide/RenderCommandEncoders.html)
- [Panda3DS renderer and shader notes](https://github.com/wheremyfoodat/Panda3DS/releases/tag/v0.9)
- [3dsrecomp GPU architecture](https://github.com/nathsou/3dsrecomp)
- [Cara's earlier unique-vertex comparison](/private/tmp/cara-toad-unique-vertex-20261119/STATUS.md)

### GLES tuning inventory against the current Metal replay

| GLES technique | Native Metal coverage in the warmed Luigi replay |
| --- | --- |
| Prepared index streams and packed vertex inputs | Metal expands raw indices in the vertex shader and reuses exact CPU index-analysis results. The 1119.91 pair had 420,253 hits and preserved the normal draw stream. |
| Resident vertex and index uploads | Metal retains exact byte shadows in its draw upload arena. The warmed opening recorded 915,047 reuse hits and 6,359 misses across both payload types. |
| Unchanged uniform blocks | GLES measured a gain in Stories and a smaller gain in the prior Luigi comparison. Metal's earlier byte-comparison experiment avoided about 59.5% of copied bytes and did not lower sustained upload cost. Current Luigi draw-upload cost is inclusive, so the full span cannot be attributed to uniform copies. |
| GPU-resident alias conversion and fills | Metal reuses exact texture and fill backings and queues eligible RGBA8 exports. The direct-color-export trial removed an intermediate blit without improving the whole replay. The measured synchronous fallbacks were depth/stencil. |
| Shader stage reuse and persistent source | Metal reuses stage functions and can reuse an exact translated MSL cache loaded on a worker. First-use misses and on-demand Metal object creation can still hitch. |
| Batching and overlapping upload preparation | Metal already groups compatible draws and overlaps eligible transfers. Earlier broad pass sharing changed pixels. Copy batching saved no submissions in the sampled Luigi route. Current investigation tracks actual draw-group submissions and queue pressure. |

These entries describe the controlled private Metal replay and the retained
GLES comparisons. Several options are still selected through the test
environment. Their status in the production app requires separate validation.

### Draw-group triggers and exact publication reuse

Private 1119.94 retained interactive QoS and the warmed Metal caches. Across
1,370 refreshes it submitted 26,726 draw groups. Of those, 15,209 held all
32 publication records. The caller scopes accounted for 15,108 submits in the
general draw/visibility path, 8,196 in display transfer, 2,732 in fill, and
690 in sampled attachment work. These scope counts reconcile to the total.
Full-group status and caller scope count different properties of the same
submission. The 15,108 general submissions equal the number of extra append
attempts, but the aggregate counters do not identify individual causes.

The reuse candidate publishes just one pair of ownership ranges when all
records in a ticket match the first record byte-for-byte in guest range and
backing generation. The original draw commands, coverage checks, color and
depth resources, and completion dependencies are retained. Nonmatching groups
use the existing publication loop.

| Warm Metal | Original publication | Exact reuse |
| --- | ---: | ---: |
| Whole replay | 18.505 ms | 18.538 ms |
| Opening | 18.652 ms | 18.664 ms |
| Draw ownership publication, host elapsed per refresh | 0.151 ms | 0.068 ms |
| Process CPU across threads per refresh | 16.859 ms | 16.707 ms |
| Duplicate ownership writes elided | 0 | 626,271 |

Both LCD endpoints and guest workload matched. This lowers the measured
publication cost and whole-process CPU in the ordered pair, with effectively
flat elapsed throughput. The following private submission experiment keeps
this option enabled in both arms to measure the additional queue change.

[Publication reuse and split counters](/private/tmp/cara-m4-draw-publication-1119-94/ACTUAL-REPORT.json)

### Encode the next draw group before reserving a submission slot

Private 1119.95 moved the draw producer's slot reservation from the start of
encoding to the existing commit boundary. It retains the eight-entry native
submission queue, the upload arena's independent completion checks, the
predecessor list, and the exact guest visibility rules. Both arms retained
interactive QoS, matching cached shaders, and exact publication reuse.

| Warm Metal, same build | Early reserve before | Late reserve | Early reserve after |
| --- | ---: | ---: | ---: |
| Whole replay | 18.508 ms | 18.253 ms | 18.405 ms |
| Opening, refreshes 121–1140 | 18.621 ms | 18.325 ms | 18.509 ms |
| Final 170 refreshes | 16.952 ms | 16.794 ms | 16.907 ms |
| Whole replay elapsed submission wait | 3.889 ms | 3.574 ms | 3.880 ms |
| Whole process CPU | 16.734 ms | 16.901 ms | 16.643 ms |

The candidate encoded 3,853 groups while the submission queue was full.
All three runs recorded zero upload arena waits and the same 26,726 submitted
groups and 598,500 published draws. Guest ticks, command counts, and both
terminal LCDs and capture metadata matched exactly. All private replay
processes closed. The late reserve arm finished 0.152 ms ahead of the
faster control for the whole replay and 0.184 ms ahead in the opening.
It shifts work into a previously blocked interval while increasing measured
process CPU slightly. One ordered bracket on a single scene does not
establish a general performance gain.

The opening remains about 1.66 ms per refresh above the 16.67 ms target.
Group capacity, display-transfer boundaries, and GPU draw execution now
have more direct evidence than further interpreter or copy-policy changes.
A bounded larger group or a more selective display boundary requires
another matched test with the current guest order and both LCDs preserved.

[Bracketed replay](/private/tmp/cara-m4-draw-reserve-1119-95/BRACKET-REPORT.json) ·
[Verified source patch](/private/tmp/cara-m4-draw-reserve-1119-95/renderer-draw-submission.patch)

### Draw-group capacity and the matched GLES control

Private 1119.96 ran both Metal capacities and GLES from the same newly
recorded checkpoint. All runs used FastInterp at a fixed 100% guest CPU.
Per-window guest ticks and PICA command and draw counts matched across all
three. Both terminal LCDs matched exactly between the two Metal capacities.
The GLES control completed with zero GL errors. This comparison establishes
guest workload parity across backends and pixel parity between the Metal
capacities.

| Cost per refresh | Metal 32 | Metal 64 | GLES |
| --- | ---: | ---: | ---: |
| Whole replay elapsed | 18.208 ms | 18.659 ms | 16.815 ms |
| Opening elapsed | 18.285 ms | 18.705 ms | 16.732 ms |
| Late elapsed | 16.906 ms | 17.981 ms | 16.726 ms |
| Whole replay process CPU across threads | 16.868 ms | 16.499 ms | 9.235 ms |

Wider groups reduced submissions from 26,726 to 17,923 for the same
598,500 Metal-published draws. Both runs recorded 603,060 PICA draw
requests. Total submission wait grew from 3.487 to 4.039 ms per
refresh, and the draw caller alone spent 1.736 ms waiting, up from
1.128 ms. Keep 32 for this workload. The lower process CPU at 64 did
not translate to faster gameplay.

In the opening, the measured graphics command CPU category was 6.068 ms
on Metal and 3.608 ms on GLES. FastInterp execution including guest memory
was 4.784 and 4.359 ms respectively. The SVC category also differed
(2.384 and 0.397 ms). These categories describe where the emulation
thread spent CPU time. They do not identify individual SVCs or establish
how much of that difference is recoverable. Metal's texture lookup and
decode scope includes cached lookups and can overlap other reported
scopes. GPU spans, CPU time, and elapsed queue waits must be considered
independently.

[Capacity report](/private/tmp/cara-m4-draw-width-1119-96/ACTUAL-REPORT.json) ·
[Matched GLES control](/private/tmp/cara-m4-draw-width-1119-96/GLES-COMPARISON.json)

### Cached fill completion and texture-sampling waits

Private 1119.97 published already-completed immutable fill backing without
claiming a new submission slot. It kept the predecessor snapshot and existing
checks for every command that submits GPU work. The paired runs retained all
21,850 backing hits and six misses, matched guest work per window, and matched
both terminal LCDs.

| Metal, per refresh | Existing path | Cached fill skips reservation |
| --- | ---: | ---: |
| Whole replay elapsed | 18.223 ms | 18.097 ms |
| Opening elapsed | 18.255 ms | 18.149 ms |
| Whole replay process CPU across threads | 16.865 ms | 16.874 ms |
| Total submission wait | 3.532 ms | 3.288 ms |
| Fill caller wait | 1.235 ms | <0.001 ms |
| Sampled-texture caller wait | 0.125 ms | 1.203 ms |

The fill change exercised 3,537 cached hits with a full queue. Most of the
removed wait moved to sampled textures. The ordered pair showed a small
elapsed improvement with flat process CPU. The option remains off by default.

The same replay compared 21.27 GB of guest texture source bytes across 1,370
refreshes. Its 2.146 million exact snapshot hits and zero observed keyed
snapshot byte changes make repeated source validation a candidate for further
CPU attribution. These observations cover this replay only. The existing
write-tracked residency path applies to eligible VRAM ranges. Broader reuse
requires a reliable write identity and exact invalidation for each source
range, including guest aliases, GPU publications, and save-state restores.
Keep byte validation for sources without that coverage.

[Matched fill pair and timing scopes](/private/tmp/cara-m4-fill-lease-1119-97/ACTUAL-REPORT.json) ·
[Retained Metal counters](/private/tmp/cara-m4-fill-lease-1119-97/gate-fill-lease/frame-timing.json)

### Metal FPS display

The shared iPad FPS callback was compiled inside a GLES build guard, and
the benchmark launch path supplied the HUD's blank sentinel. Private
1119.98 installs the callback for both renderers and uses the measured
game frame rate for the HUD. Emulated display refresh rate remains a
separate measurement for the speed indicator.

Both 360-refresh M4 Luigi smoke runs finished at fixed 100% guest CPU
with FastInterp and closed cleanly. The final callback reported 46.03
game FPS on Metal and 59.85 on GLES. These are HUD telemetry checks
from a short run, independent of the warmed throughput comparison.
The telemetry records the value passed to the HUD. On-screen pixels
for the HUD itself were not inspected.

[Metal FPS telemetry](/private/tmp/cara-m4-metal-fps-1119-98/fps-metal/runtime-status.json) ·
[GLES FPS telemetry](/private/tmp/cara-m4-metal-fps-1119-98/gate-gles/runtime-status.json)

### What limits warm Metal throughput in the Luigi Gate replay

The per-window profile joins five retained M4 runs by checkpoint, engine
fingerprint, and per-window guest ticks, command counts, draw requests and
screen swaps. All use fixed 100% guest CPU, FastInterp, and the original
graphics paths. There are 603,060 matching PICA draw requests in each run
and 598,500 Metal-published draws in each of the four Metal arms. The two
counts come from distinct observation points.

| Refreshes | Metal 32 elapsed | GLES elapsed | Metal minus GLES |
| --- | ---: | ---: | ---: |
| 421–540 | 16.61 ms | 16.72 ms | −0.11 ms |
| 661–900 | 20.76 ms | 16.70 ms | +4.05 ms |
| 721–840 | 21.39 ms | 16.71 ms | +4.68 ms |
| 1–1370 | 18.21 ms | 16.82 ms | +1.39 ms |

Refreshes 661–900 account for 51% of the summed elapsed gap across the replay.
The worst adjacent pair of windows, 721–840, contains 68,610 PICA draw requests
and 67,410 published Metal draws. Metal spent 4.23 ms per refresh waiting for
queue space. All 948 waits blocked on an older draw group. Fills, texture copies
and display transfers reached the wait most often. The queue records the
waiting caller and the oldest producer separately. The window made zero
shader translations, zero render pipeline creations and zero upload arena
waits. Shader compilation remains a separate first-use problem.

| CPU time on the emulation thread per refresh, 721–840 | Metal | GLES |
| --- | ---: | ---: |
| Total emulation thread | 16.26 ms | 10.32 ms |
| GPU command handling | 6.96 ms | 4.32 ms |
| FastInterp execution including guest memory | 6.09 ms | 5.38 ms |
| Guest supervisor calls (HLE/SVC) | 2.52 ms | 0.39 ms |

The CPU profile identifies where time was charged. Individual supervisor
calls and the reason for their extra CPU cost remain unresolved. The 4.23 ms
queue wait is elapsed time and must not be added to the CPU categories as a
budget or treated as time that would disappear if the queue were larger.
Retired Metal command spans also cannot identify vertex, fragment, or
attachment-store costs within the draw group.

This interval is a useful control for testing the texture-byte hypothesis.
It compared 12.12 MB per refresh, nearly the same as the 12.09 MB per refresh
in the full-speed interval at 421–540. Draw publications rose from about 335
to 562 per refresh. The texture comparison volume alone does not explain
the slowdown. In the same heavy slice, the 64-draw policy reduced groups
from 2,824 to 1,864 and moved elapsed time from 21.39 to 21.48 ms. The
cached-fill bypass moved the wait to texture sampling in its separate
same-build pair, where elapsed time was 21.05 and 21.06 ms. Neither result
justifies another queue-size or cached-fill variant.

The remaining discriminator is GPU work inside the blocking draw group.
Use this interval for sampled vertex, fragment and pass-boundary attribution
with matching draw order and LCDs, and time the costly supervisor calls
independently. Current measurements establish draw-group backpressure and
CPU overhead. They do not establish which GPU stage to rewrite.

[Five-run window profile](/private/tmp/cara-m4-luigi-window-profile-20261120/ACTUAL-REPORT.json) ·
[Profile reader](/private/tmp/cara-m4-luigi-window-profile-20261120/profile.py)

### First-use pauses and the work inside blocking draw groups

Private 1119.98 wrote per-refresh counters for 661–900 with the runtime MSL
disk cache off. The checkpoint, selected guest work and terminal composite
bytes matched the retained 1119.96 Metal run. The application completed all
1,370 refreshes. Instruments failed to finalize the combined recording, so
the numbers below come from Cara's own counters. Treat each row as an
attribution within the diagnostic run.

| Refresh | Elapsed | Shader translation | Queue wait behind a draw |
| --- | ---: | ---: | ---: |
| 709 | 347.51 ms | 315.59 ms | 1.55 ms |
| 882 | 278.49 ms | 248.82 ms | 5.19 ms |
| 891 | 46.58 ms | 27.93 ms | 0.00 ms |
| 861 | 28.11 ms | 0.00 ms | 10.61 ms |

The first two pauses were dominated by Cara's runtime source translation.
Metal stage-library creation took about 2.04 ms at refresh 709 and 0.69 ms
at refresh 882. Compiling Metal libraries earlier would leave the main
translation cost on this path. The exact translated-source cache already
has a tested warm path. A first visit with no stored translation still
needs the translator.

An earlier calibrated Metal run, 1119.61, retained cumulative GPU
stage-boundary snapshots at refreshes 600 and 840. Their difference gives
41 sampled blocking groups with a mean 0.950 ms vertex-stage interval
and a mean 0.345 ms fragment-stage interval. The 131 sampled nonblocking
groups averaged 0.529 and 0.285 ms respectively. Both LCDs matched the
older Metal control at ten checkpoints. The vertex interval includes
vertex processing and tiling, and the fragment interval includes
fragment processing and tile load/store work. The intervals may overlap.
This is a different build and checkpoint, so treat the 2.75× ratio as a
lead for where to look on the current build.

[Recovered per-refresh counters](/private/tmp/cara-m4-luigi-instruments-20261120/RECOVERED-PROFILE.json) ·
[Recovered GPU stage slice](/private/tmp/cara-m4-luigi-instruments-20261120/RETAINED-GPU-STAGE-601-840.json) ·
[Older calibrated device receipt](/Volumes/Fast/CaraBuild/cara-m4-draw-stage-profile-20261119/calibrated-profile-on-strict-1/RESULT.json)

### Guest system-call attribution

Two CPU-only Instruments attachments also failed to discover the exact
private process. Private 1119.99 instead attributes existing exclusive
thread-CPU samples to SVC IDs. It introduces no extra clock reads and
requires both the category profiler and the explicit SVC option. A
deterministic clock test covered nested graphics work, nested calls, clock
failure, reset, and the disabled path. The additional instrumentation
changed the engine fingerprint. A normal boot and replay generated the
matching save before the Metal and GLES runs.

Both M4 runs completed 1,370 refreshes at fixed 100% guest CPU with
FastInterp. The exact checkpoint, per-window guest and core ticks, PICA
work and top screen swaps matched. The SVC buckets reconcile to the existing
HLE category by both calls and CPU nanoseconds in every window.

| Range | Matching IPC calls | Metal SendSyncRequest CPU | GLES SendSyncRequest CPU | Excess per refresh |
| --- | ---: | ---: | ---: | ---: |
| 1–1370 | 64,158 | 2.373 ms/refresh | 0.386 ms/refresh | 1.987 ms |
| 421–540 | 5,613 | 2.307 ms/refresh | 0.392 ms/refresh | 1.915 ms |
| 721–840 | 5,634 | 2.515 ms/refresh | 0.373 ms/refresh | 2.142 ms |

`SendSyncRequest` accounts for effectively the entire measured HLE gap.
Identical call counts rule out extra calls to that SVC as the cause. The
scope includes synchronous service dispatch. For example, GSP receives
`TriggerCmdReqQueue` through that route and can execute memory fills,
copies and display transfers inside the request. The SVC profile does
not yet identify the costly service or command. Split synchronous requests
by service and command ID before changing locking or dispatch, and keep
the existing nested GPU command category separate. This is independent
of the older stage counters that point toward vertex processing and tiling.

[Matched SVC breakdown](/private/tmp/cara-m4-luigi-instruments-20261120/svc-build/SVC-ACTUAL-REPORT.json) ·
[Isolated timing test](/private/tmp/cara-m4-luigi-instruments-20261120/SVC-TRACKER-TEST.json)

### Retain translated shaders alongside learned Metal pipelines

The learned pipeline archive holds pipeline recipes and driver data. The
previous startup still translated the exact guest shader sources while
preparing those recipes and again as gameplay discovered the rest. Private
1119.101 adds a per-title translated-source file to the learning path under
`CARA_METAL_LEARN_MSL=1`. It keeps full shader source and mode in the
lookup, uses the same title, game hash, version and engine identity as
the existing archive, and publishes the file by atomic rename. The
optional file has a 256-pair and 40 MiB bound. Cache errors keep the
existing translation path. A new, uncached shader still translates on
first use.

Save restoration reinitializes the native renderer. The first private
build armed learning on the old renderer and finished the replay without
learning files. Moving setup after restore allowed the corrected build
to save 99 translated pairs, 22,861,380 bytes, alongside its recipes and
Metal archive. The runner waited on a log marker that did not flush. The
three completed cache files, native completion status and LCD bytes were
recovered and validated from that replay.

| M4 Luigi Gate relaunch | Learned pipeline archive | Same archive plus translated shaders |
| --- | ---: | ---: |
| Runtime translations within the replay | 95 | 0 |
| Measured translated-source hits during replay | 0 | 92 |
| Runtime translation elapsed across 1,370 refreshes | 2,480.47 ms | 0 ms |
| Longest refresh | 451.01 ms | 53.40 ms |
| Refresh 709 elapsed | 339.97 ms | 25.61 ms |
| Whole replay mean | 20.12 ms | 18.14 ms |
| Learned startup preparation elapsed | 162.37 ms | 30.20 ms |

Both runs reused identical prepared-pipeline files and the same save.
They matched guest work per window, both final LCDs and capture metadata.
FastInterp ran at fixed 100% guest CPU with audio enabled. The smaller
average includes removal of first-use pauses. The results do not
establish a warmed renderer throughput gain or a first-ever launch
improvement. This private candidate remains explicitly enabled for the
comparison.

[Cache comparison](/private/tmp/cara-m4-learn-msl-1119-101/ACTUAL-REPORT.json) ·
[Validated cold replay recovery](/private/tmp/cara-m4-learn-msl-1119-101/cold-recovered/RESULT.json)

### Current draw-stage and GSP command attribution

Private 1119.102 measured the existing synchronous request handlers
without moving their execution or changing guest completion. It also
reused the calibrated stage-boundary sampler on the current Metal
renderer. The diagnostic samples one render pass per selected command
buffer and reads its counters after normal retirement.

Both M4 cases matched the same new save, guest ticks and PICA counts.
In refreshes 721–840, the guest submitted 5,280
`gsp::Gpu::TriggerCmdReqQueue` requests on each backend. This one request
accounted for 2.499 ms of emulation-thread CPU per refresh on Metal
versus 0.348 ms on GLES. Four calls per backend were not classified.
The classified handlers account for 98.9% of `SendSyncRequest` CPU on
Metal and 93.3% on GLES in this window. The remaining unclassified
cost is too small to explain the 2.151 ms difference. The recorder
initially rejected any unclassified calls. An offline check recovered
the completed Metal run by reconciling the classified and unclassified
call counts against every SVC window. The pending GLES control used
the same count closure and was executed once.

| Current Metal group samples in 721–840 | Samples | Vertex and tiling interval | Fragment interval | Command interval |
| --- | ---: | ---: | ---: | ---: |
| Groups that blocked the queue | 36 | 0.958 ms | 0.448 ms | 1.408 ms |
| Other sampled groups | 52 | 0.196 ms | 0.095 ms | 0.358 ms |

All 88 armed samples in the window resolved. These are stage-boundary
intervals and are allowed to overlap. They support examining vertex
fetch, vertex execution and tiling ahead of fragment-only changes.
They cannot isolate shader instructions within the interval.
The costly GSP request processes multiple kinds of GX work, including
command-list submission, fills, copies and display transfers. Inspect
those command IDs inside the request before changing dispatch or
coherence. The measurements do not attribute the full elapsed queue
wait to CPU work or identify a safe way to omit any command.

[Matched GSP and GPU-stage report](/private/tmp/cara-m4-render-ownership-1119-102/ACTUAL-IPC-GPU-REPORT.json) ·
[Recovered Metal receipt](/private/tmp/cara-m4-render-ownership-1119-102/METAL-RECOVERED.json)

Private play build 1119.103 enables the translated-source cache when
Metal pipeline learning runs. An explicit `CARA_METAL_LEARN_MSL=0`
disables it for diagnosis. On the M4, both replays left the setting unset.
The initial replay learned 99 pairs and the relaunch recorded 92
measured disk hits with zero runtime translations. The longest refresh
fell from 558.49 to 53.93 ms. Guest work and both terminal LCDs matched.
This verifies the default path in the private app. The first session
still pays the translation cost, and the sustained draw and GSP costs
remain.

[Default cache verification](/private/tmp/cara-m4-play-learn-msl-1119-103/DEFAULT-GATE.json)

Private 1119.104 adds a nested scope for each GX command under
`TriggerCmdReqQueue`. The initial compile rejected an implicit scoped
enum conversion. With the explicit conversion, the private app built,
passed the no-JIT audit and was signed. Installation stopped at
preflight when both the main and private Cara apps were open on the
iPad. No GX diagnostic replay ran. The verified 1119.103 shader-cache
build remains installed.

[GX build receipt](/Volumes/Fast/CaraBuild/cara-m1-metal-compat-20261119/ios-gx-ownership-recovery-integrated-receipt/RECEIPT.json)

### GSP transfer CPU on M4

The signed 1119.104 diagnostic subsequently ran both renderers on the
same newly recorded Luigi checkpoint. It attributes CPU to each GX
command inside `TriggerCmdReqQueue`. Nested PICA execution remains
in the graphics-command category. Both runs completed at fixed 100%
guest CPU with matching guest and per-core ticks, command counts and
draw requests.

| Refreshes 721–840 | Calls per backend | Metal CPU per refresh | GLES CPU per refresh |
| --- | ---: | ---: | ---: |
| Display transfer | 1,440 | 1.240 ms | 0.159 ms |
| Texture copy | 1,200 | 1.135 ms | 0.169 ms |
| Memory fill | 1,200 | 0.118 ms | 0.018 ms |
| Submit command list bookkeeping | 1,440 | 0.004 ms | 0.004 ms |
| Rest of the GSP request | 5,280 | 0.017 ms | 0.016 ms |

Display transfers and texture copies together account for 2.047 ms
of extra Metal CPU per refresh in this slice. The costs are CPU
intervals and must be kept separate from prior elapsed queue waits.
The result narrows the follow-up to the transfer implementations.

[Matched GX report](/private/tmp/cara-m4-gx-ownership-1119-104/ACTUAL-GX-REPORT.json)

### Reuse exact Metal write-ownership entries

Private 1119.105 tests overwriting the writer in an existing map entry when
the new write owns exactly the same range. Materialization invalidation
still runs. Writes with partial overlap or with neighbouring ranges that
must join take the existing split and join path. A host-side byte ownership
model matched both versions across 2,004 cases.

| Same build, refreshes 721–840 | Original map updates | Reuse exact entries |
| --- | ---: | ---: |
| Texture-copy CPU per refresh | 1.119 ms | 0.820 ms |
| Display-transfer CPU per refresh | 1.235 ms | 1.220 ms |
| All tracked GX CPU per refresh | 2.473 ms | 2.148 ms |
| Whole process CPU per refresh | 19.818 ms | 19.510 ms |
| Elapsed per refresh | 21.461 ms | 21.370 ms |

There were 337,886 exact replacements in this slice and 3,791,069
across the full replay. Both runs matched guest work, published draw
counts and final LCD bytes. There was no shader translation in the
measured slice. The full replay elapsed mean rose from 20.181 to
20.307 ms, and submission waits grew. This shows a CPU saving in one
ordered pair. It does not establish an elapsed speedup. The closing
control stopped before launch when Cara apps reopened. Keep the option
off by default pending the repeat control.

The next texture-copy candidate binds the original GPU buffer when a
single writer owns every requested source stripe and the queue,
backing length, status and alignment checks pass. It preserves
the existing GPU copy of the requested bytes and avoids a temporary
staging buffer. Its host-side coverage oracle passed 2,009 cases.
The effect on this replay depends on actual source ownership and
remains unmeasured on the iPad.

[Exact-write replay](/private/tmp/cara-metal-exact-write-20261120/device-candidate/ACTUAL-REPORT.json) ·
[Separate stripe coverage check](/private/tmp/cara-metal-striped-source-20261120/CPU-GATE.json)

The next striped-source comparison keeps exact-write reuse enabled in both
arms. The runner checks that the operation actually executed and changes
only striped-source reuse between the two runs. Device preflight found open
Cara sessions. The signed build remains ready and the comparison has not run.

### 2026-11-20 — M1 Metal with guest CPU JIT

The private macOS host now selects Dynarmic on request and verifies the
selection on all four guest cores. The Mac host and iPad frontend both
instantiate the shared `MakeNativeMetalRenderer` implementation. Each
platform still provides its own window, app lifecycle, audio and controls,
and builds its own shader artifacts and CPU-backend configuration.

On the M1, the JIT + Metal build completed all 6,600 refreshes of the
existing Mario Kart 7 Toad Circuit route, with lap-one gameplay and its
race map visible. The elapsed time includes process startup, runtime
shader compilation, pacing and captures. A matching OpenGL run was
outside this test.

The initial Luigi boot aborted at refresh 515. The draw requested PICA's
programmable clip plane, which the shared pipeline selector explicitly
rejected. The renderer exception crossed Dynarmic-generated frames and
terminated the private process. The stack shows the renderer rejection
during guest execution, and the CPU guard confirmed all four Dynarmic
cores were active.

A shared source candidate gives generated hardware vertex stages with the
user plane enabled a distinct shader identity. Translation retains the
plane in original PICA clip space before depth remapping, supplies its
guest coefficients and emits Metal clip distance. Existing disabled-plane
shader variants keep their original source and cache identity. The M1
candidate completed the same 900-refresh Luigi boot, including the
previous rejection point. This covers the boot route, with independent
clip-edge pixel parity, gameplay, and the iPad build still to verify.

[M1 Toad Circuit receipt](/Volumes/Fast/CaraBuild/cara-m1-metal-jit-20261120/toad-circuit/RESULT.json) ·
[Toad Circuit bottom map and race](/private/tmp/cara-m1-metal-jit-20261120/race-end/metal-benchmark-frame.both.png) ·
[Original Luigi rejection](/Volumes/Fast/CaraBuild/cara-m1-metal-jit-20261120/luigi-boot/game.log) ·
[Corrected Luigi boot](/Volumes/Fast/CaraBuild/cara-m1-metal-jit-20261120/luigi-user-clip/RESULT.json) ·
[Shared clip-plane changes](/private/tmp/cara-m1-metal-jit-20261120/shared-clip/shared-clip.patch)

### 2026-11-20 — M4 Metal Lossless black-screen reproduction

The updated main app 1119.107 was installed in place. Its build retained
the proved 1119.103 Metal translated-shader cache and left the main ROM and
save container intact. Live preferences had Metal enabled with Lossless
4×. The frontend's Metal layout helper returned no layout if either final
fitted panel needed fractional scaling. In those cases 300 guest refreshes
could finish while the host submitted zero Metal frames. The same Mario
Kart 7 ROM and 300-refresh control produced both screens when only the
launch-local scaling choice changed to Fit.

Separate state failures remain in native Metal. The ordinary Kirby
Planet Robobot session rejected a PICA clamp-to-border sampler. Monster
Hunter 4 Ultimate reached a texture that aliases the live color
attachment, a separate unsupported binding. The short GLES sweep
completed all 15 installed ROM starts at 300 refreshes each. The GLES
checks establish loading and rendering at the sampled checkpoints.
Playthrough stability needs separate gameplay evidence.

[Main app install and ROM inventory](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/install/RESULT.json) ·
[Persisted display choices](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/renderer-preferences-audit/RENDERER-VALUES.json) ·
[M4 ROM boot sweep](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/rom-load-matrix-final/RESULT.json) ·
[M4 Metal Fit control](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/fit-and-late-controlled/02-metal-300/RESULT.json)

Version 1119.108 adds a native Metal nearest-neighbor expansion for
Lossless 2× and 4×, followed by the same per-panel nearest or linear fit
choice as GLES. Output still fits the existing skin rectangles. The
composition and capture use the same expanded textures, and the renderer
retains its original scanout textures for subsequent frames.

On the physical M4, Mario Kart 7 reproduced both screens at Fit, 2× and 4×
with native Metal and no EAGL context. The Fit image was byte-identical to
1119.107. At each Lossless scale all 3,907,428 sampled RGB values across
the two full panel rectangles agreed with the mathematical reference
within one 8-bit level. The main app's saved Metal ON and 4× choice then
produced the exact validated 4× capture. The install retained the ROMs,
save files and settings. Existing state files were preserved, but the
engine fingerprint changed and older states can be rejected by the
existing compatibility check. This is startup and presentation evidence.
Steady-state scaling cost and gameplay parity are unmeasured.

[Private physical scale validation](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/lossless-device-validation/PASS.json) ·
[Main 1119.108 install](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/lossless-install-main/RESULT.json) ·
[Main saved-preference replay](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/lossless-main-saved-preference/RESULT.json)

### 2026-11-20 — Where Luigi texture copies spend host time

The retained 1119.105 M4 trace covers 1,200 copies across refreshes
721–840 in each arm. The original arm spent 2.346 ms per refresh in
the copy host scope, including 2.212 ms in destination publication
and 0.00645 ms in source resolution. With exact-entry reuse these
spans were 2.073, 1.946 and 0.00661 ms. Publication includes queue
admission. Measured copy-site queue waits were 1.243 and 1.271 ms
per refresh, respectively, and can overlap publication.

AzaharMMJ can report success on an unresolved texture copy. Cara
preserves the copy and resolves the current guest bytes in order.
The retained fallback counters aggregate all resolver callers and
cannot identify how many texture copies used each source path.
The prepared striped-buffer candidate can reduce GPU staging for
eligible sources. Its effect on the M4 still needs a matched replay.

[Retained copy stage breakdown](../../outputs/cara-retained-copy-spans.json) ·
[AzaharMMJ unresolved copy implementation](https://github.com/shunoni/AzaharMMJ/blob/d549191d9b327851f06198449c1807403efd7f78/src/video_core/rasterizer_cache/rasterizer_cache.h#L237-L246)

In that same 721–840 slice, every measured submission-pressure
wait had a draw as the oldest tracked command. This reconciles the
copy-site subset exactly. The original arm had 387 such copy-site
waits and the exact-entry arm had 407. The copy call site published
zero draw groups in either arm. Both arms published 2,824 draw
groups, including 720 at display-transfer boundaries and 240 at
fill boundaries. These totals cannot identify which boundary
published the individual draw that a particular copy waited on.

[Copy-site wait reconciliation](../../outputs/cara-copy-queue-attribution.json)

The physical M4 1119.106 comparison subsequently completed an
OFF / ON / OFF bracket from a genuine checkpoint for that build.
Each arm ran 1,370 refreshes with FastInterp at fixed 100% guest CPU,
audio, and native Metal. Selected guest work, copy count and payload,
and both terminal LCDs matched exactly. In refreshes 721–840 the
candidate reused 960 of 1,200 source buffers and avoided 140.03 MiB
of staging buffer spans, including padding. Texture-copy site wait
fell to 1.271 ms per refresh from 1.337 and 1.352 ms. Elapsed rose
to 21.495 ms per refresh from 21.268 and 21.312 ms. Whole-process CPU
also increased in the same window. Keep source reuse off by default
for this workload. The analysis is limited to this bracket, and
the avoided buffer spans are not a measurement of memory bandwidth.

[Physical M4 source-reuse comparison](../../outputs/cara-m4-striped-source-replay.json)

The separate private 1119.109 M4 check of the shared programmable
clip-plane fix completed 300 native Metal presentations in
Xenoblade Chronicles 3D, passing the previous rejection at refresh
157. A 300-refresh Mario Kart 7 comparison on the same private
build produced the exact previously validated Lossless 4×
capture, including both LCDs. This verifies the observed boot
route and the scaling control. Later Xenoblade gameplay is untested.

[Private M4 clip check and scaling control](/Volumes/Fast/CaraBuild/cara-ipad-main-metal-20261120/clip-lossless-device-validation/physical-replay-20261120-083952/RESULT.json)

### Blocking-draw detail capture

The opt-in draw-stage detail overlay retains the actual draw ordinals,
submitted corners, known per-draw unique source counts, input modes,
scissor extents, and publication trigger for one sampled render pass
per command. Retirement supplies the existing vertex/tiling and
fragment intervals and the host wait for the complete command. The
detail log is bounded to 192 sampled passes with 64 draw records per
pass. It adds no counter samples, waits, or GPU commands. Vertex
execution and tiling still share a hardware interval.

The four affected Objective-C++ translation units passed iOS SDK
syntax checking. The reader passed a synthetic capture and six
rejection cases. The exact iOS catalog include and both runtime
shader translator source directories used by the archived build
were absent. Two retained catalogs have different library hashes.
The diagnostic has no new native replay or performance result yet.

[Diagnostic patch and validation](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m4-draw-details/draw-stage-details.patch) ·
[iOS syntax receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m4-draw-details/IOS-SYNTAX.json) ·
[Build input audit](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m4-draw-details/BUILD-INPUTS.json)

### Raw Metal display transfer component check

In the retained M4 1119.106 OFF control at refreshes 721–840,
240 retile operations and 480 raw detiles accounted for 1.005
and 1.113 ms per refresh of 2.288 ms in the display-transfer
host scope. The native-color route ran 720 times at 0.135 ms
per refresh. Display-site queue waits occupied 1.062 ms per
refresh and can overlap route timings. The host spans do
not establish kernel time or recoverable frame time.

An isolated M1 Metal experiment changed raw layout operations
to aligned 32-bit and 16-bit accesses under the same launch
contract. Both Metal variants matched an independent CPU
byte oracle and destination guards in nine cases. The 256×416
retile median improved from 24.15 to 19.64 microseconds per
dispatch. Both packed-detile cases regressed by about 10%.
Other changes were small or variable. The broad change stays
out of Cara. These are isolated GPU command measurements,
with no M4 gameplay performance claim.

[Retained M4 routes and M1 kernel measurements](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-word-transfers/REPORT.json)

### M4 Luigi draw group and first-use costs

Private 1119.110 used the archived iOS build. The control executable
relinked byte for byte after normalization of the linker UUID. The
diagnostic replaced two object files whose unmodified recompiles
matched the archive. This build captured draw ordinals, input counts
and existing Metal stage timestamps. Publication triggers were
unavailable in this build.

The physical M4 replay completed 1,370 refreshes on native Metal with
FastInterp, 100% guest CPU and audio enabled. The terminal capture
contains both LCDs. In refreshes 721–840 the game averaged **21.51 ms
per refresh**. FastInterp execution occupied 6.13 ms per refresh and
submission-pressure waits occupied 4.17 ms per refresh. Every observed
submission-pressure wait had a draw at the head of the queue. The fill,
copy and display call sites accounted for 1.98, 1.27 and 0.90 ms per
refresh within that wait time. These are overlapping scopes and do
not measure independently recoverable time.

Of 88 sampled passes, 33 had a host wait and five had a wait of at
least 1 ms. Vertex plus tiling was longer than fragment in four of
those five samples. In the longest-wait sample, fragment took 1.39 ms
and vertex plus tiling took 0.90 ms. The sampled pass timings cannot
identify which instructions or individual draws are responsible.

At refresh 709, a 2,662.90 ms refresh included 2,635.98 ms in pipeline
lookup and creation. Its measured costs included 1,463.25 ms in vertex
library creation, 846.79 ms in fragment library creation and 320.59 ms
in translation. At refresh 882, a 1,039.62 ms refresh included a
769.59 ms fragment library call and 245.86 ms of translation. These
first-use costs are separate from steady-state queue pressure. This
instrumented replay does not measure the main app's learned-cache
hit rate or establish a change in renderer throughput.

[Physical M4 draw-group and shader-cost report](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/M4-BLOCKING-PASSES.json)

The unlit vertex prototype removes a reference invocation used only
to correct quaternion sign when the paired generated fragment source
has no quaternion consumer. It retains the real vertex invocation,
position, outputs and all PICA commands. In the authenticated archive
of 99 Luigi source pairs, the CPU check reproduced the exact expected
three-line edit in 17 cases, preserved the other 82 byte for byte and
rejected six unsupported inputs. This verifies the source edit.
Live shader incidence, LCD parity and performance require the
same-build M4 comparison.

[Source check](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/unlit-candidate/cpu-attempt-1/fixture.log) ·
[Private 1119.111 build](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/unlit-candidate/private-build/SIGNED.json)

Private 1119.111 completed the fixed-clock M4 bracket. The unlit
variant activated and all three 1,370-refresh replays matched selected
guest work and both terminal LCDs. The warmed 721–840 window averaged
21.265 ms with the option off, 21.346 ms with it on and 21.584 ms
with it off again. The control drift was 0.318 ms, so keep this
optimization off. The opening stalls varied even among controls.
First-use improvement is unverified. The previous private app was
restored. The main app stayed on 1119.108.

[Matched unlit replay report](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/unlit-candidate/private-build/physical-unlit-20261120-094028/COMPARISON.json)

Private 1119.112 tested a lookup hint for existing vertex shader
sources. A hinted lookup still compares the complete shader inputs
and falls back to the old scan. The source generator and cache
replacement order stayed the same. All three replays matched selected
guest work and both terminal LCDs.

| 721–840, ms per refresh | Off | On | Off again |
| --- | ---: | ---: | ---: |
| Vertex source scope | 0.889 | 0.879 | 0.889 |
| Elapsed refresh | 20.937 | 21.382 | 21.272 |
| Wait for the oldest tracked draw | 3.662 | 3.929 | 3.876 |

The vertex source scope gained about 0.010 ms per refresh and the
gameplay window did not improve. Keep the hint off. Cold-run opening
hitches varied even with the option off, so the bracket does not
attribute a change in first-use performance.

The supervised replay tool verified the installed bundle and PID
before clearing each of the three reported Cara processes. The same
PIDs appeared in three preflight snapshots. The test saw no other
Cara process in either bracket, and the final process inventory was
clear. The inventory cannot distinguish suspended from active state
or identify the original launch trigger. The main app stayed on
1119.108 and the prior private app was restored after each bracket.

[Vertex source cache replay](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-memo-candidate/private-build/physical-vertex-memo-20261120-094519/COMPARISON.json) ·
[Initial process audit](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/unlit-candidate/private-build/physical-unlit-20261120-094028/PROCESS-REVIEW.json)

### Fused checked D24S8 export

The measured Metal control made 240 synchronous depth/stencil span
exports in refreshes 721–840. The candidate kept the original depth
and stencil blits and combined quantization and Morton packing in
one compute pass. It removes the canonical depth buffer. It still
checks every pixel in the copied rows, including pixels outside a
partial byte request, and checks command completion and the error
word before returning any bytes.

The M1 component comparison matched the original two kernels and a
CPU byte oracle. It preserved destination guards and rejected an
invalid depth value outside the requested bytes but inside the copied
rows. Median GPU command time for the 256×416 full-region component
was 54.5 µs for the two compute stages and 40.0 µs for the fused stage.
These measurements exclude the original Metal texture blits.

Private 1119.113 activated the fused path on the M4 and made the
same 240 checked exports in the measured window. All three replays
matched selected guest work and both terminal LCDs.

| 721–840, ms per refresh | Off | On | Off again |
| --- | ---: | ---: | ---: |
| Checked export scope | 0.569 | 0.491 | 0.533 |
| Whole refresh | 21.132 | 21.305 | 21.560 |

The export scope improved by 0.043 ms against the faster control.
Elapsed gameplay failed to improve beyond control drift. The option
stays off and the previous private app was restored.

[Component comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-fusion/COMPONENT-REPORT.json) ·
[Physical M4 comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-fusion/private-build/physical-depth-fusion-20261120-102042/COMPARISON.json)

### Same-build cold Metal, learned Metal, and GLES

The installed private 1119.109 build repeated the genuine checkpoint
once with an empty Metal cache, once with its own learned cache, and
once on GLES. The Metal arms used explicit learning in separate test
profiles. The warm arm copied only the archive, recipes, and translated
stage files created by the cold arm. The backend comparison matched
guest and per-core ticks, PCs, command lists, and draw requests in all
windows. The two Metal terminal LCD captures matched. The GLES output
uses a different capture layout, so this check did not require
cross-backend byte identity.

| 1,370-refresh replay | Metal cold | Metal learned | GLES |
| --- | ---: | ---: | ---: |
| Whole replay elapsed per refresh | 32.08 ms | 18.32 ms | 16.84 ms |
| Refreshes 721–840 | 21.34 ms | 21.52 ms | 16.71 ms |
| Worst refresh | 6,664.28 ms | 67.43 ms | 110.49 ms |
| Refresh 709 | 2,598.93 ms | 24.95 ms | — |
| Runtime shader translations | 99 | 0 | — |

The warm Metal run recorded 92 translated-source disk hits and eight
binary archive recipe hits. Cold versus warm is an ordered comparison
and driver cache warmth is unknown. The measured steady Metal gap
against GLES is 4.80 ms in the heavy window. Warming shaders helps
separate first-use work from that gap.

[Current M4 backend comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/current-warm-baseline/physical-current-warm-20261120-102307/COMPARISON.json)

### Vertex corner reuse on the live raw-index path

Private 1119.114 counted equivalent corner inputs on the M4 without
changing any encoded draw. The key retains the actual source index,
the source index for the triangle's first corner, and whether the
current corner runs the quaternion-reference invocation. The latter
two fields matter to the existing hardware shader.

The diagnostic rotated a one-in-sixteen sample across 120 refreshes.
It sampled 4,213 of 67,410 raw indexed draws with 5,715,735 corner
inputs. Counting only the actual source would suggest 3,669,947 unique
inputs. Retaining the quaternion-reference fields leaves 5,412,893
classes, or only 5.30% potential duplicate invocations. In draws with
at least 4,096 corners the equivalent fraction is 3.60%. The replay
matched selected guest work and both terminal LCDs. These counts are
an upper bound on reuse for a scheme that must match the entire
raw-index shader input pair. They are not a measured driver vertex
cache hit rate.

[Physical corner census](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/corner-reuse-census/private-build/physical-corner-census-20261120-102722/CENSUS.json)

### Metal command interval overlap

Private 1119.115 recorded the GPU start and end timestamps already
read at native queue retirement. It added no submissions or waits.
There were 6,792 tracked completions in the heavy window, all with
timestamps. The journal counts and duration sum matched the existing
frame counters. Selected guest work and both terminal LCDs matched
the retained control.

| 721–840, tracked interval per refresh | Time |
| --- | ---: |
| Sum of command spans | 18.97 ms |
| Union of command spans | 12.87 ms |
| Union of draw-command spans | 11.91 ms |
| Union of other tracked command spans | 1.42 ms |
| Time within the observed envelope with no tracked span | 8.04 ms |

The difference between summing and merging spans is overlap. The
uncovered 8.04 ms may contain untracked GPU work, including some
synchronous exports and the compositor. It is not a measure of GPU
idle or recoverable time. The largest recurring uncovered transition
was from a display command to a present command, at 2.38 ms per refresh.
The sample-to-draw transition accounted for 1.47 ms per refresh. The
caller labels identify where to look and do not identify which
operation delayed submission or execution.

[Tracked queue intervals](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gpu-queue-occupancy/private-build/physical-queue-occupancy-20261120-103009/QUEUE-OCCUPANCY.json) ·
[Gap transitions](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gpu-queue-occupancy/private-build/physical-queue-occupancy-20261120-103009/QUEUE-GAPS.json)

Private 1119.116 sampled the CPU media clock on entry to command
tracking, after commit, and at retirement. The time relationship to
Metal GPU completion passed the clock and frame-counter checks.
Of 7.90 ms per refresh uncovered by tracked GPU spans, 5.81 ms lay
before the next command was tracked and 2.09 ms after tracking. The
display-to-present transition contributed 1.97 ms before tracking
and 0.31 ms after. This narrows the investigation to the path leading
to tracking. That interval can include untracked GPU work, caller
preparation, and time between commit and tracking. The diagnostic
does not identify a recoverable CPU stall. Guest work and both
terminal LCDs again matched, and the previous private app was restored.

[Host-to-GPU handoff report](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gpu-queue-handoff/private-build/physical-queue-handoff-20261120-103320/QUEUE-HANDOFF.json)

### Native LCD boundary and draw-to-present attribution

The private 1119.117 diagnostic reproduced the archived native LCD
object byte for byte before adding CPU clock reads. The replay kept
FastInterp and 100% guest CPU, matched the selected guest work and both
terminal LCDs, and restored the earlier private build.

The first analysis assumed a present command retires in the same
refresh in which it is committed. The queue can retire it one refresh
later. The offline check joined 119 of 120 measured present calls to
their queue records by ordered host timestamps. Each joined commit
mapped to one tracking event within 100 µs. The last call fell outside
the retirement window. No replay was repeated.

| Tracked display-to-present gap, ms per refresh | Time |
| --- | ---: |
| Before entry to native LCD presentation | 1.550 |
| Native scanout preparation | 0.457 |
| Drawable acquisition | 0.007 |
| Composition encoding | 0.010 |
| Present scheduling, commit and tracking handoff | 0.010 |
| After tracking to start of the GPU interval | 0.312 |
| Total | 2.347 |

All 119 joined calls prepared two non-solid LCDs. The time before
native LCD entry remains the largest part of this gap. It can include
guest and renderer work, untracked GPU work, layout locking and queue
reservation. The measured drawable acquisition and composition scopes
are too small to explain the 4.80 ms matched Metal versus GLES gap.

[Native LCD boundary report](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/lcd-boundary-profile/private-build/physical-lcd-boundary-20261120-105814/LCD-BOUNDARIES.json)

### Completed Metal scanout texture reuse

The 1119.118 pilot matched both terminal LCDs but never reused a
texture. The pool replaced completed entries before filling its empty
slots. The 1119.120 correction filled empty slots first and reused
240 of 240 decoded scanout destinations in the measured window. The
three replays matched selected guest work and both terminal LCDs.

| Refreshes 721–840 | Reuse off | Reuse on | Reuse off |
| --- | ---: | ---: | ---: |
| Wall time per refresh | 21.526 ms | 21.191 ms | 20.945 ms |
| Native present CPU span per refresh | 0.484 ms | 0.479 ms | 0.490 ms |

Wall time did not improve beyond the 0.582 ms control drift. The
present span moved by less than 0.011 ms per refresh. This candidate
stays disabled. The private control app was restored after the test.

[Scanout reuse comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/lcd-texture-reuse-v2/private-build/physical-scanout-reuse-v2-20261120-110742/COMPARISON.json)

### Where display-to-present time actually lands

Private 1119.119 timed entry to `SwapBuffers`, the layout callback,
the capture check and the native draw lane. It preserved selected
guest state and PICA work across the 1,370-refresh replay. Both
terminal LCDs matched the retained Metal control. The private
1119.109 app was restored.

Of the 1.520 ms per refresh before native LCD entry, 1.518 ms had
already elapsed before `SwapBuffers` began. The layout callback,
capture check, lane entry, pending publication and queue reservation
together accounted for about 0.002 ms. There were no submission
pressure waits attributed to the present call site in the heavy
window. These measurements close the presenter handoff as a target
for the large gap. The time before `SwapBuffers` includes elapsed
guest and renderer work and can overlap untracked GPU work.

The same replay recorded 4.215 ms per refresh waiting with a draw at
the head of the submission queue. Fill, texture-copy and display
call sites accounted for 1.989, 1.211 and 0.991 ms per refresh of
queue pressure. These figures describe the same wait from two
perspectives. Further work should isolate which draw or dependency
forces publication at those call sites and use the GLES control to
verify whether the same guest work requires that boundary. Preserve
producer order, guest memory ownership and guest-visible completion.

[Native handoff breakdown](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/lcd-handoff-breakdown/private-build/physical-lcd-handoff-20261120-111105/LCD-HANDOFF-BREAKDOWN.json)

### Next GLES carryover to investigate

The strongest transferable result is the GLES GPU alias remap. It maps
the current producer's guest byte interval into the required view and
keeps the conversion on the GPU. In the matched M4 opening, that took
GLES from 27.10 to 14.53 ms per refresh and eliminated two downloads
per refresh. Metal has GPU-resident conversion routes, so the relevant
question is where a normal Metal operation still publishes a pending
draw or demands its completion before a transfer can make progress.

The retained exact Metal source calls `PublishPending` before display
transfer and fill. Texture copy also publishes unless its existing
batch conditions permit deferral. Publication and queue reservation
can impose a CPU wait. Queue pressure alone does not establish which
boundary can move. Start with fills, which accounted for 1.99 ms of
queue pressure per refresh in the heavy window. Bind the pending draw's
attachment byte intervals and the fill destination, then check the
first consumer, narrow aliases and guest-visible completion. Compare
those same guest operations with GLES. A candidate must preserve both
producer ordering and CPU visibility, including partial overlaps.
Earlier draw-pass sharing changed pixels and the tested copy batching
saved no submissions, so both remain outside this comparison.

Keep persistent shader preparation as a separate track. In the retained
luigi replay, translated source and pipeline warmup reduced the pause
at refresh 709 from around 2.60 s to 24.95 ms in an ordered same-build
comparison. The warmed heavy window still averaged 21.52 ms on Metal
and 16.71 ms on GLES. This separates first use from the remaining
steady-state queue and rendering cost.

[Matched GLES remap](#confirmed-m4-gles-observations) ·
[Exact Metal handoff replay](#where-display-to-present-time-actually-lands)

### Hot FastInterp loads in the M4 Luigi Gate

One physical Metal replay at 100% FastInterp guest CPU with Adaptive
Frame Skip off captured 13,191 dispatch intervals across refreshes
721–840. Each sample tied a linked native handler entry to its guest
PC and original ARM or Thumb bytes. The unconditional ARM
immediate-offset word load led in both halves, with 1,428 samples
and 9.63% of the capped instrumented elapsed total. Of these, 366
had zero offset across 194 PCs.

Private 1119.122 selected a zero-offset entry without changing the
original memory paths or guest timing. It passed the same-binary
off/on/off replay with exact selected guest work and both terminal
LCDs. In the heavy window, FastInterp CPU time stayed around
6.095 ms per refresh in every arm. Wall means were 21.449, 21.400
and 21.463 ms. The candidate stays disabled. The previous private
iPad app was restored.

[M4 FastInterp profile and comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-fastinterp-m4-gate/PROFILE.md)

### M4 Metal completed fills and draw publication

The retained GLES implementation registers a range and a fill pattern in
the surface cache. A later consumer materializes the pattern when it needs
the surface. The matched GLES replay supplies the same selected guest work
and a 16.712 ms heavy-window reference. It has no per-fill duration trace.

Private 1119.123 traced all 1,920 fills in refreshes 721–840. Every fill
used completed immutable Metal backing. The 269 waits, totaling 1.950 ms
per refresh, occurred inside fill reservation even though the fill had
no command to submit. Publishing a pending draw at the fill site
recorded zero waits. All 240 fills observed with a pending draw were
disjoint from both of its authoritative attachment ranges.

Private 1119.124 avoids reserving a submission slot for completed fill
backing and leaves non-overlapping pending draws in their original group.
It retains the committed predecessor snapshot, invalidations, write
notices and failure checks. Overlapping draws, pending copy batches and
fills that need new GPU work retain their existing publication boundaries.
The old standalone no-reservation option was off in all three cases.

| Refreshes 721–840 | Off | On | Off |
| --- | ---: | ---: | ---: |
| Wall time per refresh | 21.297 ms | 21.015 ms | 21.437 ms |
| Total submission wait per refresh | 4.017 ms | 3.629 ms | 4.018 ms |
| Fill reservation wait per refresh | 1.989 ms | 0 ms | 2.015 ms |
| Sampled texture wait per refresh | 0.010 ms | 1.731 ms | 0.008 ms |

The enabled run kept draws queued across 480 fills and submitted the same
2,824 draw groups in the measured window. Most of the removed wait moved
to texture sampling. Total wait fell about 0.39 ms per refresh. Elapsed
time was 0.282 ms faster than the faster control with 0.139 ms control
drift. The comparison used the same three warmed cache files and included
identical diagnostic observers in each arm. It is a limited instrumented
result for this scene.

All three full 1,370-refresh runs used FastInterp at 100% guest CPU with
Adaptive Frame Skip off and audio enabled. Selected guest work matched the
retained controls, and the two terminal LCD rectangles independently
matched their reference bytes. The opt-in remains in the private patch and
the previous installed private app was restored.

[Fill trace](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/fill-boundary/private-build/physical-fill-boundary-20261120-115708/FILL-BOUNDARIES.json) ·
[Matched comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ordered-cached-fill/private-build/physical-ordered-fill-20261120-115945/COMPARISON.json) ·
[Independent LCD check](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ordered-cached-fill/private-build/physical-ordered-fill-20261120-115945/LCD-CHECK.json)

### Remaining M4 Luigi Gate timing after the fill change

The matched heavy-window ledger reconciles the 4.303 ms Metal versus
GLES gap into 6.036 ms of additional emulation-thread CPU and a 1.733 ms
smaller wall-minus-thread-CPU interval. The latter includes sleep, waits,
descheduling and clock boundary skew. PICA command handling adds 2.804 ms
of CPU and the GSP queue request adds 2.052 ms within HLE. FastInterp and
guest memory add 0.726 ms. Other host threads and elapsed GPU waits may
overlap the work on the emulation thread.

Color-attachment acquisition rose from 0.161–0.167 to 1.954 ms after
the fill change. Its per-refresh change tracks the change in sample-site
queue waits. The attachment path reserves before checking for an existing
render-target texture. Reuse versus actual import is the remaining
boundary to isolate. A new call-site trace timed out before the heavy
window and the previous private installation was restored.

[Timing ledger and diagnostic outcome](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/remaining-timing/REPORT.md)

### Color attachment reservation versus real imports

Private 1119.126 resolves an existing RGBA8 render target before
claiming a Metal submission slot. The import path still reserves
before creating and submitting its command. The earlier resident
attachment hit already returns without any reservation.

The fresh M4 GLES run and both same-build Metal runs completed
1,370 Luigi Gate refreshes from one genuine checkpoint at 100%
FastInterp guest CPU with Adaptive Frame Skip off and audio on.
Selected guest work matched all prior references. Metal's two
terminal LCDs independently matched their control, and the GLES
terminal compositor matched its own reference with zero GL errors.

In refreshes 721–840, all 960 color acquisitions that missed the
resident attachment needed a real import in both Metal arms. The
control spent 1.659 ms per refresh in those import-slot waits,
99.2% of the sample-site wait. The candidate spent 1.762 ms. The
elapsed Metal means were 20.625 ms with the change off and 21.047
ms with it on, and the fresh GLES control was 16.710 ms. The new
reuse route had zero incidence. These timings do not establish a
gain or regression from the change. The previous private app was
restored and no closing control was repeated.

[Comparison and actual route counts](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/color-import-reserve/private-build/physical-color-import-20261120-121856/COMPARISON.json)

### What forces the Luigi color imports

Private 1119.127 recorded ownership immediately before each real
color import. Source tags bind a raw buffer address to the recorded
owner generation. The trace kept the prior ordered fills and
color-reservation policy, and did not add GPU work or waits.
The full M4 replay matched the selected guest work and both terminal
LCDs, and restored the previous private installation.

All 960 imports in refreshes 721–840 came from a single complete
cached fill lease covering the requested color attachment. These
were RGBA8 surfaces with a four-byte repeating guest word
`0x000000ff`. There were no RAM gaps, copy producers or unknown
owners in these imports. Three exact extents accounted for every
call, at 256×416, 256×256, and 240×320. The import reservations
waited 1.695 ms per refresh. CPU after reservation was 0.008 ms
for source resolution, 0.087 ms for texture allocation, 0.028 ms
for encoding, and 0.024 ms for commit and tracking. The 341 MB
of logical fill coverage across the window is not memory bandwidth.

The current tiled RGBA8 decoder reads each guest word as A, B, G, R.
The observed pattern decodes to RGBA bytes (0, 0, 0, 255), so the
next candidate is an opaque-black load clear on the first render
pass using that attachment. It can use the same deferred allocation
and first-use structure as the existing exact depth clear. Require
one full aligned immutable fill owner, verified format and tracked
completion. Keep raw bytes authoritative until publication of the
actual draw. An early consumer must still see the original bytes.
Leave partial fills, aliases, mixed ownership and unverified
patterns on the existing import path. The potential change removes a
submission for materializing bytes already represented by the fill.
The trace does not establish how much elapsed wait would be saved.

[Color import ownership and CPU phases](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/color-import-provenance/private-build/physical-color-owners-20261120-122213/COLOR-IMPORT-PROVENANCE.json)

### Luigi Gate Metal color clears on the M4

Private 1119.128 uses the first draw's Metal render-pass load clear
when the full RGBA8 attachment is backed by a verified opaque-black
cached fill. The raw guest fill remains authoritative until the draw
publishes. The candidate keeps the original import for other sources.

One same-build off/on/off comparison completed all 1,370 scripted
Luigi Gate refreshes with FastInterp at 100% guest CPU, Adaptive
Frame Skip off and audio enabled. The Metal renderer created no EAGL
context. The selected guest work matched across all windows. At the
terminal capture, each LCD rectangle and the entire compositor were
byte-exact against the Metal control. The retained same-work GLES
reference uses a separate capture layout.

| Refreshes 721–840 | Metal off | Metal clear | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 21.230 | 19.960 | 21.068 | 16.710 |
| Emulation-thread CPU, ms per refresh | 16.299 | 16.382 | 16.598 | 10.319 |
| Queue admission, elapsed ms per refresh | 3.958 | 2.666 | 3.590 | |
| Separate color imports | 960 | 0 | 960 | |
| Fused opaque-black color clears | 0 | 960 | 0 | |

The clear saved 1.108 ms per refresh against the faster Metal control.
The two controls differed by 0.162 ms. Color acquisition fell to
0.120 ms per refresh from 1.909–1.959 ms. Some admission wait moved to
draw submission. The full queue wait still fell by 0.924–1.292 ms.
Emulation-thread CPU stayed inside the control range. The heavy slice
had zero shader translations and new render pipelines in all three
Metal arms. The startup archive reported zero recipes loaded, and
startup timing varied substantially between arms.

The remaining elapsed gap to GLES is 3.250 ms per refresh. Metal
spent 2.728 ms more emulation-thread CPU on PICA command handling
and 2.110 ms more in GSP submission IPC across the same 5,280
calls. FastInterp and guest memory accounted for 0.756 ms of excess
CPU. The 2.666 ms of elapsed queue admission is a separate,
overlapping measurement. Every wait had a draw at the head of the
queue. The next attribution target is draw preparation and the
display/copy publication inside GSP. The previous compatible-copy
batching saved zero submissions in this scene.

The signed test was private. The earlier private app was restored
and main Cara stayed at 1119.108.

[Matched timing](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/opaque-color-clear/private-build/physical-opaque-color-clear-20261120-123104/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/opaque-color-clear/private-build/physical-opaque-color-clear-20261120-123104/LCD-CHECK.json) ·
[Remaining CPU and wait attribution](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/opaque-color-clear/private-build/physical-opaque-color-clear-20261120-123104/REMAINING-TIMING.json)

### Luigi Gate Metal texture-copy page notices

The measured CPU gap with the color-clear route active splits into
7.043 vs 4.315 ms per refresh in PICA command handling and
2.466 vs 0.356 ms in GSP queue requests on Metal and GLES,
respectively. Metal's local spans include 1.406 ms for draw upload,
1.389 ms for vertex inputs, 2.161 ms for texture-copy publication,
and 2.002 ms for display transfers. Vertex and index upload textures
hit their exact-match cache 133,649 times with 1,171 misses.
The texture-copy publication and display spans can include elapsed
submission waits. Backend-local spans have different boundaries,
while the PICA and GSP CPU categories match across both renderers.

In private 1119.129, immediate striped VRAM copies can issue one
cached-page notice per copy when the envelope covers exactly the
original pages. Byte ownership and decoded-texture invalidation
still use every exact stripe. The same draw, copy and display work
ran in all three arms, including 1,200 copies of 129,392,640
payload bytes and 1,440 display transfers in the heavy window.
A page-set oracle checked 4,048 offset, width, gap and count cases.

| Refreshes 721–840 | Metal off | Metal coalesced | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 19.918 | 19.501 | 20.196 | 16.710 |
| Copy publication, elapsed ms per refresh | 2.263 | 2.002 | 2.285 | |
| Queue admission, elapsed ms per refresh | 3.147 | 2.530 | 3.233 | |
| GSP queue request, CPU ms per refresh | 2.361 | 2.403 | 2.386 | 0.356 |
| Draw upload, elapsed ms per refresh | 1.371 | 1.391 | 1.376 | |
| Striped copy page notices | 399,360 | 200,160 | 399,360 | |

All three arms completed 1,370 refreshes on the M4 with FastInterp
at 100% guest CPU, Adaptive Frame Skip off and audio enabled.
Both terminal LCDs matched the Metal reference byte for byte.
Metal created no EAGL context. The heavy window ran without new
shader translations or pipeline creations. The two controls differ
by 0.278 ms per refresh. The candidate ran 0.418 ms ahead of the
faster control in that window and remained 2.791 ms behind the
retained GLES reference. The GSP CPU trace showed no reduction.
Across the full replay the elapsed advantage over the faster control
was 0.025 ms per refresh, so the change remains a private option.
The previous private app was restored and main Cara stayed at 1119.108.

Every remaining measured queue wait had a draw at the head of the
queue. The next target is attribution within the draw submissions
blocking the display and copy path. A reduction in page notifications
alone leaves the per-stripe ownership checks and GPU draw work in place.

[Matched profiling breakdown](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/copy-page-notices/RETAINED-PROFILE.json) ·
[Replay comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/copy-page-notices/private-build/physical-copy-page-notices-20261120-133043/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/copy-page-notices/private-build/physical-copy-page-notices-20261120-133043/LCD-CHECK.json)

### Metal draws delaying Luigi Gate display and copies

Private 1119.130 joined the existing Metal stage samples to the exact
tracked command, the operation that published it, and the later caller
waiting for its queue slot. The same 1,370-refresh M4 replay used
FastInterp at 100% guest CPU, Adaptive Frame Skip off and audio on.
It matched the selected guest work and the terminal Metal compositor.
The first diagnostic build failed on include order, before any device
run. The corrected build completed one replay and restored the prior app.

The profiler retained 88 sampled passes, including 16 that delayed
texture copies and eight that delayed display transfers. Each of those
24 samples covered all 32 draws in its command. Vertex and tiling
together took 20.955 ms over those sampled passes, compared with
10.129 ms for fragment work. Vertex and tiling exceeded fragment time
in every one of the 24 samples. The worst sampled display wait was
1.037 ms on a 256×416 pass with 82,845 submitted corners. That pass
recorded 1.294 ms of vertex and tiling and 0.525 ms of fragment work.
The largest single draw in it submitted 31,500 corners.

One process-local pipeline object accounted for 882,525 of 1,411,194
corners across the 24 passes. Consecutive draws used the same pipeline
in 563 of 744 adjacent draw pairs. The pipeline handle identifies
repeated use within this process. It supplies neither a stable shader
source identity nor per-draw GPU timing. The samples do not separate
vertex execution from tiling, and the elapsed wait covers the entire
command.

[Bound draw and queue profile](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/blocking-queue/private-build/physical-blocking-queue-20261120-133847/BLOCKING-DRAWS.json)

Private 1119.131 tested omitting identical raster-state setters
within each open Metal encoder. The first draw on an encoder sets
all state. Every draw, texture, buffer, sampler, vertex invocation
and transfer retained its original encoding. All three M4 replays
completed 1,370 refreshes with FastInterp at 100% guest CPU and
Adaptive Frame Skip off. The measured guest work matched, and
both terminal screens were byte-exact against the Metal control.

| Refreshes 721–840 | Metal off | State reuse | Metal off again |
| --- | ---: | ---: | ---: |
| Elapsed, ms per refresh | 19.619 | 20.196 | 19.958 |
| State and draw encoding, ms per refresh | 0.335 | 0.316 | 0.336 |
| Gated raster-state setters avoided | 0 | 497,308 | 0 |
| Render-pipeline setters avoided | 0 | 49,786 | 0 |

Only the encoder scope fell, by about 0.019 ms per refresh. The
heavy window slowed by 0.577 ms against the faster control and
0.238 ms against the closing control. The controls varied by
0.339 ms. Full replay means differed by less than 0.1 ms per
refresh. This trial does not support enabling raster-state reuse.
The earlier 19.501 ms heavy-window result remains the best matched
Metal candidate, with GLES at 16.710 ms. The prior private app was
restored and main Cara stayed on 1119.108.

Bind the dominant pipeline object to its exact generated vertex
source before altering shader or geometry work. The blocking
profile gives a repeatable draw family and stage boundary for that
comparison. It cannot identify an instruction-level bottleneck
or establish which optimization will close the remaining gap.

[Encoder-state replay](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/encoder-state/private-build/physical-encoder-state-20261120-134108/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/encoder-state/private-build/physical-encoder-state-20261120-134108/LCD-CHECK.json)

### Exact vertex source behind the blocking Luigi Gate pipeline

Private 1119.132 recorded the selected pipeline object, input mode,
and complete generated vertex and fragment bytes in the same process
as the command retirement samples. The dominant raw-index pipeline
accounted for 952,143 of 1,467,474 submitted corners in 24 complete
sampled passes blocking display or copy submissions. Its vertex GLSL
is 75,804 bytes with SHA-256
`e71955b9989f08f7ed2a11981ce7397e8a18ebd14c88455665aaccba0a18aeb0`.
The retained runtime cache has one exact vertex and fragment source
match, pair 55, with a 120,796-byte raw-index Metal vertex translation.
The replay identifies the bound GLSL. The archived MSL is source
corroboration and supplies no GPU machine-code or compiler timing proof.

The recorded shader loads five packed input registers and runs the
full PICA vertex program for both the actual corner and the
triangle's first corner where quaternion correction needs it.
The aligned-float candidate retains those two evaluations and the
original index stream. An aligned float attribute fully inside one
16-byte texel can load and reinterpret the same component words
from that fetch. Other cases fall through to the exact original
decoder. The bit-pattern model checked 81,920 eligible inputs,
including signed zero, infinities, NaNs and subnormal encodings.

[Exact pipeline and source binding](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/bound-vertex/private-build/physical-bound-vertex-20261120-134536/dominant/BINDING.json) ·
[Source identity for the aligned-float candidate](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/aligned-vertex-floats/SOURCE-STAGED.json)

Private 1119.133 ran one off/on/off comparison for that single vertex
source. It kept the color clear and striped-copy page notices active
in every arm. All three 1,370-refresh runs used native Metal,
FastInterp at 100% guest CPU, Adaptive Frame Skip off and audio on.
Guest work matched at all selected windows, including 25,440 draws
and 61,231,680 corners using the target vertex source. The ON log
recorded generation of the 76,445-byte changed source. There were
zero shader translations and new pipeline creations in the
measured heavy window. Both terminal LCDs matched the Metal control
byte for byte. Main Cara stayed at 1119.108, and the previous
private app was restored.

| Refreshes 721–840 | Metal off | Alignment variant | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 20.015 | 19.473 | 20.156 | 16.710 |
| Queue admission, elapsed ms per refresh | 3.060 | 2.350 | 3.032 | |
| Full replay elapsed, ms per refresh | 31.669 | 20.843 | 19.862 | 17.090 |

The heavy-window result is 0.541 ms ahead of the faster control,
with 0.141 ms of control drift. It remains 2.763 ms behind the
retained GLES reference. The candidate had four of 120 heavy
refreshes within 16.667 ms. The CPU proof counter recorded zero
inputs where alignment was guaranteed for every index solely from
offset and 16-byte stride alignment. Actual indices may still
satisfy the shader guard on other layouts. This run does not count
those invocations, so it cannot attribute the timing improvement
to the single-fetch branch. The faster full-replay control also
outperformed the candidate. Leave the variant disabled.

The next decoder comparison needs the live attribute format,
stride and offset together with the referenced indices' address
residues. That establishes whether the guarded fetch covers a
material share of real inputs before another timing comparison.

[Same-build timing comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/aligned-vertex-floats/private-build/physical-aligned-vertex-floats-20261120-134908/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/aligned-vertex-floats/private-build/physical-aligned-vertex-floats-20261120-134908/LCD-CHECK.json)

### Luigi Gate actual packed input layout and interleaved fetches

Private 1119.134 measured the indices and packed layouts used by
the exact dominant vertex source in refreshes 721–840. The observer
followed the original raw-index stream, including the element width
and rebasing, and counted actual and quaternion-reference indices
separately. Its timing includes the CPU observer. The replay matched
selected guest work and both terminal LCDs with FastInterp at 100%
guest CPU, Adaptive Frame Skip off and audio on.

All 25,440 target draws used topology code 3 and a 28-byte attribute
stride. The trace covered 61,231,680 actual and 40,821,120 reference
evaluations. The 9,120 draws with 8-bit indices supplied 1,373,760
actual corners. The 16,320 draws with 16-bit indices supplied
59,857,920. Each of the five recorded attributes was always
four-byte aligned. Referenced addresses used all four word positions
in the 16-byte texels.

| Shader register | Format | Offset modulo 16 | Stride |
| --- | --- | ---: | ---: |
| 0 | Float32 × 3 | 0 | 28 |
| 1 | Signed 8-bit × 3 | 12 | 28 |
| 2 | Signed 16-bit × 2 | 0 | 28 |
| 3 | Signed 16-bit × 2 | 4 | 28 |
| 4 | Unsigned 8-bit × 4 | 8 | 28 |

Exactly 51,177,120 of the 102,052,800 float-triplet evaluations fit
inside one texel. This resolves the earlier aligned-float trial's
coverage gap. Its zero lower bound came from requiring every index
to have alignment guaranteed by a 16-byte stride. The observed
stride is 28 bytes. These are counts of the evaluations requested
by the source. Hardware fetches and reused shader work are separate
measurements.

The new grouped-fetch candidate checks the exact shader source and
all five absolute attribute offsets relative to the first. It uses
two or three texel reads to decode the guarded 28-byte record,
preserves all five register values, and falls through to the original
decoder if any field differs. It keeps the actual vertex and
quaternion-reference evaluations and original index input. The CPU
model matched all five decoded attributes against a separate
little-endian decoder across 8,192 cases, including texel and
texture row boundaries.

[Actual packed layout and index residues](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-layout/private-build/physical-vertex-layout-20261120-135638/LAYOUT-REPORT.json) ·
[Candidate source identities](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/interleaved-vertex/SOURCE-STAGED.json)

Private 1119.135 tested the guarded decoder off/on/off on the same
1,370-refresh physical M4 replay. The guard matched all 61,231,680
target corners, confirming the full absolute offsets as well as
the measured residues. The ON log recorded the changed source.
Timing runs left the index observer disabled. Each arm used
FastInterp at 100% guest CPU, Adaptive Frame Skip off and audio on,
and matched the selected guest state, draw and transfer counts,
and both terminal LCDs. The heavy window had no new translations
or pipeline creations.

| Refreshes 721–840 | Metal off | Grouped fetches | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 19.781 | 19.599 | 20.166 | 16.710 |
| Queue admission, elapsed ms per refresh | 2.572 | 2.149 | 2.940 | |
| Display-site queue wait, elapsed ms per refresh | 0.785 | 0.500 | 0.955 | |
| Copy-site queue wait, elapsed ms per refresh | 1.119 | 1.381 | 1.251 | |
| Full replay elapsed, ms per refresh | 19.868 | 20.400 | 19.987 | 17.090 |

The heavy-window improvement over the faster control was 0.183 ms.
The controls drifted by 0.385 ms. The full replay took longer
with the variant in this bracket. The measured heavy window
still trails GLES by 2.889 ms. The source-level reduction in
texel reads does not establish a GPU fetch or vertex-stage timing
improvement. Leave the variant disabled. Main Cara stayed on
1119.108 and the prior private app was restored.

[Grouped fetches timing comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/interleaved-vertex/private-build/physical-interleaved-vertex-20261120-135913/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/interleaved-vertex/private-build/physical-interleaved-vertex-20261120-135913/LCD-CHECK.json)

### Luigi Gate quaternion-reference specialization

Private 1119.136 recorded the boolean uniforms supplied to the exact
dominant packed vertex source. In refreshes 721–840, all 25,440
target draws selected `b14=true` and `b0=false`. Those draws
submitted 61,231,680 actual corners and requested 40,821,120
first-corner quaternion evaluations. The counts describe source
evaluation requests. GPU instruction counts and any reuse by the
compiler or hardware are separate measurements.

Under those uniform values the captured vertex program starts at
PICA PC 218, calls the routine beginning at PC 26, and jumps at
PC 227 to the tail at PC 499. That tail writes other outputs but
leaves the quaternion intact. Its reference quaternion needs
only packed input register 1 and the original uniform inputs.
The specialized function keeps the same ordered arithmetic and
conditional quaternion writes. The actual vertex keeps its full
original program. The existing dot product and sign correction
are unchanged, and other uniform combinations still run the
full reference program.

The source derivation is limited to the verified shader hash and
the observed boolean branch. An initial analysis of an unobserved
branch stopped on a nested dispatcher. The staged candidate
keeps that branch on the original path. The inverse source check
restored the entire original shader byte for byte.

[Actual draw uniforms and reference counts](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/quaternion-profile/private-build/physical-quaternion-profile-20261120-140511/off/metal-quaternion-profile.csv) ·
[Exact source derivation and branch evidence](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/quaternion-specialization/EDIT.json)

Private 1119.137 ran each arm of an off/on/off comparison once.
The 77,638-byte specialized vertex source was generated only
in the ON arm. Its guard matched all 40,821,120 requested reference
evaluations in the heavy window. All runs completed 1,370 refreshes
with FastInterp at 100% guest CPU, Adaptive Frame Skip off and
audio on. Selected guest state and recorded draw/transfer work
matched. Both terminal LCDs were byte-exact against the Metal
control. The heavy window contained no new shader translations
or pipeline creations.

| Refreshes 721–840 | Metal off | Specialized reference | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 19.625 | 19.702 | 20.085 | 16.710 |
| Queue admission, elapsed ms per refresh | 2.626 | 2.324 | 3.166 | |
| Full replay elapsed, ms per refresh | 31.621 | 20.455 | 19.812 | 17.090 |

The specialization cut queue wait by 0.301 ms per refresh against
the faster heavy-window control. Elapsed rose by 0.078 ms and the
controls differed by 0.460 ms. The candidate remains off.

A field-name collision in the post-exit validator paused the run
after ON. The two completed native captures passed the corrected
offline validator and were reused. The device was restored and
the same candidate binary reinstalled for the closing OFF alone.
This interruption limits the time-control interpretation. The
previous private app was restored at completion and main Cara
stayed on 1119.108.

[Matched timing and recovery receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/quaternion-specialization/private-build/closing-quaternion-specialization-20261120-141307/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/quaternion-specialization/private-build/closing-quaternion-specialization-20261120-141307/LCD-CHECK.json)

### Luigi Gate transfer byte ownership on Metal and GLES

Private 1119.138 captured the same ordered 1,200 texture copies and
1,440 display transfers in refreshes 721–840 on both M4 renderers.
The join matches refresh index, request order, source and destination
addresses, and the compared transfer registers exactly. Both replays
used the same checkpoint, FastInterp at 100% guest CPU, Adaptive
Frame Skip off and audio on. Selected work and terminal pixels
matched the respective controls. The trace adds I/O inside observed
calls, so its timings are diagnostic.

GLES accelerated all 2,640 requests. The trace identifies the
validated source and published destination cache surfaces and
counts zero pixel reads or downloads during those accelerated calls.
GLES used GPU surface remapping 720 times inside texture copies.
This trace does not identify every dirty owner before GLES cache
validation or establish driver completion time.

Metal's copy resolver recorded raw GPU buffers as the source of
all 1,200 copies. For display, 480 requests had raw buffer owners,
240 had texture owners and 720 described a mixed ownership map
while using the validated native color path. It recorded 388
copy-site and 150 display-site queue waits. Every waited-on command
was a draw and had a different command identity from the recorded
source writer. The measurements are 1.182 ms of copy admission wait
and 0.420 ms of display admission wait per refresh. The trace does
not remove indirect predecessor or destination hazards.

The largest repeated copy signature extracted 416 rows of 64 bytes
with a 512-byte source stride from the immediately prior native
display output, then wrote 26,624 dense bytes to a disjoint VRAM
range. Its 240 calls made 176 admission waits, totaling 0.601 ms
per refresh in the diagnostic. This wait occurs while claiming a
separate command slot. Both encoded operations can share a slot
only if the copy source lies strictly within the staged producer's
raw output and its destination is disjoint. The candidate retains
both writes and uses the existing flush path for any other consumer.

The first GLES cache-source candidate did not reproduce its archived
object. The final build used the byte-verified GLES rasterizer object
for instrumentation. An outdated post-link marker check was corrected
before signing the exact linked executable. Neither build issue ran
an emulator. The preflight also identified and closed only the exact
previous private app process before the one diagnostic pair.

[Matched ownership and wait trace](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/transfer-lineage/private-build/physical-transfer-lineage-20261120-142330/LINEAGE-REPORT.json) ·
[Joined-transfer source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/joined-transfer/SOURCE-STAGED.json)

Private 1119.139 tested the candidate in one off/on/off bracket.
All three M4 runs completed 1,370 refreshes with FastInterp at 100%
guest CPU, Adaptive Frame Skip off and audio on. The new path
staged 480 native display outputs, joined 240 producer/copy pairs,
and submitted the other 240 display transfers alone. Both encoded
operations and both original byte publications remain in a joined
command. Selected guest work, transfer payloads and both independently
checked terminal LCDs matched. The heavy window had no shader
translations or new pipeline creations.

| Refreshes 721–840 | Metal off | Joined transfer | Metal off again | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed, ms per refresh | 19.646 | 20.151 | 19.858 | 16.710 |
| Copy-site wait, ms per refresh | 1.121 | 0.740 | 1.127 | |
| Display-site wait, ms per refresh | 0.829 | 1.457 | 0.722 | |
| All admission wait, ms per refresh | 2.655 | 2.792 | 2.543 | |
| Full replay elapsed, ms per refresh | 19.811 | 19.587 | 19.834 | 17.090 |

Copy-site wait fell by 0.381 ms per refresh against the faster
heavy-window control. Display-site wait rose by 0.627 ms and
overall admission wait grew. The heavy window was 0.504 ms slower
than the faster control, with 0.212 ms control drift. The full
replay showed a smaller mean in this one bracket. The tested
path remains disabled. Main Cara stayed at 1119.108 and the
previous private app was restored.

[Same-build comparison and operation counts](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/joined-transfer/private-build/physical-joined-transfer-20261120-142754/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/joined-transfer/private-build/physical-joined-transfer-20261120-142754/LCD-CHECK.json)

### Luigi Gate direct dispatch for the dominant vertex path

The matched transfer trace showed that all sampled copy and display
admission waits had a draw at the queue head. The same scene's
stage counter combines vertex execution and tiling. One verified
packed vertex shader supplied roughly 65% of the submitted
corners in the blocking sample. The trace cannot partition those
combined intervals into shader execution and tiling time.

Private 1119.140 tests the exact captured shader's common branch
without its outer program-counter dispatcher. The prior uniform
trace places all 25,440 draws of this shader on that branch
(`b14=true`, `b0=false`). Its original route starts at PC 218,
calls the full unchanged routine at PC 26, then transfers control
to the linear tail at PC 499. The new branch copies every data
operation and call in the same order. It preserves both the actual
and full reference evaluations, all outputs and the original
quaternion sign rule. Other uniforms take the original dispatcher.
The source proof is gated to the exact captured shader hash and
reverses the patch to recover every original source byte. The
initial source checker rejected a case boundary at PC 499. A
subsequent check verifies that exact fallthrough before accepting
the candidate.

The same comparison retains the prior color-clear and copy-page
work, and leaves the joined-transfer and prior shader variants
disabled. The benchmark records total queue admission wait by
producer, elapsed refresh time, and completed GPU-command spans.
The latter overlap and are useful for comparison only with that
scope and the command counts attached.

[Source derivation and eligible guest program path](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-dispatch/EDIT.json)

The physical M4 replay completed all 1,370 refreshes for each
case with FastInterp at 100% guest CPU and Adaptive Frame Skip
off. Both terminal LCDs matched the retained reference byte
for byte. The heavy window (refreshes 721–840) issued 67,410
draws, 1,200 texture copies, 1,440 display transfers and 2,824
draw group submissions in each Metal case. The candidate
executed its direct path for 102,052,800 vertex evaluations.

| Metric | Metal OFF | Metal ON | Metal OFF closing | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Heavy window, ms per refresh | 19.828 | 20.014 | 19.688 | 16.710 |
| Total Metal queue admission wait, ms per refresh | 2.799 | 2.794 | 2.366 | |
| Full replay, ms per refresh | 19.748 | 20.557 | 19.845 | 17.090 |

The direct path was slower than both controls. Copy-side waits
increased while display-side waits decreased. Total admission
wait did not improve over the closing control. Leave the
candidate disabled. The private app was restored after testing.

[Replay comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-dispatch/private-build/physical-vertex-dispatch-20261120-143336/COMPARISON.json) ·
[Terminal LCD verification](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-dispatch/private-build/physical-vertex-dispatch-20261120-143336/LCD-CHECK.json)

### Luigi Gate decoded texture residency batches

The GLES texture-copy path finds a source and destination surface, issues
the blit, and invalidates the destination through its surface cache.
Metal's checked transfer path publishes each written stripe to preserve
guest byte ownership. It used to run a separate decoded-texture cache
search per stripe even though the stripes are regular and the only
cache mutation is eviction.

Private 1119.141 tests one ordered cache traversal bounded by the exact
transfer footprint. A half-open overlap check evicts entries intersecting
a written stripe and keeps entries entirely in untouched gaps. The
published ownership ranges, page notices, encoded copies, and submission
dependencies are unchanged. The same switch reuses an identical pair of
draw attachment invalidations until the next decoded texture insertion.
The prior result with 64-entry draw groups showed higher queue wait, so
this comparison preserves the 32-entry group limit and all draw
submissions. It keeps the direct vertex branch and joined transfers off.

The standalone byte-range oracle matched an explicit stripe-by-stripe test
in 2,822,274 interval comparisons, including boundary and gap cases. The
signed experiment changes only the draw-lane object relative to the prior
private build. The first device preflight stopped before installation
when it found the older private process. Its verified identity was
cleared before the replay attempt.

[Source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/residency-batch/SOURCE-STAGED.json) ·
[Byte-range oracle](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/residency-batch/private-build/run-rows-oracle.log)

All three physical M4 cases completed 1,370 refreshes with FastInterp
at 100% guest CPU, Adaptive Frame Skip off and audio enabled. The
independent terminal check matched both LCDs byte for byte to the
retained Metal reference. The measured window retained 67,410 draws,
2,824 draw groups, 1,200 texture copies and 1,440 display transfers per
case. It made zero shader translations and zero new render pipelines.

| Refreshes 721–840, ms per refresh | Metal OFF | Metal ON | Metal OFF closing | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed | 19.824 | 20.273 | 20.432 | 16.710 |
| Total queue admission wait | 2.697 | 2.920 | 2.891 | |
| Copy-site admission wait | 1.113 | 1.168 | 1.240 | |
| Display-site admission wait | 0.870 | 0.960 | 0.867 | |
| Draw recording cache invalidation span | 0.019 | 0.011 | 0.018 | |
| Full replay elapsed | 19.880 | 19.878 | 19.920 | 17.090 |

The active build reused 62,818 draw invalidation pairs and consolidated
960 stripe batches. This removed 398,400 per-stripe invalidation calls,
including calls outside the decoded residency aperture that would have
returned early. It did not reduce guest writes or GPU draw and transfer
counts. Draw-record invalidation saved under 0.01 ms per refresh. The
heavy-window result landed within 0.608 ms of control drift and total
admission wait rose relative to both controls. The active build missed
the 16.7 ms goal. Leave the experiment disabled. Main Cara was untouched,
and the previous private app was restored.

[Matched replay metrics](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/residency-batch/private-build/physical-residency-batch-20261120-144142/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/residency-batch/private-build/physical-residency-batch-20261120-144142/LCD-CHECK.json)

### Luigi Gate matched draw stages and native scissor coverage

Private 1119.142 used the same draw-stage counter sampler in all three
M4 runs. Matching by sample sequence, refresh, target and the complete
ordered draw shape yielded 88 common pass samples. Of these, 25
blocked a copy or display submission in at least one run. Pipeline
object addresses were used only within their own process. The first
Metal control accumulated 21.171 ms of vertex plus tiling and 10.434 ms
of fragment work over those 25 groups. The second control measured
21.455 ms and 10.298 ms. The hardware counter reports vertex and
tiling together. The sampled intervals are not a partition of the
Metal-versus-GLES wall-time difference.

In refreshes 721–840, every host queue admission wait in the three
Metal runs was waiting for an older draw command. The opening control
charged 6.956 ms of emulation-thread CPU per refresh to PICA handling
and 2.361 ms to GSP queue requests within HLE. The retained matched
GLES numbers were 4.315 and 0.356 ms. These CPU scopes describe where
work ran and cannot be added to elapsed queue waits to predict a gain.

The candidate deletes the sole scissor discard in one exact captured
fragment shader when the existing Metal hardware scissor lies inside
the shader's include box. The hash check and a distinct source revision
protect the original path. It leaves the original rectangle, vertex
work and shader depth export intact. The inverse edit restores the
byte-exact fragment source. 20,640 heavy-window draws used the variant.

| Refreshes 721–840, ms per refresh | Metal OFF | Metal ON | Metal OFF closing | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed | 19.833 | 19.959 | 20.062 | 16.710 |
| Queue wait | 2.886 | 2.797 | 2.551 | |
| Full replay elapsed | 19.839 | 20.006 | 19.971 | 17.090 |

The fragment stage summed to 10.903 ms across the 25 matched ON groups,
compared with 10.434 and 10.298 ms in the controls. The candidate did
not deliver a consistent stage, queue or wall-time improvement and
remains disabled. These are instrumented runs. All three completed
1,370 refreshes with FastInterp at 100% guest CPU, Adaptive Frame Skip
off and audio on. Selected guest state and draw and transfer counts
matched. Both terminal LCDs independently matched the Metal reference
byte for byte. The device preflight paused before installation, and
the previously authorized exact app processes were closed before the
test. The main app version stayed at 1119.108, and the prior private
app version 1119.109 was restored.

The heavy section produced zero shader translations or new pipelines.
Every Metal refresh there exceeded the frame budget, compared with
66 of 120 for GLES. The private relink also missed the earlier build's
learned cache at startup. Separate stalls at refreshes 709 and 882
were about 343–347 ms and 269–273 ms and had active translations and
pipeline builds. That cache-miss result is specific to the private
build and does not establish the main app's cache behavior. The
sustained draw-queue slowdown persists independently of those stalls.

[Matched GPU-stage samples](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/scissor-native/private-build/physical-scissor-native-20261120-145705/MATCHED-STAGES.json) ·
[Replay metrics](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/scissor-native/private-build/physical-scissor-native-20261120-145705/COMPARISON.json) ·
[Compile and queue attribution](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/scissor-native/private-build/physical-scissor-native-20261120-145705/HITCH-ATTRIBUTION.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/scissor-native/private-build/physical-scissor-native-20261120-145705/LCD-CHECK.json)

### Physical M4 counter capability and GLES vertex preparation

Private 1119.143 labeled the same sampled draw groups and enumerated
the Apple M4 GPU's public Metal counters during Luigi Gate. The
device advertised the timestamp set with one GPUTimestamp counter.
Stage-boundary sampling is supported and draw-boundary sampling is
unavailable. There is no vertex-cycle or tiler-only counter in the
advertised set. The separate Xcode Instruments attach failed to find
the verified private process. Instruments subsequently listed the iPad
as offline while CoreDevice could still install and launch the app.
No Instruments shader trace was produced.

The physical replay completed 1,370 refreshes with FastInterp at
100% guest CPU, Adaptive Frame Skip off and audio on. Both terminal
LCDs matched the retained Metal reference byte for byte. The profiled
heavy window averaged 19.488 ms versus 16.710 ms in the retained GLES
control. Twenty complete draw groups blocking copy or display
submission accumulated 16.753 ms of combined vertex and tiling
intervals and 8.272 ms of fragment work. These are sampled group
totals. The largest observed display wait was 1.020 ms behind
sample 15360 at frame 721 before presentation. That 32-draw group
is an exact target for a shader-profile capture once Xcode can access
the M4. No renderer default or shader was changed by this observer.

The matched GLES slice had 67,410 packed indexed-input draws, 90.73
million submitted corners and 58.27 million input records. Its
optional direct hardware-indexed, lit-pair and transform-feedback
routes had zero hits. The GLES prepared-index improvement reduces
CPU input preparation and lets the shader read the same packed GPU
inputs. The earlier measured 6.748 to 0.709 ms input-preparation
improvement applies to a separate opening replay. Texture surface
remaps and vertex-input caching do not separate vertex shader and
tiling time.

[Counter and stage findings](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-tiling/private-build/physical-vertex-tiling-20261120-150426/ATTRIBUTION-DECISION.json) ·
[Terminal LCD proof](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-tiling/private-build/physical-vertex-tiling-20261120-150426/LCD-CHECK.json)

### Exact Metal vertex upload lookup hint

The physical counter replay measured 1.369 ms per refresh in vertex
input preparation and 1.376 ms in draw uploads. All 67,410 recorded
draws kept vertex work on the GPU. The warmed 120-refresh window
reused 133,649 resident vertex or index uploads with 1,171 misses
and zero upload arena wait. It issued 240 GPU retile operations,
480 raw detiles and 720 native color transfers. Host upload cost
includes validation and uniforms alongside mesh snapshot lookup.

The original immutable vertex texture lookup scans the complete
snapshot to hash it, then compares its bytes with the cached copy.
Private 1119.144 tests a 128-slot hint using size and layout metadata
and five bounded sample words. A hit still requires full byte and
metadata equality. A hint miss falls through to the original hash
lookup. Entries remain immutable, and hints are dropped before
their referenced entry is evicted. The cache budget, LRU policy,
guest reads, raw GPU indexing, draw and transfer submissions and
command completion checks are kept. The archived upload object
recompiled byte for byte before the candidate was linked and signed.

[Source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-hint/SOURCE-STAGED.json)

| Refreshes 721–840, ms per refresh | Metal OFF | Hint ON | Metal OFF closing | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed | 20.083 | 19.985 | 20.033 | 16.710 |
| Draw-upload host span | 1.401 | 1.266 | 1.428 | |
| Total queue admission wait | 3.031 | 2.807 | 2.729 | |
| Emulation-thread CPU | 16.080 | 16.246 | 16.376 | |
| Full replay elapsed | 19.971 | 19.838 | 19.920 | 17.090 |

The hint matched 556,362 requests across the full replay, avoiding
full hashing on 6,851,452,928 bytes of input snapshots while still
comparing those bytes for equality. The remaining 640,638 requests
used the original hash path. These are input bytes covered by the
skipped hash, not measured DRAM traffic. The timed upload work fell
by 0.135–0.161 ms per refresh. The heavy-window improvement over the
faster control was 0.048 ms, below the 0.050 ms control drift. Total
queue wait and emulation-thread CPU landed between controls. Keep
the candidate opt-in until a wider comparison establishes a replay
benefit.

All three M4 runs completed 1,370 refreshes with FastInterp at 100%
guest CPU, Adaptive Frame Skip off and audio on. Guest work, draw
groups, GPU copies and both terminal LCDs matched the retained Metal
reference. Both original application versions were restored or
retained. The first preflight stopped before installation when two
Cara processes appeared. Their exact previously authorized process
identities were verified and closed before the only native bracket.

[Upload hint replay](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-hint/private-build/physical-vertex-upload-hint-20261120-151013/COMPARISON.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-hint/private-build/physical-vertex-upload-hint-20261120-151013/LCD-CHECK.json)

### Xcode recovery and the frame 721 Metal capture

Xcode 27.2 saw the iPad Pro M4 over USB after a CoreDevice details
query brought up the existing paired developer tunnel. Developer
Mode and disk-image services were already available. No pairing
or security setting was reset. The Instruments Game Performance
recording then attached to the exact private Cara PID. Its original
save exceeded the runner's finalization allowance. The retained raw
data imported successfully, but the export contained 2.744 seconds
of startup, no target command label, and no rows in either shader
activity table. Those records cannot split the target GPU interval.

The follow-up used Apple's on-device capture API to record the
single native command that begins at sample 15360, at guest refresh
721 before present. The runner exported the 32-draw command as
`luigi-gate-721.gputrace`, with 392 files and 68,157,269 payload
bytes. Its complete draw shape and 256×416 attachment extent
match the command in the earlier attached run. The archived draw
group object's first source basis failed byte reproduction and
was retained as a failure. The signed capture instead adds
hooks before append and after commit in the verified draw lane.
It preserves the original GPU commands and guest writes.

The capture replay completed 1,370 refreshes with FastInterp at
100% guest CPU, Adaptive Frame Skip off and audio on. Both terminal
LCDs match the Metal reference byte for byte. The top-level
supervisor reported a post-exit timeout after the native run and
trace export. Offline verification of the retained outputs passed
the draw-shape, selected guest work, screen and trace inventory
checks. Both original app versions were retained or restored.
The capture run's wall time includes debugger recording overhead
and is unsuitable for a performance comparison.

The trace was opened in Xcode for replay on the same physical
M4. Vertex shader versus tiling attribution requires the Metal
debugger's profiling results. No renderer change is justified by
the combined stage timestamps alone.

[Scoped capture and retained validation](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gate-gpu-capture/private-build/physical-gate-gpu-capture-20261120-152246/RETAINED-CAPTURE-VERIFIED.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gate-gpu-capture/private-build/physical-gate-gpu-capture-20261120-152246/LCD-CHECK.json) ·
[Apple GPU trace replay](https://developer.apple.com/documentation/xcode/replaying-a-gpu-trace-file)

A separate source-binding pass matches this capture to the prior
source-observed replay by sample number, draw order, draw shape
and the pattern of equal pipeline objects within each run.
Three of the five pipeline partitions use the same captured
vertex source, SHA-256 `e71955b9989f08f7ed2a11981ce7397e8a18ebd14c88455665aaccba0a18aeb0`.
That source accounts for 82,263 of the group's 82,845 submitted
corners. The count establishes shader incidence in the target
group. The profiler still needs to measure execution and tiler
pressure independently.

[Exact capture draw partitions and shader IDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/gate-gpu-capture/private-build/physical-gate-gpu-capture-20261120-152246/CAPTURE-GROUP-SHADERS.json)

### Xcode counters and the static vertex branch

The physical M4 Xcode export identifies `CaraGate/721/15360` and
`MTLRenderCommandEncoder 1`, matching the retained 32-draw capture.
Instruction Throughput Limiter was 25.54%, Integer and Conditional
Limiter 21.84%, Cull Unit Limiter 16.61%, Clip Unit Limiter 1.55%,
and Tiling Block Utilization 0.02%. The encoder submitted 27,615
primitives, matching the group's corner count divided by three.
Utilization and limiter percentages measure different things and
cannot partition elapsed time. The export has no Shader Profiler
Time column. These values support a vertex instruction experiment
ahead of changing tiling or primitive coverage.

Private 1119.146 chooses a standalone specialized vertex source only
when the complete original source matches the captured hash, the
raw-index path is active and the live uniform snapshot selects
`b14=true, b0=false`. The source key includes that condition.
The selected entry and the three reachable helpers retain the
proven ordered operations, all output values and both full
vertex evaluations, including the quaternion reference. The
generic source handles every other shader or uniform state.
The original source is 75,804 bytes and the chosen source is
10,479 bytes. The earlier in-shader branch kept the generic
program compiled into the same shader. The new version makes
this a separate pipeline source.

[Counter review and command identity](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-static-branch/COUNTER-REVIEW.json) ·
[Exact source proof](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-static-branch/EDIT.json)

**Physical M4 OFF → ON → OFF.** The Gate replay held FastInterp at
100% guest CPU with Adaptive Frame Skip off. Selected guest execution and
graphics work matched, including 61,231,680 actual vertex evaluations and
40,821,120 quaternion reference evaluations in the target shader during
refreshes 721–840. At the terminal capture, both LCDs matched byte for byte.
The private build was restored after the test.

| Refreshes 721–840, ms per refresh | Metal OFF | Metal ON | Metal OFF | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed | 19.431 | 18.550 | 19.855 | 16.710 |
| Metal queue admission, elapsed | 2.552 | 1.446 | 2.452 | — |
| Emulation-thread CPU | 15.876 | 16.018 | 16.428 | 10.319 |
| FastInterp and guest memory CPU | 5.904 | 5.984 | 6.141 | 5.365 |
| PICA command CPU | 6.898 | 6.934 | 7.098 | 4.315 |
| GSP queue request CPU, inside HLE | 2.355 | 2.363 | 2.439 | 0.356 |

Metal ON beat the faster Metal control by 0.881 ms against 0.424 ms
control drift. Queue admission was 1.006–1.106 ms shorter, and the
emulation-thread CPU time remained within the controls. There were zero
new shader translations or pipeline creations in this window. These
measurements support lower elapsed queue pressure in this replay. The
sum of retired command-buffer GPU spans increased and cannot establish
lower shader-stage GPU time. The shader is specific to one verified
source and state and remains off by default. The full elapsed target
remains approximately 16.7 ms. The retained GLES run coalesced 41 host
presentations across the full replay, while Metal coalesced zero.

The current Metal ON replay used 5.699 ms more emulation-thread CPU
per refresh than retained GLES. PICA commands account for 2.619 ms of
that difference and GSP queue requests another 2.007 ms on the same
5,280 requests. FastInterp and guest memory account for 0.619 ms.
GSP is nested inside HLE. Queue admission is elapsed and cannot be
added to these CPU costs. The M1 hardware trace covered a separate
lab replay. Its counter categories apply to that scoped M1 thread.

[Physical comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-static-branch/private-build/physical-vertex-static-branch-20261120-160113/COMPARISON.json) ·
[Two LCD checks](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-static-branch/private-build/physical-vertex-static-branch-20261120-160113/LCD-CHECK.json) ·
[Exact-window CPU ledger](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-static-branch/private-build/physical-vertex-static-branch-20261120-160113/CPU-LEDGER.json)

**Separate M4 CPU Counters recording.** Xcode recognized the physical
iPad and exposed the guided CPU Bottlenecks configuration. On two
attempts, Instruments rejected the PID returned by CoreDevice. The
second attempt verified that the private Cara PID was live on the iPad
immediately before recording. The replay completed and matched its
selected guest work and terminal pixels. Instruments exited 21 and
produced no trace, so no M4 hardware-counter breakdown is available.
The first attempt also hit a validator error because the diagnostic
replay did not have its own OFF arm. The reviewed runner uses the sealed
OFF receipt. Both attempts restored the previous private build.

[Recorder output](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-apple-fastinterp-profile/physical-m4-gate-counters-20261120-160719/on/record.log) ·
[Replay parity](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-apple-fastinterp-profile/physical-m4-gate-counters-20261120-160719/REPLAY-PARITY.json) ·
[Restore receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-apple-fastinterp-profile/physical-m4-gate-counters-20261120-160719/RESULT.json)

### Shared Metal ownership publication

The next private comparison keeps the measured vertex branch enabled
in every arm. It changes the ownership path used by both PICA draws and
GSP transfers. The publisher reuses an exact interval node when the
same byte boundaries are already present and a replacement does not
join a neighbour. It can carry its ordered map cursor forward through
a sequence of exact stripes. Every new producer still passes coverage
and status validation. The replacement invalidates the corresponding
materialized guest readback range before installing the new producer.
Partial writes, interval merges and other mismatches use the existing
interval update.

A draw group with one publication record now assembles up to two
attachment writes in fixed local storage. Existing upstream
deduplication determines when the group has one record. Draw order,
command submission limits, payloads, guest timing and compositor work
stay fixed in the comparison.

The byte model passed 20,000 operations in both policy modes, including
disjoint stripes, neighbour merges, unsorted overlapping batches,
materialization and fault handling after invalid publication. Private 1119.147
links the two updated ownership objects and preserves the other
two objects from the previous signed archive by hash. Preparation
retained a missing-object receipt, a compile timeout, and a link
failure from using an older authority implementation. The final
component and signed build use the materialization-capable contract.

[Source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ownership-publication/SOURCE-STAGED.json) ·
[Byte correctness receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ownership-publication/component-materialization/RECEIPT.json) ·
[Signed build](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ownership-publication/private-build/SIGNED.json)

The physical M4 bracket passed with the same Gate checkpoint and
1,370 refreshes per arm. FastInterp ran at 100% guest CPU with audio
on and Adaptive Frame Skip off. The shader ran the same 102,052,800
actual and reference evaluations per heavy window. Guest work,
submit counts, payload bytes and both terminal LCD captures matched.
Each heavy window made zero runtime shader translations or new
render pipelines. The previous private app was restored.

| Refreshes 721–840, ms per refresh | Metal OFF | Metal ON | Metal OFF | Retained GLES |
| --- | ---: | ---: | ---: | ---: |
| Elapsed | 19.046 | 18.806 | 18.952 | 16.710 |
| Emulation-thread CPU | 16.441 | 16.088 | 16.420 | 10.319 |
| GSP queue request CPU | 2.395 | 2.037 | 2.394 | 0.356 |
| PICA command CPU | 7.121 | 7.149 | 7.111 | 4.315 |
| Draw ownership publication, elapsed | 0.086 | 0.067 | 0.087 | — |
| Queue admission, elapsed | 1.625 | 1.679 | 1.492 | — |

GSP saved approximately 0.357 ms of CPU against both controls.
The heavy window gained 0.147 ms against the faster Metal control
with 0.093 ms of control drift. PICA CPU and queue admission showed
no improvement. The retained GLES control coalesced 41 presentations
over its full replay. Metal still needs 2.096 ms of wall time to
match that heavy window. This version is the private working Gate
baseline for the next candidate. The exact replay variation remains
a diagnostic setting.

[Verified comparison and host scopes](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ownership-publication/private-build/physical-ownership-publication-20261120-161728/OWNERSHIP-RESULT.json) ·
[Both terminal LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/ownership-publication/private-build/physical-ownership-publication-20261120-161728/LCD-CHECK.json)

### Reuse native Metal vertex staging

The raw-index path allocated a CPU index image and vertex image for
each draw, then zero-filled both images before writing the guest
payload. Private 1119.148 reuses the existing per-draw binding storage
when the lane owns its only reference. A draw still holding the
storage prevents reuse, including nested preparation. The current
guest reads still overwrite the exact same payload ranges in the
same order. The new path explicitly clears the unused index header,
index tail, vertex alignment gaps and vertex tail. The layout starts
from an empty structure on every capture. GPU input layout, shader
execution, exact upload-cache comparisons and draw order are unchanged.

The signed image replaces one binding object. The prior draw,
draw-lane and ownership objects are reused by exact archive hash.
The comparison keeps the validated ownership publication and static
vertex shader enabled in every arm. It requires actual storage reuse
in the active arm, equal selected guest work and both terminal LCDs.

[Source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-staging-reuse/SOURCE-STAGED.json) ·
[Signed iPad build](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-staging-reuse/private-build/SIGNED.json)

The physical M4 replay passed selected guest-work and terminal LCD
parity in all three arms. Reused storage activated in the experiment.
Vertex preparation fell from 1.419–1.430 ms to 1.346 ms per refresh.
Elapsed time rose from 18.759–18.892 ms to 19.370 ms. The 95th
percentile rose from 21.394–21.526 ms to 25.283 ms, and the worst
warm-window refresh rose from 22.174–22.534 ms to 29.670 ms.
The slow run's cluster at refreshes 787–796 had zero shader
translations or pipeline creations. The hottest refreshes in that
cluster showed simultaneous increases in PICA and FastInterp CPU
time. This single comparison does not identify the source of that
variation. Vertex staging reuse remains off.

### Luigi Gate speed drops with the exact learned cache

Every staging bracket arm replayed three shader-translation hitches
at 709, 882 and 891. The test profiles had been seeded with the
older archive, while the linked build learned its own namespace.
A separate ordered replay used the exact same signed build with
vertex staging reuse off. It seeded only the three files produced
by the opening OFF replay. The replay retained the same input,
100% FastInterp, audio, disabled frame skip, guest work and final
LCDs. Both private device tests restored the previous build.

| Refresh | Older seed cache | Cache learned by the exact build |
| --- | ---: | ---: |
| 709 | 324.563 ms | 26.622 ms |
| 882 | 232.125 ms | 18.437 ms |
| 891 | 46.529 ms | 18.039 ms |

The measured range, 661–900, saw 22 translated-source disk hits
and zero runtime translations. Pipeline creation still occurred 25
times. The warm replay had zero recorded binary archive hits in
this range. The warmed 721–840 window averaged 18.635 ms, with
111 of 120 refreshes exceeding the 60 Hz budget. For comparison,
the first OFF replay's refresh 800 spent 4.836 ms in admission
behind older draws, with no shader translation or pipeline
creation. Its closing OFF control spent 4.825 ms waiting at that
same refresh. With its own cache, the slowest warm refresh was 721
at 23.995 ms, including 5.977 ms waiting behind draws. Refresh 824
recorded 6.110 ms of the same wait. This identifies a distinct
queue-pressure drop.
The learned-cache result applies to this private build and replay.
Driver cache warmth is uncontrolled and the main app was not used.

[Staging bracket per-refresh drops](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-staging-reuse/private-build/physical-vertex-staging-reuse-20261120-162402/SPEED-DROPS.json) ·
[Exact cache provenance](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-staging-reuse/private-build/physical-same-build-learned-20261120-162713/CACHE-INPUT.json) ·
[Learned replay per-refresh drops](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-staging-reuse/private-build/physical-same-build-learned-20261120-162713/SPEED-DROPS.json)

### Exact vertex-read plans and the remaining Metal stalls

The warmed Gate replay still spent 6.974 ms per refresh of
emulation-thread CPU in PICA graphics commands, versus 4.315 ms
in retained GLES. It had 68,610 PICA draw requests and 67,410 Metal
binding calls in the 120-refresh slice. The latter averaged 5.307 ms
per refresh of elapsed time including attachments and LUT work
(1.678 ms), input capture (1.388 ms), and vertex source resolution
(0.967 ms). GLES vertex preparation measured 0.630 ms with its own
scope. These host intervals overlap other measured phases and their
boundaries differ across APIs. They do not add up to recovered time.

Warm refresh 824 had no shader translations or pipeline creations.
It took 22.683 ms, including 6.110 ms of submission admission
waiting behind older draws. Copy callers experienced 5.095 ms of the
wait and display callers 1.015 ms. At refresh 721, 5.977 ms of the
23.995 ms refresh went to the same kind of queue pressure. These are
observed waits. Removing a wait at one call site can move it to a
later dependency.

Private 1119.149 memoizes the vertex input read plan rather than
the guest snapshots. Its bounded cache compares the entire vertex
attribute descriptor and the exact shader mapping, selected mask,
index bounds and unique-index count. A hit reuses the sizing, layout
and merged ranges. Guest index and vertex reads remain live, and
default attributes are read afresh. Unsupported layouts are never
cached. Mandatory shader, timer, audio and graphics work stays
enabled. Both policies share the extracted uncached plan builder.
The same-build bracket isolates the effect of retaining plans.

[Warmed CPU and queue ledger](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-plan-reuse/WARM-HOST-GAP.json) ·
[Source receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-plan-reuse/SOURCE-STAGED.json)

The 1119.149 bracket completed 1,370 refreshes in each arm with
FastInterp at 100% guest CPU, audio on and Adaptive Frame Skip off.
The tested plan cache hit 22,662 times and missed 44,748 times
(33.6%). The same guest work, draw and transfer counts, shader
evaluations and both final LCD captures matched.

| Refreshes 721–840, ms per refresh | Cache off | Cache on | Cache off again |
| --- | ---: | ---: | ---: |
| Elapsed | 18.821 | 19.111 | 18.765 |
| Vertex input capture elapsed | 1.384 | 1.423 | 1.428 |
| Emulation-thread CPU | 15.589 | 15.899 | 15.972 |
| Submission admission elapsed | 2.125 | 2.149 | 1.748 |
| 95th-percentile refresh | 22.055 | 21.934 | 21.693 |

The cache stays off. It lost 0.345 ms against the faster control
with 0.056 ms of control drift. There were zero shader translations
and pipeline creations in the measured heavy window in all arms.
The prior build's cache files were copied into each private test
profile. They missed uniformly outside the heavy window, where all
three runs made the same 22 translations between refreshes 661 and
900. The learned cache configuration includes CFBundleVersion in
its namespace, so a new build number incurs this cold path even
with the same prior learned files. The previously measured same-build
warm replay remains the reference for the shader-hitch improvement.

The attachment timing deserves its own ownership breakdown. The
warmed replay spent 1.431 ms per refresh in depth acquisition
across 67,410 calls, with 720 fused exact depth clears and 240
checked depth/stencil exports. The total covers both reused and new
attachments, so those numbers do not quantify the cost of allocating
a new backing or the speedup from keeping one resident. The next
discriminator should separate same-backing hits, clear-induced new
attachments and imports within that exact scope.

Device preflight first misidentified the stale private compatibility
process as main Cara. Mapping the exact executable URL to the
installed bundle corrected the identification. Both failed preflights
stopped before installation, the exact private process was then
cleared, and the bracket restored the prior private build.

[Matched plan-cache comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-plan-reuse/private-build/physical-vertex-plan-reuse-20261120-164549/COMPARISON.json) ·
[Per-refresh tails and shader work](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-plan-reuse/private-build/physical-vertex-plan-reuse-20261120-164549/SPEED-DROPS.json) ·
[Both final LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-plan-reuse/private-build/physical-vertex-plan-reuse-20261120-164549/LCD-CHECK.json)

### Depth attachment route attribution

The 1119.150 M4 diagnostic timed the complete attachment acquisition
and split it by route. It preserved the 1,370-refresh Gate replay at
100% FastInterp, audio on and Adaptive Frame Skip off. Selected guest
work and both terminal LCDs matched. Refreshes 721–840 made no new
shader translations or render pipeline creations.

| Depth route, refreshes 721–840 | Calls | Host elapsed ms per refresh |
| --- | ---: | ---: |
| Resident backing | 66,450 | 0.033 |
| Deferred exact clear | 720 | 0.035 |
| Checked depth import | 240 | 1.459 |
| Outer depth acquisition scope | 67,410 | 1.553 |

The import route spent roughly 0.741 ms per refresh inside reservation
and source resolution and 0.659 ms in the checked completion and
retirement interval. Those are nested host spans. A completion wait
can include an older command already in flight. Allocation across
all misses measured 0.041 ms. These measurements point to the import
dependency and the work on either side of it.

The 1119.151 candidate combines full tiled D24S8 detiling and depth
unpacking in one compute pass. It removes a private intermediate
buffer and retains the original normalization, stencil byte, error
word, two attachment-plane blits, and completion validation. Partial
imports, unsupported alignment and an unavailable fused pipeline use
the original stages. The first compile failed on ARC ownership of
direct thread-local Metal references. The retained correction uses
an owning C++ thread-local cache per device.

On the M1 GPU, the original two kernels and the fused kernel produced
matching depth and stencil bytes, padding and error words for five
cases, including the Gate-sized 256×416 backing and a nonzero input
offset. A narrower invalid-depth test exercised the error case.
This component test compares GPU output bytes and checks command
completion. It does not estimate M4 frame-time savings.

[Physical depth route ledger](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-route-timing/private-build/physical-depth-route-timing-20261120-165042/DEPTH-LEDGER.json) ·
[M1 GPU comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-import-fusion/m1-component/check.log)

The physical M4 comparison kept the ownership changes and static
vertex branch enabled in all three arms. All replays completed
1,370 refreshes with FastInterp at 100% guest CPU, audio on and
Adaptive Frame Skip off. Both final LCDs matched byte for byte.
Each heavy window issued the same 240 checked imports and had no
runtime shader translations or new render pipelines. The active arm
loaded the fused pipeline. The previous private app was restored.

| Refreshes 721–840, ms per refresh | Original | Fused | Original again |
| --- | ---: | ---: | ---: |
| Elapsed | 19.105 | 18.842 | 19.219 |
| Checked depth import | 1.339 | 1.236 | 1.293 |
| Import completion and retirement | 0.591 | 0.549 | 0.563 |
| Queue admission elapsed | 2.077 | 1.825 | 1.860 |
| 95th-percentile refresh | 21.813 | 21.893 | 21.893 |
| Full replay elapsed per refresh | 19.065 | 19.197 | 19.239 |

The candidate improved the heavy mean by 0.263 ms against the faster
control with 0.114 ms control drift. It saved 0.056–0.103 ms in the
import scope. The 95th percentile did not improve. The full replay
timing landed between controls, and all arms made 22 translations
in the surrounding captured range. Keep the candidate for further
private testing. This replay does not justify enabling it for every
title. Retained GLES measured 16.710 ms in the heavy window and
coalesced 41 host presentations across its replay.

The next uncovered dependency is on the input side. The route
diagnostic measured 0.741 ms per refresh in reservation and source
resolution. The general export counter measured 240 checked depth
exports and 0.675 ms per refresh in fallback export across the same
window. Counts align, but the general counter does not independently
bind an export to every import. An exact source-ownership join can
establish whether the producer and importer can share one checked
GPU command before publishing the attachment.

[Matched M4 comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-import-fusion/private-build/physical-depth-import-fusion-20261120-165509/COMPARISON.json) ·
[Both final LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-import-fusion/private-build/physical-depth-import-fusion-20261120-165509/LCD-CHECK.json)

### Keep the checked depth export on the import command

Private 1119.152 bound the 240 checked depth-export fallbacks
to individual import requests in the Gate window. Two imports per
refresh requested 307,200 bytes from mixed ownership. Each resolved
a 94,208-byte slice from a 256×416 D24S8 texture on the same Metal
queue. The diagnostic saw 239 completed producer leases and one
pending lease still tracked by the queue. No complete import was
owned by a single depth texture. The trace had no overflow and
both terminal LCDs matched the reference.

Private 1119.153 retains the prior fused import. For a single
completed depth-export piece, it verifies the exact writer, range,
resource, generation, queue and certified exporter. It then encodes
the original depth and stencil plane capture, checked packing and
tiled export on the import's command buffer. It uses the same
intermediate image layout as the original readback. The other
source bytes take their existing RAM or GPU ownership paths.
The command, producer and both error words must pass validation
before installing the resulting attachment. A pending, unverified
or additionally needed piece takes the original checked export.
The new path has one fewer command commit and avoids copying the
exported slice through the host.

The diagnostic preflight cleared only the verified private
compatibility app when it appeared after the preceding build restore.
Two compile failures in the join candidate exposed duplicated
archived headers. Both failed inputs and compiler logs were kept.
The final link reused the verified draw-lane object and rebuilt the
exporter with the canonical overlay headers.

[Bound import sources](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-source-binding/private-build/physical-depth-source-binding-20261120-170937/DEPTH-SOURCE-LEDGER.json) ·
[Signed checked-join build](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/SIGNED.json)

The M4 bracket ran the entire 1,370-refresh Gate replay with
FastInterp at 100% guest CPU, audio on and Adaptive Frame Skip
off. Selected guest work, original vertex evaluations, draw and
transfer counts, and both final LCDs matched. The joined route
replaced 239 of 240 checked readbacks. One import retained the
original fallback. The heavy window had zero shader translations
and new pipelines. The previous private app was restored.

| Refreshes 721–840, ms per refresh | Separate | Joined | Separate again |
| --- | ---: | ---: | ---: |
| Elapsed | 18.603 | 18.409 | 18.815 |
| Checked depth import | 1.340 | 0.909 | 1.271 |
| Reservation and source resolution | 0.706 | 0.110 | 0.654 |
| Checked import completion and retirement | 0.579 | 0.748 | 0.562 |
| Queue admission elapsed | 2.022 | 1.787 | 1.790 |
| 95th-percentile refresh | 21.504 | 21.391 | 21.463 |
| Full replay elapsed per refresh | 18.997 | 18.951 | 19.094 |

The join lowered the checked import path by 0.362–0.432 ms per
refresh while shifting some time into the remaining completion wait.
The game-window improvement versus the faster control was 0.194 ms
and the controls drifted by 0.212 ms. The route-level result supports
keeping the join in the private optimization stack. The whole-window
gain is within drift. It remains 1.699 ms behind retained GLES.

[Checked import join comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/physical-depth-export-import-join-20261120-171433/COMPARISON.json) ·
[Both final LCDs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/physical-depth-export-import-join-20261120-171433/LCD-CHECK.json)

### Joined depth path with the same-build learned cache

One private 1119.153 replay combined the checked depth join, fused
import, exact ownership publication, and static vertex branch. It
loaded the three cache files learned by the same signed executable.
The replay completed all 1,370 refreshes at 100% FastInterp with
audio on, Adaptive Frame Skip off and no EAGL context. Selected
guest work and both final LCD captures matched. The previous
private app was restored.

The heavy window averaged 18.102 ms per refresh and the full replay
averaged 17.266 ms. All 240 checked imports joined in this run. The
capture recorded 22 translated-source disk hits and no shader
translations across refreshes 661–900. The former translation
hitches at 709, 882 and 891 measured 28.619, 18.379 and 17.789 ms.
The steady window's 95th percentile was 21.403 ms and its worst
refresh was 22.078 ms, including 5.558 ms waiting for submission.
The 120-refresh mean is still 1.392 ms behind retained GLES.
The full-run means differ by 0.176 ms, with different host
presentation behavior. This was one ordered warmed replay and
driver cache warmth was uncontrolled.

[Exact warmed replay](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/physical-joined-depth-learned-20261120-171705/WARM-REPLAY.json) ·
[Per-refresh timings](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/physical-joined-depth-learned-20261120-171705/SPEED-DROPS.json)

### Frame budget and tail cost after the checked depth join

The warmed 1119.153 Gate replay averaged 18.102 ms across refreshes
721–840. Reaching 60 Hz requires 1.435 ms of elapsed improvement.
Saving 2.350 ms would bring the mean to 15.752 ms. The emulator
thread alone used 15.716 ms of CPU per refresh in this trace, so
that target requires CPU work reductions as well as shorter waits.
Subtracting the entire measured 1.633 ms of queue admission from
the mean as a budget exercise still gives 16.469 ms. This does
not assume the queue wait can all be eliminated.

| Warmed Gate, ms per refresh | Fastest 12 | Slowest 12 |
| --- | ---: | ---: |
| Elapsed | 16.453 | 21.369 |
| Queue admission behind draws | 0.335 | 4.701 |
| PICA command CPU | 6.872 | 7.023 |
| FastInterp and guest memory CPU | 5.886 | 6.067 |

Both tails averaged ten texture copies and twelve display transfers
per refresh. The slowest twelve averaged about two more draw groups.
No measured refresh translated shaders, created render pipelines or
used the old depth export fallback. The queue admission difference
is 4.366 ms inside a 4.916 ms difference in elapsed time. The oldest
tracked command was a draw in every admission wait. These ranks
describe the retained replay. They do not isolate which vertex,
fragment, or tiling operation controls the draw completion or
predict the savings from changing admission. The sustained CPU gap
still sits primarily in PICA command handling (6.971 ms Metal,
4.315 ms retained GLES).

[Verified tail and budget summary](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/depth-export-import-join/private-build/physical-joined-depth-learned-20261120-171705/TAIL-BUDGET.json)

### Fuse the export inside the joined command

Private 1119.154 uses the already-validated checked depth pack-and-tile
kernel only inside the joined import. This removes one compute pass
and the canonical depth scratch buffer from the same tracked command.
The retained kernel validates all copied rows, including bytes
outside the requested interval. The two plane blits, import shader,
source writer check, both error words and attachment publication
order stay in place. All previous measured changes were enabled
in every arm. The first compile failed on a missing logging include.
The signed build uses the corrected source and the checked kernel
from the retained component proof.

| Refreshes 721–840, ms per refresh | Separate export passes | Fused export | Separate again |
| --- | ---: | ---: | ---: |
| Elapsed | 18.283 | 18.068 | 18.478 |
| Checked depth import | 0.932 | 0.876 | 0.927 |
| Import completion and retirement | 0.775 | 0.705 | 0.729 |
| Queue admission elapsed | 1.877 | 1.502 | 1.742 |
| 95th-percentile refresh | 21.290 | 21.587 | 21.912 |
| Full replay elapsed per refresh | 18.939 | 19.031 | 18.961 |

The heavy mean moved 0.215 ms against the faster control, with
0.194 ms of control drift. The import scope gained 0.052–0.057 ms.
Neither the full replay nor the 95th percentile beat both controls.
The active arm used 240 joins. The opening and closing controls
made 239 and 237 joins and used their original checked fallbacks
for the other imports. All cases completed 1,370 refreshes at
100% FastInterp with audio on and Adaptive Frame Skip off.
Selected guest work and both final LCD captures matched. The
previous private app was restored. This remains a private candidate
and the 1119.153 same-build warmed run remains the shader-cache
and combined smoothness reference.

[Fused joined-export comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/fused-joined-depth/private-build/physical-fused-joined-depth-20261120-172018/COMPARISON.json) ·
[Both LCD captures](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/fused-joined-depth/private-build/physical-fused-joined-depth-20261120-172018/LCD-CHECK.json)

### Exact vertex-upload cache lookup on M4

Private 1119.155 profiled refreshes 721–840 of the Luigi Gate replay.
The original whole-input key hashed 1.934 GB across 134,820 lookups.
Key construction took 0.647 ms per refresh and exact comparisons
took 0.352 ms, including observer overhead. The encompassing draw
upload scope was 1.416 ms and vertex input preparation was 1.353 ms.
The trace recorded 625 admission waits behind draws, totaling
208.871 ms across the window. It recorded zero shader translations
and render pipeline creations. The draw-group CSV had no data
rows because the diagnostic hook cleared the record even when
the render encoder opened successfully. The upload lookup totals
independently matched the 120 refreshes' cache hit and miss totals.

The candidate buckets uploads by nine sampled 64-bit words and
layout metadata. A hit still requires matching format, dimensions,
pitch and every source byte. Cache ownership, eviction limits and
the underlying Metal uploads stay the same. The M1 component
exercised unsampled-byte collisions, distinct layouts and
eviction pressure in both modes. The signed device build corrected
the first compile's header order. The failed build and original
diagnostic reader are preserved.

| Refreshes 721–840, ms per refresh | Original lookup | Sampled lookup | Original again |
| --- | ---: | ---: | ---: |
| Draw upload elapsed on emulation thread | 1.381 | 0.790 | 1.409 |
| PICA command CPU | 6.891 | 6.413 | 7.019 |
| Emulation thread CPU | 15.466 | 15.202 | 15.770 |
| Queue admission elapsed | 1.661 | 1.664 | 1.632 |
| Elapsed | 17.822 | 17.572 | 18.109 |
| 95th percentile elapsed | 21.040 | 21.186 | 21.549 |
| Worst elapsed | 22.109 | 23.121 | 23.000 |
| Entire replay elapsed per refresh | 17.174 | 17.072 | 17.121 |

All three cases ran the same signed executable and learned shader
cache, with the new observer disabled, at 100% guest CPU on
FastInterp with audio on and Adaptive Frame Skip off. All finished
the 1,370-refresh replay with the same measured draw, texture copy,
display transfer and vertex upload cache hit and miss counts.
Both final LCD rectangles matched the retained Metal control
byte for byte. The checked depth path used 2/3/2 original fallbacks
out of 240 imports. The private app was restored. The total
draw upload scope fell 0.590 ms against the first control and
0.619 ms against the second. The 0.250 ms elapsed margin over the
faster control was smaller than the 0.287 ms control drift.
The worst refresh increased despite lower upload CPU time.
The active window remained 0.862 ms behind retained GLES and
1.822 ms above the 15.75 ms target. The sampled lookup remains
available in the private build as an opt-in candidate.

[Vertex lookup profile](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-queue/private-build/physical-vertex-upload-diagnostic-20261120-172932/VERTEX-QUEUE-LEDGER.json) ·
[Matched timing and work counts](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-queue/private-build/physical-vertex-upload-queue-20261120-173209/COMPARISON.json) ·
[Per-refresh tails](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-queue/private-build/physical-vertex-upload-queue-20261120-173209/SPEED-DROPS.json) ·
[Both LCD checks](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-upload-queue/private-build/physical-vertex-upload-queue-20261120-173209/LCD-CHECK.json)

### Draw groups that delayed command admission

Private 1119.156 corrected the cancellation branch in the observer
and reused the exact upload, queue and bindings objects from
1119.155. Its single diagnostic replay ran with sampled keys on.
The observer accounted for all 644 draw-blocked waits in refreshes
721–840, matching the independent count and nanosecond totals
in every refresh. Both final LCDs matched byte for byte. The
previous private app was restored.

Three 32-draw command shapes accounted for 99.88% of the observed
wait time. The 68,751-corner group led with 95.013 ms across
242 waits, followed by the 26,565-corner group with 64.197 ms
and the 82,845-corner group with 40.658 ms. Texture-copy requests
encountered 125.303 of the 200.111 ms of waiting behind draws.
The largest wait occurred at refresh 813. The copy waited
1.983 ms for the 68,751-corner command. That command's Metal
GPU span was 2.683 ms and its measured upload work was 0.053 ms.
This separates the upload CPU gain from the remaining draw
completion bottleneck. Group timings cover the entire command.
The diagnostic does not identify the most expensive individual
draw or split shader, raster and tiler costs.

[Draw-group attribution](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-queue-attribution/private-build/physical-vertex-queue-attribution-diagnostic-20261120-173514/QUEUE-BLOCKERS.json) ·
[Diagnostic LCD check](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-queue-attribution/private-build/physical-vertex-queue-attribution-diagnostic-20261120-173514/LCD-CHECK.json)

### Second vertex entry in the leading 32-draw group

Fourteen complete retained draw-stage samples match the current
leading group by draw count, 68,751 corners, first scissor and
the count of draws using a different pipeline from the first
draw. Within those older samples, the PC 218 source accounts
for 43,911 corners per group and a second packed raw-index
source starting at PC 230 accounts for 24,840, or 36.1%.
The older samples averaged 0.872 ms of vertex and tiling
together and 0.685 ms of fragment work. The source binding
applies to the older process. The current trace confirms the
group shape and its waits.

The PC 230 source has a separate branch that can be expressed
directly when the live uniform b14 is true. The offline shader
keeps all 44 reachable PICA instruction sites, the exact
conditional quaternion helpers, and both actual and reference
vertex invocations. Its fragment source, interface, raw index
lookup and main body stay byte-exact. The offline checker
confirmed the retained statement sequence and inverse.
An initial standalone parser call failed because the retained
GLSL had no preamble. Both versions passed the syntax check
with Cara's preamble and raw-index preparation. This is a
source candidate. Live b14 incidence for PC 230, exact Metal
translation, LCD parity and performance remain open.

[Retained source and draw match](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-audit/OFFLINE-REVIEW.json) ·
[Statement check](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-audit/STATEMENT-CHECK.json) ·
[Prepared GLSL syntax result](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-audit/PREPARED-GLSL-SYNTAX.json)

### PC 230 live incidence and first M4 comparison

Private 1119.157 reused the 1119.156 draw, queue and upload
objects by exact archive hash. The bindings object recognizes
the complete PC 230 raw-index source and selects the specialized
source only when the same draw's b14 uniform is true. The
source cache distinguishes that branch, and the draw census
checks the packed uniform. The first staging attempt stopped
on an assertion that expected one source-cache return where
the retained source had two. Both returns were covered before
the signed build.

The first OFF and ON runs each completed 1,370 refreshes at
100% guest CPU on FastInterp, with audio on and Adaptive Frame
Skip off. In 721–840, OFF saw 5,760 exact PC 230 draws and
11,923,200 corners, all with b14 true. ON used the 11,112-byte
specialization for exactly those draws and corners. Selected
guest work, 67,410 native draw uploads, 2,824 draw groups, copy
and display work and both final LCD rectangles matched.
No shader translations or pipeline creations occurred in the
120-refresh measurement window. Both runs translated 22
shaders across the wider 661–900 trace.

| Refreshes 721–840, ms per refresh | PC 230 original | PC 230 specialization |
| --- | ---: | ---: |
| Elapsed | 18.214 | 17.360 |
| Emulation-thread CPU | 14.920 | 15.241 |
| Queue admission elapsed | 2.591 | 1.453 |
| 95th percentile elapsed | 21.336 | 20.996 |
| Worst elapsed | 21.937 | 21.750 |
| Entire replay mean | 19.104 | 18.831 |

The active run moved 0.854 ms in the heavy window and stayed
1.610 ms above the 15.75 ms target. A host compiler was detected
during both attempts at the closing control. The owned replay
processes were stopped and the original receipts retained.
No valid closing control means the directional result remains
sensitive to time and driver state. PC 230 stays experimental.
A separate idle-device check restored the prior private
1119.109 and verified the installed main app record.

[Opening OFF result](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-live-20261120-174605/off/VALIDATED.json) ·
[Active result](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-live-20261120-174605/on/VALIDATED.json) ·
[Both LCDs and frame tails](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-live-20261120-174605/PASSING-PAIR-LCD-AND-TAILS.json) ·
[Private restoration](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/restore-after-closing-interruption/RESULT.json)

### PC 230 warmed comparison

The three passing cases used the same signed 1119.157 app.
Each policy reused its own archive, translated source, and
recipe files learned in the successful initial pair. Both
OFF controls used the same input bytes. The previous private
app was restored. Earlier warm and closing attempts stopped
after detecting active Cara sessions, host compilation, or
post-exit validator errors. The first complete warmed OFF
replay was validated from its retained files after the metric
order was corrected. ON and the closing OFF then ran once.
This introduces a time break before the ON run.

| Refreshes 721–840, ms per refresh | Original | PC 230 specialization | Original again |
| --- | ---: | ---: | ---: |
| Elapsed | 18.106 | 17.706 | 18.019 |
| Queue admission elapsed | 2.392 | 1.727 | 2.294 |
| Emulation-thread CPU | 15.029 | 15.255 | 15.018 |
| 95th percentile elapsed | 21.385 | 21.008 | 21.284 |
| Worst elapsed | 21.882 | 22.074 | 22.570 |
| Entire replay mean | 17.116 | 17.137 | 17.111 |

All cases completed 1,370 refreshes at 100% FastInterp with
Adaptive Frame Skip disabled and audio enabled. All 5,760
eligible draw bindings selected the specialized shader in ON.
Native draw uploads, submission groups, measured guest work
and both final LCDs matched. Shader translations were zero
in all 240 retained refreshes and pipeline creations were zero
in refreshes 721–840. The active heavy window was 0.313 ms
ahead of the faster control with 0.087 ms between controls.
The full replay was 0.020–0.026 ms slower. This supports a
narrow heavy-window improvement. The run remains 0.996 ms
behind retained GLES in that window and 1.956 ms above the
15.75 ms target. Keep the substitution private while preparing
the production update.

[Warmed comparison](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-warm-20261120-175720/COMPARISON.json) ·
[Exact cache inputs](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-warm-20261120-175720/CACHE-INPUT.json) ·
[Both terminal screens](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-warm-20261120-175720/LCD-CHECK.json) ·
[Per-refresh timings](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-warm-20261120-175720/SPEED-DROPS.json)

Queue admission was 1.727 ms of elapsed time in the active
window. Even subtracting it in full as a budget exercise leaves
15.979 ms. The emulation thread used 15.255 ms of CPU.
Copy publication remains 1.650 ms across 1,200 calls and
includes copy-site admission. The display transfer scope is
1.482 ms across 1,440 calls. Compare the CPU cost of building
the publication, marking ownership and invalidating resources
before changing those routes. The existing scopes overlap.
Earlier stripe invalidation and copy-source reuse comparisons
do not justify repeating those variants.

[Retained gap and transfer scope arithmetic](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-metal-build-recovery/vertex-pc230-live/private-build/physical-vertex-pc230-warm-20261120-175720/REMAINING-BUDGET.json)

### M1 Xenoblade New Game opening, JIT on both renderers

Two fresh private profiles used the same Xenoblade revision and
the same A presses, around guest refreshes 660 and 1120. Both
renderers reached the loading emblem and the opening scene.
The Metal runner confirmed four Dynarmic CPU cores. The OpenGL
runner used its normal render worker, CPU JIT, shader JIT off,
SDL sound and a clean final GL error check. The executable
receipts identify the retained Mac OpenGL and clip-corrected
Metal builds.

| Guest refreshes | OpenGL elapsed, ms per refresh | Metal elapsed, ms per refresh | Metal pipeline-ready log events |
| --- | ---: | ---: | ---: |
| 1200–1400 | 16.79 | 16.89 | 0 |
| 1400–1600 | 17.00 | 50.42 | 43 |
| 1600–1800 | 16.69 | 17.52 | 4 |
| 1800–2000 | 17.59 | 107.63 | 82 |
| 2000–2200 | 17.65 | 52.03 | 18 |
| 1200–2200 | 17.14 | 48.90 | 147 |

Capture arrivals bracket paced host elapsed time. The frontends
use different output resolutions and capture paths, and the
probe records no GPU timestamps. The two runs reached matching
visible opening phases, with a color mismatch. Exchanging
red and blue in the Metal capture reduces top-screen mean
absolute RGB error from 5.661 to 0.087 at refresh 2200 and
from 11.669 to 0.329 at 2400. These are capture differences,
and the earliest source of channel reversal needs isolation.
Pipeline-ready messages can repeat for an existing source ID.
Their incidence points to the loading intervals without
establishing a timing partition or a recoverable 31.75 ms.

[Replay receipt](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-xenoblade-m1-metal/opening-comparison-20261120-185552/RESULT.json) ·
[Opening captures](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-xenoblade-m1-metal/opening-comparison-20261120-185552/OPENING-LCD-COMPARISON.png) ·
[Channel difference](/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-xenoblade-m1-metal/opening-comparison-20261120-185552/LCD-DIFFERENCE.json)
### Apple Metal startup transfer and Mac title follow-up

The M4 private 1119.160 LEGO Batman 3 test passed the original
frame-2 tiled RGBA8 to scaled linear RGB8 transfer. It stopped
at frame 5 on a separate un-cropped horizontal half-scale
RGBA8 transfer, flags `0x01000000`. The same private build's
GLES control completed 300 refreshes. The M1 Metal byte oracle
for the first kernel matched 576,489 output bytes and 85 guard
bytes across five cases. The main iPad app stays on 1119.159
while the second request is checked.

The first LEGO fix is staged against the Mac native Metal
source with the same kernel and transfer planner as the iPad
relink. The common CMake configuration selects the appropriate
Apple SDK and places the same named Metal library in each
app's bundle. This wiring has passed a patch applicability
check against the frozen Mac source. It still needs a full
shared-source build.

The private Mac Metal frontend now refreshes its window title
from the core game FPS and emulation speed counters every
two seconds while game frames advance. Its JIT Luigi smoke
completed 420 refreshes and captured the frame. A window-server
title readback was outside this smoke's scope.

### Carrying the tuned Apple graphics paths forward

The matched Xenoblade JIT run held the Metal binary constant
and changed only `CARA_METAL_OVERLAP_TRANSFERS`. The iPad Metal
shell already enables this setting. On the M1 it moved 5,905
sampled mip-chain builds to the same tracked GPU queue. The
1.676 seconds of synchronous waits went away and the queued
arm incurred 0.251 seconds of queue-admission waits. Both
Metal arms recorded and published 80,531 required draws,
performed 2,934 native transfers and submitted 1,000
presentations within the measured opening. Both LCDs
matched byte-for-byte at the captured refreshes.

The opening improved from 22.975 to 21.573 ms per refresh.
The slowest 200-refresh band improved from 36.428 to 31.190
ms per refresh. The retained OpenGL run took 17.145 ms per
refresh, and the Metal-to-OpenGL color mismatch is still
present. The earlier 48.898 ms Metal opening and this
instrumented pair used unknown driver-cache states.

Keep the regular OpenGL command queue, uniform/state reuse,
vertex upload and index reuse, and checked surface remaps
as the control. The Metal counterparts already present in
the renderer include tracked texture residency, ordered draw
grouping, draw input and upload-page reuse, exact depth fills,
and queued color exports. The iPad shell opts in to these
settings. Mac eligibility and whole-scene output need their
own validation for each candidate. In the overlapped Metal
tail the binding scope takes 20.02 ms per refresh, including
6.64 ms for pipeline and material catalog selection, 5.57 ms
for attachments and LUTs, and 5.34 ms for sampled texture
binding. These are child scopes of the same binding work.
Compare pipeline selection reuse next with transfer overlap
held fixed and with attachment, sampler, pixel and required
work parity.

#### Retained tuning and its Metal counterparts

| Earlier GL/GLES result | Carry it forward in Metal | Status |
| --- | --- | --- |
| GPU surface reinterpretation cut one M4 Luigi replay from 27.096 to 14.531 ms per refresh with exact draw/vertex counts and terminal pixels. | Keep the latest guest bytes on the GPU and resolve each alias to its current source and required region. Preserve dirty intervals, transfer order, and CPU reads. | M4 Metal already has GPU-resident byte owners. The matching Gate trace found 538 copy or display admissions waiting behind draw commands. Check the producer and destination dependencies before treating those waits as avoidable. |
| Reusing unchanged uniform blocks cut a matched M4 Front Yard window from 27.951 to 26.813 ms per refresh. | Reuse exact material and input state while keeping pipeline, attachment, depth and sampler identity. Reuse uploads only through their valid completion lifetime. | Metal retained draw uploads achieved 915,047 reuse hits in the warmed Luigi opening. Its separate uniform comparison avoided copies without improving the replay. Pipeline/material selection is a different host scope and the next isolated Xenoblade candidate. |
| Private M1 OpenGL upload staging cut Front Yard from 35.89 to 29.21 ms per refresh with nearly unchanged process CPU time. | Keep reusable Metal upload ranges behind command completion, and track upload wait separately from vertex work and downstream queue pressure. | The iPad preset uses eight tracked pages. The M1 test baseline used the original three. Benchmark this independently from selection reuse if upload waits remain material. |
| Shader-stage reuse lowered compile counts. GLES learning and Metal source/pipeline caches address separate first-use work. | Retain exact translated Metal sources, stage functions and pipeline descriptors, and prewarm known scene entries using the shared cache API. | The current M1 runner lacks the iPad learning lifecycle. The warm comparison cannot attribute the older first-run hitch to compilation or establish a cache benefit. |
| GLES allows ordered batches and avoids repeated state calls. | Group compatible Metal draws while maintaining every draw and all render-pass and transfer dependencies. | Broad pass sharing changed pixels. The matched 1119.131 raster-setter experiment saved 0.019 ms in encoding and slowed the heavy window. Keep those variants disabled. |

The FastInterp + Metal check then completed 2,400 Xenoblade
refreshes with transfer overlap enabled at the same guest
clock. It averaged 24.182 ms per refresh over the opening,
with a 38.336 ms worst sampled band. It reached the story
with a clean exit, but JIT and FastInterp produced different
draw counts and different LCD bytes on the same numbered
refreshes. Keep both results separate until a matched
FastInterp replay verifies the same guest scene and output.

A second private LEGO build admitted the frame-5 ScaleX
RGBA8 request through the existing Metal conversion pipeline.
The next request at the same refresh instead rejected
linear RGBA8 to tiled RGB8, flags `0x00001002`. The isolated
app closed and was removed. No terminal Metal LCD capture
was available. Both verified transfer changes are staged
in the common Mac/iPad Metal source overlay.

A separate byte read of the Xenoblade captures reproduced
the color mismatch. It decoded Metal rows using the recorded
BGRA stride and OpenGL from the raw RGBA capture. At refresh
2200 the top-panel mean RGB error was 5.674 values out of 255,
falling to 0.085 after swapping red and blue. Both frontends'
capture byte layouts were accounted for. The next diagnostic
needs the guest LCD source bytes and their owning producer to
locate the reversal before changing either backend.

On the M1, the existing iPad pipeline-selection memo hit
80,260 times and reused 80,375 material lookups in the
Xenoblade opening. Transfer overlap was enabled in all three
runs. Both LCDs and required draw/transfer work matched.
The catalog scope fell from 3.016 s to 0.737 s, then returned
to 3.112 s on the closing control. Whole-window time was
21.358, 20.967, then 22.167 ms per refresh. The 0.391 ms
advantage over the faster control was smaller than the
0.809 ms control drift. Upload-page wait grew from 2.083 s
to 3.790 s, then fell to 2.493 s. Keep the Mac setting
unpromoted and measure the existing completion-tracked
upload arena separately.

The existing upload arena was then tested with three and
eight 2 MiB pages on M1 Xenoblade. The three-run bracket
held overlap on and selection memo off. It matched both
LCDs at twelve checkpoints, 80,531 draws, 5,905 queued
mip builds and 1,000 presentations. Opening time was
22.350, 20.481, then 21.131 ms per refresh. The closest
advantage, 0.650 ms, was below the 1.218 ms control drift.
Upload-page admission waits were 2.331 s, zero, and
1.986 s. Independent submission waits rose during the
ON run. The optional wider arena adds up to 10 MiB of
lazy allocations and stays unpromoted on Mac.

The instrumented late Xenoblade window exposes one draw
per encoder and command group. Of 30,694 groups in the
selection-enabled diagnostic, 30,594 published under the
generic caller category. The next useful comparison is
publication before exact non-aliasing reads, for which the
iPad already has an ordered setup-reuse path. Just sharing
render encoders after those boundaries cannot merge the
already published groups.

Installed main iPad Cara 1119.163 includes the three LEGO
transfer routes. Its isolated native Metal test reached the
save prompt after 300 refreshes at 100% guest CPU on
FastInterp, with no EAGL context. Guest work matched the
private test exactly. The two LCDs matched every native
pixel after normalizing portrait and landscape captures.
The update preserved all 15 ROM entries and the save-state
inventory. This is startup coverage.
