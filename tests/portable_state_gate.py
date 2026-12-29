#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Release check using a locally generated ARM program, no game or user data."""
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LEGACY = {
    0: b"0a6e394562fb41b9030d86bdad8d138abc6bc66a7d8857b80cb08c2d592c7fbb",
    2: b"9c673c11e98bdc4bfe54370625c43fadb8057d4c15e1553b8c0b911353498105",
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def legacy_envelope(state, backend):
    # v1 and this first v2 reader share the same Boost graph. This tests
    # envelope migration only. Historical device checks remain separate.
    data = bytearray(state)
    data[:12] = b"CARAST01" + (1).to_bytes(4, "little")
    data[48:112] = LEGACY[backend]
    data[112:144] = hashlib.sha256(data[256:]).digest()
    data[184:256] = bytes(72)
    return bytes(data)


def check(exe, root):
    elf = root / "counter.elf"
    subprocess.run([sys.executable, ROOT / "tools/make_test_elf.py", elf], check=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith("CARA_")}
    subprocess.run([exe, elf, root / "rollback"], check=True, env=env, timeout=240)

    def run(name, backend, incoming=None, migration=False):
        directory = root / name
        directory.mkdir()
        output = directory / "output.carastate"
        if incoming:
            state, registers = incoming
            if migration:
                state = legacy_envelope(state, backend)
                output.write_bytes(state)
            (directory / "input.carastate").write_bytes(state)
        options = dict(env, CARA_TEST_TRANSFER="1")
        if backend == 2:
            options["CARA_TEST_JIT"] = "1"
        subprocess.run([exe, elf, directory], check=True, env=options, timeout=120)
        saved = (directory / "saved.txt").read_text().split()
        require(len(saved) == 85 and int(saved[0]) > 0, name + " missing guest data")
        if incoming:
            restored = (directory / "restored.txt").read_text().split()
            require(restored == registers, name + " restored guest data changed")
            require(int(saved[0]) > int(restored[0]), name + " failed to continue")
            require((directory / "input.carastate").read_bytes() == state, name + " input changed")
            if migration:
                require((directory / "output.carastate.v1-backup").read_bytes() == state,
                        name + " original state lost")
        data = output.read_bytes()
        require(data[:12] == b"CARAST02" + (2).to_bytes(4, "little"), name + " missing v2")
        require(int.from_bytes(data[180:184], "little") == backend, name + " wrong CPU")
        print(name, "passed", flush=True)
        return data, saved

    for origin, destination in [(2, 0), (0, 2)]:
        label = "jit" if origin == 2 else "fastinterp"
        first = run(label, origin)
        migrated = run(label + "-upgrade", origin, first, migration=True)
        transferred = run(label + "-transfer", destination, migrated)
        run(label + "-return", origin, transferred)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="cara-state-gate-") as folder:
        check(Path(sys.argv[1]).resolve(), Path(folder))
