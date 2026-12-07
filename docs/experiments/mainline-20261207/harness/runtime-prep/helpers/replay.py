#!/usr/bin/env python3
"""One instrumented Luigi OFF/ON mechanism test on a private M1 JIT Metal build."""
import argparse
import csv
import fcntl
import hashlib
import json
import math
import os
from pathlib import Path
import re
import signal
import statistics
import subprocess
import time

APPS = ("Cara.app", "Cara FastInterp.app", "Cara Shader Cache Test.app")
FOREIGN = re.compile(
    r"(?:clang(?:\+\+|-\d+)?|cc1plus|xcodebuild|ninja|cmake|metal(?:fe|lib)?|"
    r"cara(?:-metal-rom|-ios)?|citra(?:-qt)?|azahar(?:-qt)?)", re.IGNORECASE)
ROM = Path("/Volumes/Files/Files/ROMs/3ds/Luigi's Mansion - Dark Moon (USA) (En,Fr,Es).3ds")
FRAMES = 3000
CHECKPOINTS = tuple(range(200, FRAMES + 1, 200))
PRESSES = tuple(range(60, 2851, 150))
WINDOW = (2400, 2800)
TIMEOUT = 180
FLAG = "CARA_METAL_FUSED_RETILE_RESTORE"
MARKER = re.compile(r"CARA_REGULAR_STAGING runs=(\d+) rows=(\d+) bytes=(\d+)")
ANSI = re.compile(r"\x1b\[[0-9;]*m")
WORK = ("published_draws", "draw_group_submits", "native_transfer", "native_present",
        "vertex_fallback_draws", "texture_copy_commands", "texture_copy_payload_bytes",
        "display_transfer_host", "retile_host", "raw_index_draws", "raw_index_vertices")
COMPILES = ("runtime_fragment_library", "runtime_vertex_library", "render_pipeline_create")
WATCH = ("retile_host", "display_transfer_host", "resolve_bytes_host", "publish_bytes_host",
         "bind_total", "encode_total", "submission_pressure_wait", "upload_arena_wait")


def read_json(path):
    return json.loads(path.read_bytes())


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n")


def sha(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def quiet(owned=None):
    """Check the actual host and installed apps; never signal foreign processes."""
    chip = subprocess.check_output(
        ["/usr/sbin/sysctl", "-n", "machdep.cpu.brand_string"], text=True, timeout=4).strip()
    if chip != "Apple M1":
        raise RuntimeError("Replay requires the Apple M1 host")
    rows = subprocess.check_output(
        ["/bin/ps", "-axo", "pgid=,comm="], text=True, timeout=5).splitlines()
    processes = [line.split(None, 1) for line in rows if line.strip()]
    for name in APPS:
        if any(f"/{name.lower()}/contents/macos/" in command.lower()
               for _, command in processes):
            raise RuntimeError(f"Installed {name} is running")
        installed = Path.home() / "Applications" / name
        manifest = installed / "Contents/Resources/build.json"
        if not manifest.is_file():
            raise RuntimeError(f"Installed app manifest is missing: {manifest}")
        lock = Path(read_json(manifest)["user_dir"]).expanduser() / ".gameplay.lock"
        if lock.exists():
            with lock.open("rb") as stream:
                fcntl.flock(stream, fcntl.LOCK_EX | fcntl.LOCK_NB)
    conflicts = [Path(command).name for group, command in processes
                 if int(group) != owned and FOREIGN.fullmatch(Path(command).name)]
    if conflicts:
        raise RuntimeError(f"Foreign renderer or compiler process: {conflicts}")


def bind_product(build, source):
    audit = read_json(build / "native-metal-audit.json")
    revision = subprocess.check_output(
        ["git", "-C", str(source), "rev-parse", "HEAD"], text=True, timeout=10).strip()
    if subprocess.check_output(["git", "-C", str(source), "status", "--porcelain"],
                               text=True, timeout=15).strip():
        raise RuntimeError("Candidate source checkout is not clean")
    if (audit["platform"], audit["renderer"], audit["architecture"],
        audit["source_revision"], audit["cpu_jit_enabled"],
        audit["tracked_source_modified"]) != ("mac", "native_metal", "arm64", revision, True, False):
        raise RuntimeError("The build audit must identify this exact clean JIT Metal candidate")
    binary = build / "bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom"
    libraries = audit.get("runtime_metal_libraries", {})
    if "cara-pica.metallib" not in libraries or sha(binary) != audit["binary_sha256"]:
        raise RuntimeError("The executable or bundled PICA library is unbound")
    for name, checksum in libraries.items():
        if Path(name).name != name or sha(binary.parent.parent / "Resources" / name) != checksum:
            raise RuntimeError(f"Library hash mismatch: {name}")
    lane = source / "emulator/src/video_core/renderer_metal/pica_metal_native_draw_lane.mm"
    lane_text = lane.read_text()
    if FLAG not in lane_text or "CARA_REGULAR_STAGING runs={}" not in lane_text:
        raise RuntimeError("Retile toggle and execution witness missing from source")
    return binary, audit


def rom_identity():
    state = ROM.stat()
    if not ROM.is_file() or state.st_size != 1073741824:
        raise RuntimeError("Unexpected Luigi cartridge file")
    return state.st_dev, state.st_ino, state.st_size, state.st_mtime_ns


def group_alive(group):
    try:
        os.killpg(group, 0)
        return True
    except ProcessLookupError:
        return False


def execute(folder, binary, audit, enabled, receipt, fixed_window, *, instrumentation=None,
            adaptive_wide_start=False):
    quiet()
    guest = folder / "guest"
    guest.mkdir(parents=True)
    environment = {key: value for key, value in os.environ.items() if not key.startswith("CARA_")}
    flags = dict(
        CARA_USER_DIR=str(guest), CARA_CPU_BACKEND="jit", CARA_NATIVE_DIAGNOSTICS="1",
        CARA_PROFILE_GUEST_CPU_PERCENT="100", CARA_MAX_SPEED_PERCENT="100",
        CARA_COMPAT_CAPTURE_INTERVAL="200", CARA_REFRESH_TIMING="1", CARA_PAUSE_ON_FOCUS_LOSS="0",
        CARA_MAC_METAL_LEARN="0", CARA_METAL_PIPELINE_LEARNING="0",
        CARA_METAL_FRAME_COST="1", CARA_METAL_EARLY_PROFILE="1", CARA_METAL_VERTEX_FALLBACK="0",
        CARA_METAL_RUNTIME_TEV="1", CARA_METAL_GENERAL_FRAGMENT="1",
        CARA_METAL_DIRECT_COLOR_EXPORT="1", CARA_METAL_QUEUE_COLOR_EXPORT="1",
        CARA_METAL_DIRECT_EXPORT_CONSUMPTION="0", CARA_METAL_RETIRE_CACHED_INPUTS_AT_RECORD="0",
        CARA_METAL_COLOR_EXPORT_IN_PLACE="0", CARA_METAL_REUSE_PREVIOUS_VS_UNIFORM="0",
        CARA_METAL_OWNER_CPU_PROFILE="1",
    )
    flags[FLAG] = str(int(enabled))
    if fixed_window:
        flags["CARA_METAL_SUBMISSION_WINDOW"] = str(fixed_window)
    if adaptive_wide_start:
        if fixed_window:
            raise ValueError("Adaptive wide start cannot combine with a fixed queue")
        flags["CARA_METAL_QUEUE_START_WIDE"] = "1"
    if instrumentation:
        if not set(instrumentation) <= {
            "CARA_COMPAT_CAPTURE_INTERVAL", "CARA_METAL_FRAME_COST", "CARA_METAL_EARLY_PROFILE",
            "CARA_METAL_OWNER_CPU_PROFILE", "CARA_METAL_QUEUE_POLICY_REPORT",
        }:
            raise ValueError("Instrumentation override changed a gameplay or renderer option")
        flags.update(instrumentation)
    (guest / "inputs.txt").write_text("".join(f"{f} down A\n{f+6} up A\n" for f in PRESSES))
    args = [str(binary), str(ROM), str(FRAMES)]
    write_json(folder / "PLAN.json", dict(argv=args, cara=flags,
               source_revision=audit["source_revision"], binary_sha256=audit["binary_sha256"],
               timeout_s=TIMEOUT, roi=WINDOW))
    receipt.update(passed=False, quiet_checks=1, cleanup=[])
    log_path = folder / "game.log"
    started = time.monotonic()
    with log_path.open("xb") as log:
        child = subprocess.Popen(args, env={**environment, **flags}, stdout=log,
                                 stderr=subprocess.STDOUT, start_new_session=True)
        receipt["pid"] = child.pid
        exit_status = None
        try:
            while True:
                reaped, status, usage = os.wait4(child.pid, os.WNOHANG)
                if reaped:
                    exit_status = os.waitstatus_to_exitcode(status)
                    child.returncode = exit_status
                    receipt["process_cpu_seconds"] = usage.ru_utime + usage.ru_stime
                    receipt["max_rss_bytes"] = usage.ru_maxrss
                    break
                quiet(child.pid)
                receipt["quiet_checks"] += 1
                if time.monotonic() - started > TIMEOUT:
                    raise TimeoutError("Luigi replay exceeded host deadline")
                if log_path.stat().st_size > 24 * 1024 * 1024:
                    raise RuntimeError("Luigi replay exceeded 24 MiB log limit")
                time.sleep(0.5)
        finally:
            # Only the process group created by this Popen may be cleaned up.
            for sig in (signal.SIGTERM, signal.SIGKILL):
                if not group_alive(child.pid):
                    break
                try:
                    os.killpg(child.pid, sig)
                    receipt["cleanup"].append(sig.name)
                except ProcessLookupError:
                    break
                if exit_status is None:
                    try:
                        exit_status = child.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        pass
                if group_alive(child.pid):
                    time.sleep(0.25)
            if exit_status is None:
                exit_status = child.wait(timeout=4)
            receipt.update(exit=exit_status, group_empty=not group_alive(child.pid),
                           whole_host_seconds=time.monotonic() - started)
            write_json(folder / "PROCESS.json", receipt)
    if receipt["exit"] != 0 or not receipt["group_empty"] or receipt["cleanup"]:
        raise RuntimeError("Replay failed or required owned-process cleanup")
    quiet()
    return guest, ANSI.sub("", log_path.read_text(errors="replace"))


def checkpoint(guest, frame):
    return guest if frame == FRAMES else guest / f"frame-{frame}"


def panels(path):
    meta = read_json(path / "metal-benchmark-frame.json")
    image = (path / "metal-benchmark-frame.bgra").read_bytes()
    pitch = meta["row_stride"]
    if (meta["format"], meta["origin"], meta["width"], meta["height"]) != ("BGRA8", "top_left", 400, 480):
        raise RuntimeError("Unexpected native LCD capture layout")
    if pitch < 1600 or len(image) != 480 * pitch:
        raise RuntimeError("Invalid LCD buffer length or pitch")
    result = {}
    for label, expected in (("top", [0, 0, 400, 240]), ("bottom", [40, 240, 360, 480])):
        if meta[label] != expected:
            raise RuntimeError(f"Unexpected {label} LCD rectangle")
        x0, y0, x1, y1 = meta[label]
        result[label] = hashlib.sha256(b"".join(
            image[y * pitch + 4 * x0:y * pitch + 4 * x1] for y in range(y0, y1))).hexdigest()
    return result


def phases(path):
    with (path / "metal-binding-profile.csv").open(newline="") as stream:
        return {r["phase"]: (int(r["calls"]), int(r["elapsed_ns"])) for r in csv.DictReader(stream)}


def summarize(guest, log, enabled, receipt):
    if not all(value in log for value in ("CPU_BACKEND jit jit_cores=4",
                                          "GUEST_TIMING clock=100 p3d=0 ppf=0 soft_knee=0 bounded_pacing=0 speed_limit=1 max_speed=100",
                                          "Opened SDL audio device",
                                          "TITLE 4000000055f00",
                                          f"RESULT frames={FRAMES} presented={FRAMES} captured=1")):
        raise RuntimeError("JIT, timed full-speed game, audio or completed presentation record missing")
    observed = [(int(frame), action) for frame, action in re.findall(
        r"^INPUT frame=(\d+) (down|up) A(?: 0 0)?$", log, re.MULTILINE)]
    expected = [(frame, action) for press in PRESSES for frame, action in ((press, "down"), (press + 6, "up"))]
    if observed != expected:
        raise RuntimeError("Scripted input was missing, repeated or reordered")
    with (guest / "refresh-timing.csv").open(newline="") as stream:
        timings = [(int(r["refresh"]), int(r["elapsed_ns"])) for r in csv.DictReader(stream)]
    if [frame for frame, _ in timings] != list(range(1, FRAMES + 1)) or any(ns <= 0 for _, ns in timings):
        raise RuntimeError("Replay refresh timing is incomplete")
    profile = {frame: phases(checkpoint(guest, frame)) for frame in CHECKPOINTS}
    receipt["panels"] = {str(frame): panels(checkpoint(guest, frame)) for frame in CHECKPOINTS}
    receipt["work"] = {str(frame): {metric: profile[frame][metric][0] for metric in WORK}
                       for frame in CHECKPOINTS}
    for frame in CHECKPOINTS:
        if profile[frame]["native_present"][0] != frame or profile[frame]["vertex_fallback_draws"][0]:
            raise RuntimeError(f"Presentation or vertex-fallback work mismatch at {frame}")
    receipt["guest_sdmc"] = {str(path.relative_to(guest)): sha(path)
                             for path in sorted((guest / "sdmc").rglob("*")) if path.is_file()}
    start, stop = WINDOW
    selected = sorted(ns / 1e6 for frame, ns in timings
                      if start < frame <= stop and frame not in CHECKPOINTS)
    receipt["late_elapsed_ms"] = {"mean": statistics.mean(selected),
        "p99": selected[math.ceil(.99 * len(selected)) - 1], "max": selected[-1],
        "capture_frames_excluded": True, "samples": len(selected)}
    receipt["late_host_spans"] = {}
    for phase in WATCH + COMPILES:
        calls, ns = profile[stop][phase]
        base_calls, base_ns = profile[start][phase]
        if calls < base_calls or ns < base_ns:
            raise RuntimeError(f"Nonmonotonic phase: {phase}")
        receipt["late_host_spans"][phase] = [calls - base_calls, (ns - base_ns) / ((stop - start) * 1e6)]
    receipt["late_shader_builds"] = {phase: receipt["late_host_spans"][phase][0] for phase in COMPILES}
    receipt["retile_witnesses"] = []
    previous_checkpoint = 0
    for line in log.splitlines():
        if hit := re.fullmatch(r"CAPTURE frame=(\d+)", line):
            previous_checkpoint = int(hit[1])
        if hit := MARKER.search(line):
            receipt["retile_witnesses"].append([previous_checkpoint, *map(int, hit.groups())])
    marks = receipt["retile_witnesses"]
    if (not enabled and marks) or any(
        marks[i][k] <= marks[i - 1][k] for i in range(1, len(marks)) for k in (1, 2, 3)):
        raise RuntimeError("Unexpected retile activation or nonmonotonic execution witness")
    late = [mark for mark in marks if start <= mark[0] < stop]
    receipt["retile_late_logged_markers"] = late
    receipt["retile_late_confirmed_lower_bound"] = (
        late[-1][1] - late[0][1] + 1 if late else 0)
    if not receipt["late_host_spans"]["retile_host"][0]:
        raise RuntimeError("The selected scene did not execute the retile route")
    owner = {int(frame): int(ns) for frame, ns in re.findall(
        r"^METAL_OWNER_CPU frame=(\d+) ns=(\d+)$", log, re.MULTILINE)}
    if start in owner and stop in owner and owner[stop] > owner[start]:
        receipt["late_owner_cpu_ms_per_refresh"] = (owner[stop] - owner[start]) / ((stop - start) * 1e6)
    receipt["passed"] = True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--fixed-window", type=int, choices=(32,))
    args = parser.parse_args()
    quiet()
    build, source, output = (p.resolve() for p in (args.build, args.source, args.output))
    binary, audit = bind_product(build, source)
    rom_before = rom_identity()
    output.mkdir()
    report = dict(passed=False, revision=audit["source_revision"], audit=audit, cases={},
                  scope="Instrumented mechanism pair; driver cache warmth unknown; no drift bound. "
                        "Game parity checks cover rendered LCDs, renderer work and guest SD files. "
                        "This Mac frontend does not emit exact guest command/tick ledgers.")
    try:
        for enabled, name in ((False, "off"), (True, "on")):
            receipt = report["cases"][name] = {}
            guest, log = execute(output / name, binary, audit, enabled, receipt, args.fixed_window)
            if args.fixed_window and (f"submission window={args.fixed_window} adaptive=false" not in log
                                      or "Native Metal adaptive slots=" in log):
                raise RuntimeError("Metal did not use the requested fixed queue depth")
            summarize(guest, log, enabled, receipt)
            if rom_identity() != rom_before:
                raise RuntimeError("Cartridge changed during replay")
            write_json(output / name / "CASE.json", receipt)
        off, on = (report["cases"][name] for name in ("off", "on"))
        for key in ("work", "panels", "guest_sdmc"):
            if off[key] != on[key]:
                raise RuntimeError(f"Same-build Metal parity failed: {key}")
        bind_product(build, source)
        report["decision"] = (
            "matched-and-observed-retile-in-late-window" if on["retile_late_logged_markers"]
            else "matched-but-no-late-window-activation-witness")
        report["passed"] = True
    except BaseException as error:
        report["error"] = repr(error)
        raise
    finally:
        write_json(output / "RESULT.json", report)
        print(output, flush=True)


if __name__ == "__main__":
    main()
