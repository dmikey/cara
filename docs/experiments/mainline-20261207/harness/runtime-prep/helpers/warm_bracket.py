#!/usr/bin/env python3
"""Bounded fixed-32 OFF/ON/OFF replay on the already validated private M1 product."""
import argparse
import csv
import math
import os
from pathlib import Path
import re
import signal
import statistics
import subprocess
import sys

sys.dont_write_bytecode = True
import replay as base

SOURCE_REVISION = "66f668ed5a97905578408b2bb5b7d7eb2ae18235"
BINARY_SHA = "5d73c3080bc12d9d52b3d1f37e2c3bd4a4ac312f641856833714ab7a241a296a"
SEQUENCE = (("off-1", False), ("on", True), ("off-2", False))
METRICS = ("mean", "p50", "p99", "max", "worst_rolling_120")
HERE = Path(__file__).resolve().parent
CAPTURES = (800, 1600, 2400, 3000)
INSTRUMENTATION = dict(CARA_COMPAT_CAPTURE_INTERVAL="800", CARA_METAL_FRAME_COST="0",
                       CARA_METAL_EARLY_PROFILE="0", CARA_METAL_OWNER_CPU_PROFILE="0")


def snapshot():
    state = {"load_averages_1_5_15min": os.getloadavg()}
    try:
        result = subprocess.run(["/usr/bin/pmset", "-g", "therm"], capture_output=True, text=True, timeout=5)
        state.update(thermal_exit=result.returncode, thermal_summary=result.stdout[:2000],
                     thermal_stderr=result.stderr[:1000])
    except (OSError, subprocess.TimeoutExpired) as exc:
        state["thermal_unavailable"] = repr(exc)
    return state


def summarize(guest, log, enabled, receipt, previous):
    expected = ("CPU_BACKEND jit jit_cores=4",
                "GUEST_TIMING clock=100 p3d=0 ppf=0 soft_knee=0 bounded_pacing=0 speed_limit=1 max_speed=100",
                "Opened SDL audio device", "TITLE 4000000055f00",
                f"RESULT frames={base.FRAMES} presented={base.FRAMES} captured=1")
    if not all(marker in log for marker in expected) or base.MARKER.search(log):
        raise RuntimeError("Quiet replay setting or completed work witness did not match")
    observed_input = [(int(frame), action) for frame, action in re.findall(
        r"^INPUT frame=(\d+) (down|up) A(?: 0 0)?$", log, re.MULTILINE)]
    expected_input = [(frame, action) for press in base.PRESSES
                      for frame, action in ((press, "down"), (press + 6, "up"))]
    if observed_input != expected_input:
        raise RuntimeError("Scripted input missing or reordered")
    observed_capture = tuple(map(int, re.findall(r"^CAPTURE frame=(\d+)$", log, re.MULTILINE)))
    if observed_capture != CAPTURES[:-1]:
        raise RuntimeError("Capture schedule did not match the quiet bracket")
    receipt["panels"] = {str(frame): base.panels(base.checkpoint(guest, frame)) for frame in CAPTURES}
    if any(pixels != previous["panels"][frame] for frame, pixels in receipt["panels"].items()):
        raise RuntimeError("Quiet bracket LCDs differ from the retained timed baseline")
    receipt["guest_sdmc"] = {str(path.relative_to(guest)): base.sha(path)
                             for path in sorted((guest / "sdmc").rglob("*")) if path.is_file()}
    if receipt["guest_sdmc"] != previous["guest_sdmc"]:
        raise RuntimeError("Quiet bracket guest SD files differ from the retained baseline")
    receipt["retile_requested"] = enabled
    receipt["retile_activation_this_case"] = "not observed with frame-cost counters disabled"


def late_metrics(guest):
    with (guest / "refresh-timing.csv").open(newline="") as stream:
        rows = [(int(row["refresh"]), int(row["elapsed_ns"]))
                for row in csv.DictReader(stream)]
    if [f for f, _ in rows] != list(range(1, base.FRAMES + 1)) or any(ns <= 0 for _, ns in rows):
        raise RuntimeError("Incomplete refresh timing")
    raw = {f: ns / 1e6 for f, ns in rows}
    start, stop = base.WINDOW
    selected = sorted(raw[f] for f in range(start + 1, stop + 1) if f not in CAPTURES)
    rolling = [(statistics.mean(raw[i] for i in range(end - 119, end + 1)), end)
               for end in range(start + 120, stop + 1)
               if not any(end - 119 <= i <= end for i in CAPTURES)]
    windows = {}
    for left in range(start + 1, stop + 1, 50):
        sample = [raw[i] for i in range(left, left + 50) if i not in CAPTURES]
        windows[str(left)] = statistics.mean(sample)
    worst_rolling, worst_rolling_end = max(rolling)
    return dict(mean=statistics.mean(selected), p50=statistics.median(selected),
                p99=selected[math.ceil(.99 * len(selected)) - 1], max=selected[-1],
                worst_frame=max(i for i in range(start + 1, stop + 1)
                                if raw[i] == selected[-1] and i not in CAPTURES),
                worst_rolling_120=worst_rolling, worst_rolling_120_end=worst_rolling_end,
                fifty_refresh_bin_means=windows, samples=len(selected))


def assess(cases):
    first, on, last = (cases[n]["late_metrics_ms"] for n, _ in SEQUENCE)
    metrics = {}
    for key in METRICS:
        a, b, c = (r[key] for r in (first, on, last))
        drift = abs(a - c)
        gap_above = b - max(a, c)
        gap_below = min(a, c) - b
        metrics[key] = dict(off_1=a, on=b, off_2=c, off_drift=drift,
                            margin_slower=gap_above, margin_faster=gap_below)
    mean, p99 = (metrics[n] for n in ("mean", "p99"))
    # Both primary late metrics must lie beyond both controls plus full absolute
    # OFF drift to label a repeatable regression or improvement in this bracket.
    if all(x["margin_slower"] > x["off_drift"] for x in (mean, p99)):
        decision = "observed-late-regression-beyond-off-drift"
    elif all(x["margin_faster"] > x["off_drift"] for x in (mean, p99)):
        decision = "observed-late-improvement-beyond-off-drift-private-result"
    else:
        decision = "not-separated-from-off-drift-on-both-metrics"
    return dict(timing_decision=decision, metrics=metrics, unchanged_default="off",
                robust_to_statistical_order_effects=False)


def interrupted(sig, _frame):
    raise RuntimeError(f"Bracket interrupted by signal {sig}; stop after owned cleanup")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    base.quiet()
    build, source, output = (p.resolve() for p in (args.build, args.source, args.output))
    binary, audit = base.bind_product(build, source)
    if (audit["source_revision"], audit["binary_sha256"]) != (SOURCE_REVISION, BINARY_SHA):
        raise RuntimeError("Bracket needs the exact fixed-32 product")
    base_result = HERE / "fixed-32/RESULT.json"
    previous = base.read_json(base_result)
    if (previous["passed"], previous["revision"], previous["audit"]["binary_sha256"]) != (
            True, SOURCE_REVISION, BINARY_SHA):
        raise RuntimeError("Fixed-32 comparison receipt is not bound to the expected product")
    old = previous["cases"]["off"]
    if previous["cases"]["on"]["retile_late_confirmed_lower_bound"] < 1:
        raise RuntimeError("Retained diagnostic pair needs an actual late retile activation witness")
    rom_before = base.rom_identity()
    output.mkdir()
    signal.signal(signal.SIGTERM, interrupted)
    signal.signal(signal.SIGHUP, interrupted)
    report = dict(passed=False, audit=audit, sequence=SEQUENCE, cases={}, fixed_window=32,
                  cartridge_stat=list(rom_before),
                  script_sha256={p.name: base.sha(p) for p in (Path(__file__), HERE / "replay.py")},
                  fixed32_receipt_sha256=base.sha(base_result), max_native_seconds_per_case=base.TIMEOUT,
                  scope="Low-overhead instrumented warm-workload bracket. Driver caches preserved; "
                        "driver warmth unknown. Internal profiling disabled, refresh timing enabled, "
                        "captures outside the selected interval. ON activation and exact reported "
                        "renderer metrics come from the previous diagnostic pair, not this bracket. "
                        "Matched reported presentations, scripted input, selected LCD and guest SD files. "
                        "No owner-thread CPU timer; process CPU is lifetime CPU.")
    try:
        for name, enabled in SEQUENCE:
            base.quiet()
            checked_binary, _ = base.bind_product(build, source)
            if checked_binary != binary or base.rom_identity() != rom_before:
                raise RuntimeError("Product path or cartridge changed")
            receipt = report["cases"][name] = {"host_before": snapshot()}
            guest, log = base.execute(output / name, binary, audit, enabled, receipt, 32,
                                      instrumentation=INSTRUMENTATION)
            try:
                if ("submission window=32 adaptive=false" not in log
                        or "Native Metal adaptive slots=" in log):
                    raise RuntimeError("Requested fixed queue capacity not active")
                summarize(guest, log, enabled, receipt, old)
                if base.rom_identity() != rom_before:
                    raise RuntimeError("Cartridge changed during replay")
                receipt["late_metrics_ms"] = late_metrics(guest)
                receipt["host_after"] = snapshot()
                receipt["passed"] = True
            except BaseException as exc:
                receipt.update(passed=False, error=repr(exc))
                raise
            finally:
                base.write_json(output / name / "CASE.json", receipt)
            print(f"{name} PASS: {receipt['late_metrics_ms']['mean']:.3f} ms/ref", flush=True)
        base.bind_product(build, source)
        report.update(assess(report["cases"]), passed=True)
    except BaseException as exc:
        report["error"] = repr(exc)
        raise
    finally:
        base.write_json(output / "RESULT.json", report)
        print(output, flush=True)


if __name__ == "__main__":
    main()
