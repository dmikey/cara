#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the offline probe built against rcheevos 12.5.0."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def check(probe, path, payload):
    result = subprocess.check_output([probe, path])
    assert json.loads(result) == {
        "console_id": 62,
        "memory_regions": 0,
        "game_hash": hashlib.md5(payload).hexdigest(),
    }, result


def main(probe):
    with tempfile.TemporaryDirectory() as folder:
        elf = Path(folder) / "counter.elf"
        generator = Path(__file__).resolve().parents[1] / "tools" / "make_test_elf.py"
        subprocess.run([sys.executable, generator, elf], check=True)
        check(probe, elf, elf.read_bytes())

        # 3DSX identification uses the code segment alone, after relocation headers.
        game = Path(folder) / "counter.3dsx"
        code = elf.read_bytes()[4096:4136]
        header = struct.pack("<4sHH6I", b"3DSX", 32, 8, 0, 0, len(code), 0, 0, 0)
        game.write_bytes((header + bytes(24) + code).ljust(512, b"\0"))
        check(probe, game, code)
        game.write_bytes(bytes(512))
        for path in (game, Path(folder) / "missing.3ds"):
            result = subprocess.run([probe, path], capture_output=True)
            assert result.returncode == 1 and not result.stdout, result


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
