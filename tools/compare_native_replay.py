#!/usr/bin/env python3
"""Compare two scripted native Mac CPU runs. Print aggregate timings only."""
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


def read_run(folder, end):
    settings = json.loads((folder / "native-settings.json").read_bytes())
    require(settings["use_cpu_jit"] is False and settings["use_frame_limit"] is True and
            settings["guest_cpu_percent"] == settings["maximum_speed_percent"] ==
            settings["frame_limit"] == 100, "expected capped 100% CaraInterp")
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


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("reference", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--end", required=True, type=int)
    parser.add_argument("--task-counters", action="store_true",
                        help="compare all recorded task counter windows, independent of warmup")
    parser.add_argument("--warmup", default=300, type=int)
    parser.add_argument("--checkpoints", required=True, type=int, nargs="+")
    try:
        print(json.dumps(compare(**vars(parser.parse_args())), indent=2))
    except (ValueError, OSError, KeyError, TypeError, csv.Error) as error:
        parser.error(str(error))
