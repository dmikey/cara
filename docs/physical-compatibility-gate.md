# Physical gameplay replay checks

Cara's compatibility notes should come from an actual device replay, not a boot
screen or an emulator screenshot alone. `tools/verify_game_replay.py` checks the
machine evidence and keeps a person's visual review tied to the exact LCD bytes.
It reads local results; it never reads or uploads a game file.

## Collect one scene

Use a private QA install on a physical device. Put every run in a **new empty
directory** outside the repository. Save the exact launch environment as
`plan.json`, including the input script or checkpoint identity. The minimum
fixed-clock plan is:

```json
{
  "CARA_CPU_BACKEND": "fastinterp",
  "CARA_PROFILE_GUEST_CPU_PERCENT": "100",
  "CARA_ADAPTIVE_GUEST_CPU": "0",
  "CARA_PROFILE_NO_ADAPTIVE_PRESENTATION": "1",
  "CARA_BENCHMARK_CAPTURE": "1",
  "CARA_BENCHMARK_FRAMES": "600"
}
```

Retain `benchmark-status.json`, `frame-timing.json`, `benchmark-frame.json`,
`benchmark-frame.rgba`, `emulator.log`, and the **device console** from the same
run as `console.log`. On iOS, launch with CoreDevice's `--console` option; the
Metal-backed GLES driver reports some GPU address faults there rather than in
Cara's own log. Retain normal launch output even when there is no fault.

The capture is one 400×480 RGBA8 image, bottom LCD first in bottom-left row
order and top LCD second. It is **one selected refresh**, not every refresh.
For a long scene, retain a title, mid-scene and final capture as separate
replay checks. Run cold and warm shader-cache replays separately. Check both
panels in actual gameplay and record which inputs reached the scene.

Create `expect.json` before inspecting the run. It contains the title ID, scene,
device family, cache state (`cold` or `warm`), requested frame count, backend,
guest CPU clock, the expected build fingerprint from the signed build, and the
SHA-256 of the exact `plan.json` bytes. For example:

```json
{
  "title_id": "000400000018F100",
  "scene": "battle-first-turn",
  "hardware": "ipad-m4",
  "cache": "warm",
  "frames": 600,
  "cpu_backend": "fastinterp",
  "gpu_backend": "native_gles3",
  "guest_cpu_percent": 100,
  "engine_build_fingerprint": "<64 lowercase hex digits from the build>",
  "plan_sha256": "<64 lowercase hex digits of plan.json>"
}
```

Generate an **unapproved** review template, view the LCD capture, then fill in
the reviewer, gameplay note, and each screen's `state`. Use `visible` for a
screen with content. Use `intentional_blank` only when a blank panel is actually
expected at that moment, with a written reason. Review renderer warnings too.
The template contains hashes of the full capture and of both panels, so it
cannot be carried over to another frame.

```sh
python3 tools/verify_game_replay.py /path/to/fresh-run \
  --expect /path/to/expect.json --prepare-review /path/to/review.json
python3 tools/verify_game_replay.py /path/to/fresh-run \
  --expect /path/to/expect.json --review /path/to/review.json \
  --output /path/to/verified-replay.json
```

The result fails for a driver fault, incomplete or coalesced replay, wrong game
or build, changed guest clock, missing timing window, GL capture error,
truncated panel, unreviewed blank screen, or unreviewed renderer warning.
Brightness and pixel variance are **signals for review**, not proof that a dark
scene is broken. A person's gameplay note is required; a successful boot alone
cannot establish compatibility.

To compare a new build with a previously verified replay of the same scene,
device, cache state and launch plan, pass `--baseline previous.json`. The gate
rejects a rise above 10% in the slowest timing window's p99 or worst refresh.
Set `--max-regression-percent` only when a different tolerance is justified
for the test. It refuses mismatched plans rather than comparing different work.
For a deterministic scene whose pixels should be unchanged, add
`--require-pixel-parity` to reject any change in either LCD. Leave that option
off for scenes with legitimate nondeterministic imagery; still review both
screens visually.

Keep raw captures, game files, save states, console logs and device identifiers
on the private test drive. Commit only the verifier, tests, and reviewed scalar
findings. GitHub runners do not contain the user's game library or a physical
device, so CI runs the verifier's unit tests; a release must separately attach
fresh physical replay receipts. Automatic device collection and screenshot
review remain release-process work.

## Run the release scene list

Keep a private suite manifest on the test drive. Name the gameplay scenes that
must complete for this release, then point each one at its own fresh replay,
expectation, and approved visual review. A missing or failed scene makes the
whole suite fail. The optional baseline field compares a scene to a previous
verified run with the same device, settings, inputs, and cache state.

```json
{
  "required_scenes": ["dq8-first-battle", "luigi-gadd-lab"],
  "runs": [
    {
      "scene": "dq8-first-battle",
      "folder": "/Volumes/Fast/private-qa/dq8/run-1",
      "expect": "/Volumes/Fast/private-qa/dq8/expect.json",
      "review": "/Volumes/Fast/private-qa/dq8/review.json"
    }
  ]
}
```

```sh
python3 tools/verify_compatibility_suite.py /Volumes/Fast/private-qa/release-scenes.json \
  --output /Volumes/Fast/private-qa/release-results.json
```

The output contains scalar timing and pass/fail details, not screenshots or
game data. It is a release check over scenes that have actually been played;
it does not turn a short replay into a claim about the whole game.

## M4 replay example, December 30

The DQ8 first-battle framebuffer-cache fix was replayed on a physical M4 iPad
with FastInterp at 100% guest CPU and frame skip off. The clean default run
completed 720 refreshes with result code 0 and averaged 59.6636 presented FPS.
At refresh 220, the raw top LCD showed the slime battle and the lower LCD showed
the party HP and order panel. The stacked 400×480 RGBA8 capture matched the
retained diagnostic reference byte for byte (SHA-256
`9cb14210aab03d6246b097e02ff56356e1dc04976f232cd0354b756ad94fdf49`).
The earlier no-wait diagnostic completed 720 refreshes at 59.0596 FPS, but its
worst 60-refresh-window interval reached 152.54 ms. This is crash and pixel
evidence, not a claim that frame tails are solved.

A separate Mario Kart 7 menu replay completed 600 refreshes with result code 0
and averaged 57.4035 FPS. Both LCDs were visually checked at refresh 500. It
did not reach a race and must not be recorded as racing compatibility.

These were engineering replays; the retained DQ8 launch plan was reconstructed
after the run, and no predeclared human visual-review receipt exists. The
release scene suite therefore remains unapproved for these runs. Keep their
private captures and logs off GitHub; repeat with a predeclared plan and
reviewer before calling the release gate passed.
