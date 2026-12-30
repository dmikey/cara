#!/usr/bin/env python3
"""Emit a small, reviewed C++ profile from paired private GLES runs. No ROM data."""
import json
import math
import re
import sys
from pathlib import Path


def require(value, message):
    if not value:
        raise ValueError(message)


def read(folder):
    def data(name):
        return json.loads((folder / name).read_bytes())

    result = data("RESULT.json")
    plan = data("PLAN.json")
    mode = plan.pop("CARA_IOS_PREDICTIVE_GLES", "0")
    details = data("details.json")["result"]
    device = details["hardwareProperties"]["productType"]
    os_build = details["deviceProperties"]["osBuildUpdate"]
    require(re.fullmatch(r"i(?:Pad|Phone)\d+,\d+", device), "invalid device")
    require(re.fullmatch(r"[A-Za-z0-9]+", os_build), "invalid OS build")
    status = result["status"]
    require(status["result_code"] == 0 and status["frames"] == 960 and
            status["guest_cpu_percent"] == status["maximum_speed_percent"] == 100 and
            status["paced"] and not status["adaptive_guest_cpu"] and
            status.get("gpu_backend") == "native_gles3" and
            status.get("host_presentation_coalesced") == 0 and
            status.get("factor_3d_percent") == 0 and
            status["internal_resolution_scale"] == 1 and not status["software_renderer"] and
            status["cpu_backend"] == "fastinterp" and status["host_presentation_submissions"] == 960 and
            plan["CARA_PROFILE_NO_ADAPTIVE_PRESENTATION"] == plan["CARA_IOS_PIPELINE_CACHE"] == "1",
            "unsupported workload")
    require(type(status.get("new_3ds")) is bool and
            isinstance(status.get("rom_filename"), str) and status["rom_filename"] and
            status.get("presentation_mode") == "mono_left_top", "incomplete game identity")
    lcd = []
    for frame in ("600", "960"):
        image = result["lcds"][frame]
        require(image["layout"]["gl_error"] == 0, "GL error")
        for panel in ("top", "bottom"):
            digest = image["panels"][panel]["sha256"]
            require(re.fullmatch("[0-9a-f]{64}", digest), "invalid hash")
            lcd.append(digest)
    log = (folder / "data/emulator.log").read_text(errors="replace")
    marker = re.search(r"\[\s*([\d.]+)\].*PICA command options", log)
    require(marker and result["guest_ledger"], "missing replay evidence")
    require(("GLES prediction:" in log and "0 late" in log) if mode == "1"
            else "Cara iOS prewarm:" in log, "missing warm cache")
    key = (device, status["title_id"], result["runtime"]["engine_build_fingerprint"],
           os_build, status["rom_filename"], status["new_3ds"], status["gpu_backend"],
           status["presentation_mode"], plan, result["guest_ledger"], lcd)
    stats = result["slices"]["1-960"]
    metrics = [float(marker[1])*1000] + [stats[k] for k in
                ("mean_ms", "p99_ms", "worst_ms", "process_cpu_ms")]
    require(all(math.isfinite(t) and t > 0 for t in metrics), "invalid timing")
    return key, mode, metrics


def qualify(paths):
    require(len(paths) >= 4 and len(paths) % 2 == 0, "provide at least two control/candidate pairs")
    require(len(set(path.resolve() for path in paths)) == len(paths), "duplicate runs")
    reference = None
    for control, candidate in zip(paths[::2], paths[1::2]):
        key, baseline, old = read(control)
        other, prediction, new = read(candidate)
        if reference is None:
            reference = key
        require(reference == key == other and (baseline, prediction) == ("0", "1"),
                "device, build, workload, mode or screen mismatch")
        require(new[0] <= old[0] - 10 and new[1] <= old[1]+.05 and new[2] <= old[2]+.25
                and new[3] <= old[3]+.5 and new[4] <= old[4]*1.02, "regression or weak gain")
    device, title, _, os_build = reference[:4]
    require(0 < title <= 2**64-1, "invalid title")
    return '    {0x%016XULL, "%s", "%s"},' % (title, device, os_build)


if __name__ == "__main__":
    print(qualify(list(map(Path, sys.argv[1:]))))
