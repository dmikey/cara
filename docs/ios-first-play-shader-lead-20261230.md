# iOS GLES first-play shader lead time

This is a source and retained-log analysis of the M4 Luigi cold replay. No new
device run or renderer behavior change was made. The replay used GLES,
FastInterp, a fixed 100% guest CPU clock, 1× resolution, and frame skip off.
The Cara shader archive was cold; Apple's private driver cache was not reset.
Raw logs and game data stay on the Fast drive. The reproducible aggregate
analyzer is [`tools/analyze_ios_first_draw_lead.py`](../tools/analyze_ios_first_draw_lead.py).

## How much lead exists after the exact pair is linked?

The existing shader census logs a timestamp when `glLinkProgram` returns and
the elapsed time of the first `glDraw*`. For a program appearing in both events,
the estimated draw start is `first_draw_log_timestamp - first_draw_us`; subtract
the link-completion timestamp to get the interval available to a new worker.
The logs have microsecond resolution and logging overhead, so small differences
should not be treated as precise GPU timing. All 47 linked programs with first
draws in this replay produced a nonnegative interval.

| Retained M4 cold Luigi trace | Time |
| --- | ---: |
| Link completion to first draw start, min / median / p90 / max | 112 / 133 / 181 / 256 µs |
| Last attached stage compile completion to first draw start, median | 1.87 ms |
| Last attached stage compile start to first draw start, median | 5.28 ms |
| First draw call span, median / max | 30.45 / 83.90 ms |

The same cold burst compiled 25 distinct vertex stages and 44 distinct
fragment stages, and linked 54 programs in total. The number of fragment
variants is a stronger candidate for a separate, exact-output shader-family
reduction than another vertex-only ROM scan.

The stage-start interval includes that stage's synchronous compile and the
program link. It is **not** proof that a complete pair and matching render state
were known throughout the interval. In particular, a worker started only when
`ApplyIOSPipeline` has the exact pair would have about 0.13 ms after the normal
link before the real draw. It cannot plausibly finish the measured 30–84 ms
first-draw work in that window. Waiting for it would just relocate
the stall; racing it with the real draw risks duplicate compiler work.

For context, the retained **warm but scene-divergent** log has 47 prelinked
programs with a median 5.25 seconds from link completion to first draw and a
0.117 ms median first-draw call. This confirms the analyzer can see long lead
when the archive supplies exact pairs. Because the guest scene changed between
these captures, it is not a matched cold-versus-warm performance result.

Run the analyzer with `CARA_GL_SHADER_CENSUS=1` on a captured `emulator.log`:

```sh
python3 tools/analyze_ios_first_draw_lead.py /path/to/emulator.log
```

## Why an uploaded vertex program is not an exact pipeline hint

Cara's `ProcessCommandList` in
[`command_processor.cpp`](../emulator/src/video_core/command_processor.cpp)
executes register writes in order. Shader port writes update the PICA vertex
program and swizzle arrays, but not the final fragment shader or host vertex
input route. The latter depend on live texture, lighting, fog, TEV, alpha,
geometry and draw input state. In
[`gl_shader_manager.cpp`](../emulator/src/video_core/renderer_opengl/gl_shader_manager.cpp),
`UseProgrammableVertexShader` keys the source using the PICA program plus
input mode/mask, geometry output and quaternion policy; `UseFragmentShader`
builds the fragment source from live PICA registers. `ApplyIOSPipeline` sees
the exact pair and links it during the draw path. The preexisting
[`pica_shader_hints.h`](../emulator/src/video_core/pica_shader_hints.h)
catalog is a **vertex scheduling hint**, not a fragment or draw-state key.

Looking ahead through the current guest command-list pointer is not a safe
shortcut: commands can change the cursor and register writes can have visible
side effects, while guest memory may change. The current ordered scalar path
and its shader-word batching explicitly avoid cursor read-ahead. A future
read-only experiment could record, on the emulation thread, the timestamp of
the final vertex upload and final fragment-affecting register write before each
first draw, plus command-list identity and any redirection. It would establish
whether a stable, immutable command snapshot ever gives useful lead time.
It must not compile a guessed source or skip the real draw.

## Disposition

The learned prior-run first-draw primer is valuable for the second launch; its
sidecar supplies exact source and observed attachment/blend/depth state. For
the first launch, the measured immediate link-to-draw interval rules out a
simple `ApplyIOSPipeline` async handoff as the whole fix. The next credible
routes are a proved earlier exact-state observation point, or a separately
validated shader-family reduction that reduces the number of first-use driver
variants. Cara's experimental runtime TEV route covers only eligible unlit
draws; it is not a general lit/fog solution.

An AWS Bedrock Runtime Nova 2 Lite review of **public source design only**
suggested generic dynamic caches and a default-shader fallback. Cara already
has exact keyed caches, and a default shader would change guest pixels. Those
suggestions were rejected. No ROM, save, trace or private capture was sent to
the model.
