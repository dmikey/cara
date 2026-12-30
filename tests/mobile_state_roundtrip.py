#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify three independently collected mobile counter runs, without loading any state."""
import argparse
import hashlib
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from make_test_elf import make_elf

# Both PT_LOAD segments are padded to 4 KiB when Cara creates the guest CodeSet.
GAME = hashlib.sha256(make_elf()[0x1000:].ljust(0x2000, b"\0")).digest()
SCHEMA = b"CARA64LE" + bytes([1] * 11) + bytes(53)


def require(condition, message):
    if not condition:
        raise ValueError(message)


def registers(path):
    items = tuple(map(int, path.read_text().split()))
    require(len(items) == 85 and items[0] > 0, f"{path}: missing guest values")
    return items


def check(directory, android, new_3ds, jit, previous):
    if not android:
        require((directory / "result.txt").read_text().strip() == "PASS", "iOS app failed")
    saved = registers(directory / "saved.txt")
    restored = registers(directory / "restored.txt")
    if previous:
        state, before, _ = previous
        require((directory / "input.carastate").read_bytes() == state, "input bytes changed")
        require(restored == before, "restored guest values differ")
        # GetGlobalTicks() can remain zero under the per-core scheduler. Its
        # recorded value still has to round-trip exactly with all 84 other fields.
        require(saved[0] > restored[0], "guest counter did not advance")
    else:
        require(not (directory / "input.carastate").exists(), "origin already had an input")
        require(saved == restored, "unexpected initial guest values")
        require(saved[3:5] == (0x12abcdea, 0x7890abcd) and saved[34] == 0x11223344,
                "missing GPU/VRAM/VFP markers")

    state = (directory / "output.carastate").read_bytes()
    require(len(state) > 256 and state[:16] == struct.pack("<8sII", b"CARAST02", 2, 256),
            "expected v2 header")
    size, raw = struct.unpack_from("<QQ", state, 32)
    require(size == len(state) - 256 and 0 < raw <= 768 * 1024 * 1024, "invalid lengths")
    digest = hashlib.sha256(state[:112] + bytes(32) + state[144:]).digest()
    require(state[112:144] == digest, "checksum mismatch")
    require(state[144:148] == struct.pack("<I", int(new_3ds)), "wrong 3DS mode")
    require(state[148:180] == GAME, "wrong counter image")
    require(state[180:184] == struct.pack("<I", 2 if android and jit else 0), "wrong CPU")
    require(state[184:256] == SCHEMA, "wrong schema")
    engine = state[48:112]
    if previous:
        require(engine != previous[2], "same engine fingerprint on both platforms")
    print(f"{directory.name} counter {restored[0]} -> {saved[0]}, SHA256 {hashlib.sha256(state).hexdigest()}")
    return state, saved, engine


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directories", nargs=3, type=Path, metavar="RUN")
    parser.add_argument("--from-android", action="store_true")
    parser.add_argument("--android-fastinterp", action="store_true")
    parser.add_argument("--new-3ds", action="store_true")
    args = parser.parse_args()
    previous = None
    for i, directory in enumerate(args.directories):
        android = args.from_android != (i == 1)
        previous = check(directory, android, args.new_3ds, not args.android_fastinterp, previous)
        if not i:
            first = previous[2]
    require(first == previous[2], "return build differs from origin")
    print("Both transfers matched all 85 guest values and continued execution.")
