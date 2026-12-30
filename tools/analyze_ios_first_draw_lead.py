#!/usr/bin/env python3
"""Summarize the time available after a GLES link and before its first draw.

Input is Cara's CARA_GL_SHADER_CENSUS emulator log. The report contains only
aggregates; it does not copy shader sources, game data, or raw log lines.
"""

from __future__ import annotations

import argparse
import re
import statistics
from pathlib import Path


STAMP = re.compile(r"\[\s*([0-9.]+)\]")
LINK = re.compile(r"CaraShader link program=(\d+) shaders=([0-9,]+).*? us=(\d+)")
COMPILE = re.compile(r"CaraShader compile stage=(\w+) shader=(\d+) .*? us=(\d+)")
FIRST = re.compile(r"CaraShader first_draw program=(\d+) us=(\d+)")


def percentile(values: list[float], proportion: float) -> float:
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(proportion * len(ordered)))]


def summarize(path: Path) -> dict[str, float | int]:
    compiled: dict[int, tuple[float, float]] = {}
    linked: dict[int, tuple[float, list[int]]] = {}
    link_to_draw: list[float] = []
    last_stage_to_draw: list[float] = []
    last_stage_start_to_draw: list[float] = []
    first_cost: list[float] = []
    for line in path.open(errors="replace"):
        stamp = STAMP.search(line)
        if stamp is None:
            continue
        when = float(stamp.group(1))
        compile_event = COMPILE.search(line)
        if compile_event:
            duration = int(compile_event.group(3)) / 1_000_000
            compiled[int(compile_event.group(2))] = (when - duration, when)
        link_event = LINK.search(line)
        if link_event:
            linked[int(link_event.group(1))] = (
                when, [int(value) for value in link_event.group(2).split(",")]
            )
        draw_event = FIRST.search(line)
        if draw_event is None:
            continue
        program = int(draw_event.group(1))
        if program not in linked:
            continue
        draw_microseconds = int(draw_event.group(2))
        draw_start = when - draw_microseconds / 1_000_000
        link_end, stages = linked[program]
        lead = (draw_start - link_end) * 1_000_000
        if lead < 0:
            continue  # Timestamps from different threads cannot be ordered here.
        link_to_draw.append(lead)
        first_cost.append(draw_microseconds)
        stage_times = [compiled[shader] for shader in stages if shader in compiled]
        if stage_times:
            latest = max(stage_times, key=lambda interval: interval[1])
            last_stage_to_draw.append((draw_start - latest[1]) * 1_000_000)
            last_stage_start_to_draw.append((draw_start - latest[0]) * 1_000_000)
    if not link_to_draw:
        raise ValueError("No linked first-draw pairs found in this census log")
    return {
        "matched_programs": len(link_to_draw),
        "link_to_draw_min_us": round(min(link_to_draw), 1),
        "link_to_draw_p50_us": round(statistics.median(link_to_draw), 1),
        "link_to_draw_p90_us": round(percentile(link_to_draw, 0.9), 1),
        "link_to_draw_max_us": round(max(link_to_draw), 1),
        "last_stage_compile_to_draw_p50_us": round(statistics.median(last_stage_to_draw), 1),
        "last_stage_start_to_draw_p50_us": round(statistics.median(last_stage_start_to_draw), 1),
        "first_draw_cost_p50_us": round(statistics.median(first_cost), 1),
        "first_draw_cost_max_us": max(first_cost),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    for key, value in summarize(args.log).items():
        print(f"{key}={value}")
