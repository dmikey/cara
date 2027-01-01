#!/usr/bin/env python3
"""Compare matched Mac CaraInterp timings or diagnose JIT parity without reporting speed."""
import argparse
import csv
import json
import math
from pathlib import Path

FIELDS = ("refresh elapsed_ns owner_cpu_ns process_cpu_ns ticks global_ticks draw_requests "
          "command_lists display_transfers texture_copies fills software_vertex_draws "
          "skipped_draws pc0 pc1 pc2 pc3").split()


def require(ok, message):
    if not ok:
        raise ValueError(message)


def read_run(folder, end, *, jit=False):
    settings = json.loads((folder / "native-settings.json").read_bytes())
    require(settings["use_cpu_jit"] is jit and settings["use_frame_limit"] is True and
            settings["guest_cpu_percent"] == settings["maximum_speed_percent"] ==
            settings["frame_limit"] == 100, "expected capped 100% JIT" if jit else "expected capped 100% CaraInterp")
    timers = settings["diagnostic_clock"]["timers"]
    require(sorted(t["core"] for t in timers) == list(range(4)) and
            all(t["effective_percent"] == 100 for t in timers), "guest timer mismatch")
    profile = json.loads((folder / "native-benchmark-after-profile.json").read_bytes())
    require(profile["guest_cpu_effective_percent"] == 100, "guest clock changed")
    shutdown = json.loads((folder / "native-shutdown-status.json").read_bytes())
    require(shutdown["core_closed"] is True and shutdown["powered_on"] is False and
            shutdown["shutdown_failed"] is False, "unclean shutdown")
    ini = (folder / "config/sdl2-config.ini").read_text().splitlines()
    skip = [line.strip() for line in ini if line.partition("=")[0].strip() == "adaptive_frame_skip"]
    require(skip == ["adaptive_frame_skip=false"], "check adaptive frame skip")
    with (folder / "native-replay-ledger.csv").open(newline="") as stream:
        reader = csv.reader(stream)
        require(next(reader, None) == FIELDS, "unknown ledger format")
        rows = [tuple(map(int, row)) for row in reader]
    require(len(rows) == end + 2, "missing refreshes or final boundary")
    for i, row in enumerate(rows):
        require(len(row) == len(FIELDS) and row[0] == i and row[12] == 0,
                f"invalid row or skipped draw at {i}")
        if i:
            require(row[1] > 0 and all(row[j] >= rows[i-1][j] for j in (2, 3)),
                    f"invalid host timing at {i}")
    require(rows[-1][6] > 0, "no draws")
    return settings, rows


def summarize(rows, warmup):
    window = rows[warmup+1:-1]
    times = sorted(row[1] / 1e6 for row in window)
    result = {name: times[math.ceil(len(times)*q)-1] for name, q in
              (("p50_ms", .5), ("p95_ms", .95), ("p99_ms", .99), ("p999_ms", .999))}
    worst = max(window, key=lambda r: r[1])
    result.update(peak_ms=times[-1], peak_refresh=worst[0],
                  over_20_ms=sum(t > 20 for t in times), hz=1000*len(times)/sum(times))
    # The CPU counters are cumulative. Compare the same refresh as the wall
    # peak so a busy emulation thread can be distinguished from a long wait.
    for pos, name in ((2, "owner"), (3, "process")):
        cpu = [(row[pos] - rows[row[0]-1][pos]) / 1e6 for row in window]
        result[name + "_ms"] = (window[-1][pos] - rows[warmup][pos]) / len(times) / 1e6
        result[name + "_p99_ms"] = sorted(cpu)[math.ceil(len(cpu)*.99)-1]
        result[name + "_at_wall_peak_ms"] = cpu[worst[0] - warmup - 1]
    return result


def counter_windows(folder, end):
    """Task-wide deltas. Interrupt wakeups and core mix help flag scheduling noise."""
    with (folder / "native-replay-task-counters.csv").open(newline="") as stream:
        reader = csv.DictReader(stream)
        fields = reader.fieldnames or []
        require(len(fields) == len(set(fields)), "duplicate counter field")
        samples = []
        for row in reader:
            require(None not in row and None not in row.values(), "invalid counter row")
            samples.append({k: int(v) for k, v in row.items()})
    require(len(samples) >= 2 and samples[0]["refresh"] == 0, "missing counter baseline")
    windows = []
    for a, b in zip(samples, samples[1:]):
        require(all(0 < a[k] == b[k] for k in ("pid", "flavor", "timebase_numer", "timebase_denom")),
                "counter source changed")
        require(all(0 <= a[k] <= b[k] for k in fields), "counter decreased")
        delta = {k: b[k] - a[k] for k in fields}
        n = delta["refresh"]
        require(n > 0 and b["refresh"] <= end, "invalid counter interval")
        ticks = delta["user_ticks"] + delta["system_ticks"]
        p_ticks = delta["user_p_ticks"] + delta["system_p_ticks"]
        require(0 <= p_ticks <= ticks and ticks > 0 and delta["cycles"] > 0
                and delta["instructions"] > 0, "invalid CPU counters")
        windows.append(dict(first=a["refresh"]+1, last=b["refresh"],
                            cycles_per_refresh=delta["cycles"]/n,
                            instructions_per_refresh=delta["instructions"]/n,
                            performance_core_tick_percent=100*p_ticks/ticks,
                            interrupt_wakeups=delta["interrupt_wakeups"]))
    return tuple(samples[0][k] for k in ("flavor", "timebase_numer", "timebase_denom")), windows


def compare(reference, candidate, end, checkpoints, warmup=300, task_counters=False):
    require(0 <= warmup < end and checkpoints and len(set(checkpoints)) == len(checkpoints)
            and all(0 <= i <= end+1 for i in checkpoints), "invalid replay window")
    settings, left = read_run(reference, end)
    other, right = read_run(candidate, end)
    require(settings == other, "settings mismatch")
    inputs = (reference / "inputs.txt").read_bytes()
    require(inputs.strip() and inputs == (candidate / "inputs.txt").read_bytes(), "script mismatch")
    for i, (a, b) in enumerate(zip(left, right)):
        for j in range(4, len(FIELDS)):
            require(a[j] == b[j], f"{FIELDS[j]} mismatch at {i}")
    layout = settings["presentation"]
    width, height = layout["drawable_width"], layout["drawable_height"]
    require(width > 0 and height > 0 and
            layout["top_screen_height"] == layout["bottom_screen_height"] == height/2 and
            0 < layout["bottom_screen_width"] <= width and
            0 < layout["top_screen_width"] <= width, "expected stacked LCDs")
    for i in checkpoints:
        name = f"native-frame-{i}.rgba"
        a, b = [(folder / name).read_bytes() for folder in (reference, candidate)]
        require(len(a) == len(b) == width*height*4, f"invalid RGBA capture at {i}")
        require(a == b, f"LCD mismatch at {i}")
    result = dict(rows=len(left), checkpoints=checkpoints, reference=summarize(left, warmup),
                  candidate=summarize(right, warmup))
    if task_counters:
        source, before = counter_windows(reference, end)
        other_source, after = counter_windows(candidate, end)
        require(source == other_source, "counter sources differ")
        require([w["last"] for w in before] == [w["last"] for w in after],
                "counter intervals differ")
        result["reference"]["task_counters"] = before
        result["candidate"]["task_counters"] = after
    return result


def clock_reads(path):
    """Read an ordered GetSystemTick trace from an instrumented replay.

    The header names the eight columns. Addresses are eight hex digits.
    Sequence numbers start at one. A final #end,N counts all calls, even
    those omitted if the recorder hit its cap. Supply traces from the same
    runs as the ledgers, since this format has no embedded run identifier.
    """
    with path.open(encoding="ascii", newline="") as stream:
        rows = csv.reader(stream, strict=True)
        require(next(rows, None) == "seq tick core thread svc_pc resume_pc lr thumb".split(),
                "invalid clock header")
        count = 0
        for row in rows:
            if row[:1] == ["#end"]:
                require(count > 0 and row == ["#end", str(count)] and next(rows, None) is None,
                        "invalid clock footer")
                return
            count += 1
            require(len(row) == 8 and row[0] == str(count) and row[2] in ("0", "1", "2", "3")
                    and row[7] in ("0", "1") and row[1].isdecimal() and row[3].isdecimal()
                    and all(len(v) == 8 and all(c in "0123456789abcdefABCDEF" for c in v)
                            for v in row[4:7]), f"invalid clock row {count}")
            tick, thread = int(row[1]), int(row[3])
            require(tick < 2**63 and thread < 2**32, f"clock value out of range at {count}")
            yield tick, (row[2], thread, *(int(x, 16) for x in row[4:7]), row[7])
        raise ValueError("missing clock footer")


def compare_clocks(reference, candidate):
    """Report positional differences without exporting guest addresses."""
    from itertools import zip_longest

    require(not reference.samefile(candidate), "expected distinct clock traces")
    counts = dict(caller=0, tick=0, unmatched=0)
    first = None
    matched_rows = 0
    for seq, (a, b) in enumerate(zip_longest(clock_reads(reference), clock_reads(candidate)), 1):
        if a == b:
            matched_rows += 1
            continue
        if first is None:
            first = seq
        if a is None or b is None:
            counts["unmatched"] += 1
        else:
            counts["caller"] += a[1] != b[1]
            counts["tick"] += a[0] != b[0]
    return dict(equal_rows=matched_rows, first=first, **counts)


def compare_guest_pcm(reference, candidate):
    """Compare completed, headerless DSP captures before host buffering.

    Both inputs must use the same native sample rate and interleaved S16LE
    stereo layout. Raw files cannot identify their run or detect identical
    truncation. Frame indices are zero-based.
    """
    import struct

    require(not reference.samefile(candidate), "expected distinct guest PCM files")
    sizes = [p.stat().st_size for p in (reference, candidate)]
    require(all(n and n % 4 == 0 for n in sizes), "empty or partial stereo frame in guest PCM")
    common = min(sizes) // 4
    first = channel = None
    different = 0
    with reference.open("rb") as left, candidate.open("rb") as right:
        for start in range(0, common, 16384):
            length = min(16384, common - start) * 4
            a, b = left.read(length), right.read(length)
            require(len(a) == len(b) == length, "short read in guest PCM")
            if a == b:
                continue
            for index, (x, y) in enumerate(zip(struct.iter_unpack("<hh", a),
                                                struct.iter_unpack("<hh", b)), start):
                if x != y:
                    different += 1
                    if first is None:
                        first = index
                        channel = "left" if x[0] != y[0] else "right"
    unmatched = abs(sizes[0] - sizes[1]) // 4
    if unmatched and first is None:
        first = common
    return dict(reference_frames=sizes[0] // 4, candidate_frames=sizes[1] // 4,
                differing_frames=different, unmatched_frames=unmatched,
                first_frame=first, first_channel=channel)


def diagnose_jit(reference, candidate, end, checkpoints, clock_traces=None, guest_pcm=None):
    """Compare work only. Never issue a timing result for different backends."""
    require(end > 0 and checkpoints and len(set(checkpoints)) == len(checkpoints)
            and all(0 <= i <= end+1 for i in checkpoints), "invalid replay window")
    jit, left = read_run(reference, end, jit=True)
    static, right = read_run(candidate, end)
    for settings, backend in ((jit, "jit"), (static, "fastinterp")):
        cores = settings["cores"]
        require(settings["cpu_environment"]["CARA_CPU_BACKEND"] == backend
                and settings["use_shader_jit"] is False
                and sorted(c["core"] for c in cores) == list(range(4)), "backend mismatch")
        if backend == "jit":
            require(all(c.get("backend") == "non-FastInterp override" for c in cores),
                    "unexpected JIT core")
        else:
            require(all(c.get("cache_entries", 0) > 0 for c in cores), "missing interpreter core")

    def shared(settings):
        return {k: v for k, v in settings.items() if k not in ("use_cpu_jit", "cpu_environment", "cores")}

    require(shared(jit) == shared(static), "non-CPU settings mismatch")
    inputs = (reference / "inputs.txt").read_bytes()
    require(inputs.strip() and inputs == (candidate / "inputs.txt").read_bytes(), "script mismatch")

    def differences(a, b):
        mismatches = [i for i, (x, y) in enumerate(zip(a, b)) if x != y]
        return dict(count=len(mismatches), first=mismatches[0] if mismatches else None)

    def graphics(rows):
        # Compare each refresh's contribution separately from its running totals.
        require(not any(rows[0][6:13]), "nonzero initial graphics counters")
        yield rows[0][6:13]
        for prev, row in zip(rows, rows[1:]):
            delta = tuple(x-y for x, y in zip(row[6:13], prev[6:13]))
            require(min(delta) >= 0, "graphics counter decreased")
            yield delta

    result = {"rows": len(left), "graphics_per_refresh": differences(graphics(left), graphics(right))}
    for label, section in (("ticks", slice(4, 6)), ("pcs", slice(13, 17)), ("ledger", slice(4, 17))):
        result[label] = differences((r[section] for r in left), (r[section] for r in right))
    layout = jit["presentation"]
    width, height = layout["drawable_width"], layout["drawable_height"]
    require(width > 0 and height > 0 and height % 2 == 0 and
            layout["top_screen_height"] == layout["bottom_screen_height"] == height//2 and
            all(0 < layout[k+"_screen_width"] <= width for k in ("top", "bottom")), "expected stacked LCDs")
    half = width * height * 2
    result["lcd"] = []
    for i in checkpoints:
        name = f"native-frame-{i}.rgba"
        a, b = [(folder / name).read_bytes() for folder in (reference, candidate)]
        require(len(a) == len(b) == 2*half, f"invalid RGBA capture at {i}")
        result["lcd"].append(dict(refresh=i, first_half_equal=a[:half] == b[:half],
                                  second_half_equal=a[half:] == b[half:]))
    result["matched"] = result["ledger"]["count"] == 0 and all(
        c["first_half_equal"] and c["second_half_equal"] for c in result["lcd"])
    if clock_traces is not None:
        result["clock_reads"] = compare_clocks(*clock_traces)
        result["matched"] &= result["clock_reads"]["first"] is None
    if guest_pcm is not None:
        result["guest_pcm"] = compare_guest_pcm(*guest_pcm)
        result["matched"] &= result["guest_pcm"]["first_frame"] is None
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--end", required=True, type=int)
    parser.add_argument("--task-counters", action="store_true",
                        help="compare all recorded task counter windows, independent of warmup")
    parser.add_argument("--warmup", default=300, type=int)
    parser.add_argument("--checkpoints", required=True, type=int, nargs="+")
    parser.add_argument("--diagnose-jit", action="store_true",
                        help="JIT reference vs CaraInterp, parity only. Exit 1 on mismatch.")
    parser.add_argument("--clock-traces", nargs=2, type=Path, metavar=("JIT_CSV", "STATIC_CSV"),
                        help="also require matching GetSystemTick traces in --diagnose-jit mode")
    parser.add_argument("--guest-pcm", nargs=2, type=Path, metavar=("JIT_PCM", "STATIC_PCM"),
                        help="require exact pre-buffer stereo S16LE audio in --diagnose-jit mode")
    try:
        args = vars(parser.parse_args())
        if args.pop("diagnose_jit"):
            require(not args.pop("task_counters"), "timings unavailable in parity mode")
            args.pop("warmup")
            result = diagnose_jit(**args)
            print(json.dumps(result, indent=2))
            if not result["matched"]:
                raise SystemExit(1)
        else:
            require(args.pop("guest_pcm") is None, "guest PCM requires --diagnose-jit")
            require(args.pop("clock_traces") is None, "clock traces require --diagnose-jit")
            print(json.dumps(compare(**args), indent=2))
    except (ValueError, OSError, KeyError, TypeError, csv.Error) as error:
        parser.error(str(error))
