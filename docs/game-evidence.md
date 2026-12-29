# Game reports

Mac, iPhone and iPad use the same offline GameEvidence.json. Look under Compatibility in a game's details. If Cara does not know the regional program ID yet, use Check File. Existing reviewed issue notes are preserved. A recommendation for one hardware model is not a default for another.

The initial import has 137 M1 application profiles from the OpenGL sweep and four matched iPad startup runs for Dark Moon USA. The iPad report shows the most recent qualifying run. The archive retains all four. Reports contain scalar measurements, no game files, filenames, save data, screenshots or device serials.

## Reproduce the import

Use a private staging database for new runs. Review results before packaging. The first command accepts a sweep with performance.csv and runs/{profile,archive-profile}/NNN. It uses the CSV to locate counter windows and reads the program ID from the loader, never from a filename. System programs, incomplete windows and failed final GL checks are excluded. The sweep used two jobs and captures, so it is useful for triage only.

```sh
python3 tools/game_evidence.py "$SWEEP" --hardware M1 --scene startup --database "$WORK/review.json"
python3 tools/import_warmup_evidence.py "$M4/normalB960" "$M4/predictFiltered960" "$M4/normalC960" "$M4/predictFilteredB960"
python3 tests/game_evidence_test.py
```

The paired importer writes to the tracked catalog and runs qualify_apple_warmup first. It checks the workload, mode, driver path, timing limits and matching guest ledgers and panel hashes at 600 and 960. The existing game_tuning.h allowlist controls scheduling. Reports cannot enable arbitrary settings. Both qualifying pairs used an existing warm archive. Neither establishes a cold startup benefit.

## Collect a new Mac window

Use a new, empty private user directory for each independent run. Preserve a copy of the same starting save, inputs and shader archive when testing warm controls. Record driver cache state separately. Use the same test load for timing comparisons.

```sh
CARA_USER_DIR="$RUN/" CARA_NATIVE_DIAGNOSTICS=1 CARA_NATIVE_SCRIPT_ONLY_INPUT=1 \
CARA_NATIVE_BENCHMARK=1 CARA_NATIVE_BENCHMARK_WARMUP=1 CARA_NATIVE_BENCHMARK_FRAMES=600 \
CARA_NATIVE_PRESS_A_FRAMES=245,348,451,554 CARA_NATIVE_PRESS_START_FRAMES=330 \
CARA_NATIVE_CAPTURE_FRAMES=150,360,599 CARA_NATIVE_END_GL_ERROR_CHECK=1 CARA_CPU_BACKEND=jit \
CARA_NATIVE_PROFILE_SNAPSHOT=1 CARA_NATIVE_PROFILE_GPU_COMPLETE=1 CARA_PHASE_CPU_TIMING=1 \
CARA_PICA_COMMAND_PROFILE=1 CARA_NATIVE_REFRESH_MARKS=1 "$CORE" "$GAME"
python3 tools/game_evidence.py "$RUN" --hardware M1 --scene startup --database "$WORK/review.json"
```

Refresh marks are opt-in. The wall interval includes the final GPU drain and any captures during the window. Intermediate timestamps are buffered until the window ends. Percentiles use nearest rank. Add worst_offset to first for the refresh number. Peak RSS is the macOS process lifetime high-water mark. Process CPU includes all threads. Submission and waits overlap other categories. GPU wait is not device execution time.

A development check during a concurrent build recorded 599 intervals, p50 16.67 ms, p99 76.29 ms, worst 532.43 ms at refresh 516 and peak RSS 843.5 MiB. The top LCD showed the smoky title and the bottom a uniform field at 599. No reference comparison or gameplay rating was made. This run stays out of the published catalog.

## Add independent checks

For a single run, pass --evidence path.json. The file must match title (16 uppercase hex digits), revision, scene, hardware, first and intervals. Optional fields include boot, gameplay, top and bottom (pass or fail based on independent checks), cache (cold or warm), shader_ms (total measured shader work), gpu_ms (GPU time per refresh), peak_mib, and refresh_ms (one duration for every interval). Missing metrics stay unknown. Never infer correctness from screenshot brightness. Keep unsupported launch failures separate from successful timing windows.

For release comparisons use the same 64-character lowercase SHA-256 control digest for the same game revision, initial state, inputs, guest ledger, settings, capture schedule, OS, driver and procedure. Exclude the emulator revision and measured outputs from that digest. Only matched windows with known, identical cache conditions qualify. A new panel or compatibility failure, or more than 10% higher mean or p99, is a review flag. Repeat before declaring a regression. No automated tuning is applied from this flag.
