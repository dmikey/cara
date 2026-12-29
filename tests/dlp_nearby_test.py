#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run two Mac processes over Apple Nearby with an authored, non-retail child."""
import hashlib
import json
import os
from pathlib import Path
import secrets
import struct
import subprocess
import sys
import tempfile

from apple_cia_launch_test import BASE_TITLE, cia_payload, executable

TITLE = BASE_TITLE | (1 << 32)
HERE = Path(__file__).resolve().parent


def make_child(padding=0):
    image = bytearray(executable(42))
    for offset in (0x108, 0x118, 0x400):
        struct.pack_into("<Q", image, offset, TITLE)
    struct.pack_into("<I", image, 0xc04, 0xeafffffe)  # idle after mov r0, #42
    image.extend(bytes(padding))
    struct.pack_into("<I", image, 0x104, len(image) // 512)
    package = bytearray(cia_payload([(0, 0, image)], TITLE))
    struct.pack_into("<I", package, 20, 0x3ac0)
    meta = bytearray(0x3ac0)
    meta[0x400:0x404] = b"SMDH"
    name = "Cara Fixture".encode("utf-16le")
    meta[0x608:0x608+len(name)] = name
    return package + meta


def check(folder, binary, digest, valid):
    room = f"{secrets.randbelow(10**12):012}"
    user = folder / ("approved" if valid else "mismatch")
    user.mkdir()
    env = dict(os.environ, CARA_USER_DIR=str(user), TMPDIR=str(user),
               CARA_NATIVE_DIAGNOSTICS="1", CARA_NATIVE_BENCHMARK="1",
               CARA_NATIVE_BENCHMARK_FRAMES="360", CARA_NATIVE_SCRIPT_ONLY_INPUT="1",
               CARA_DLP_CHILD_ID=f"{TITLE:016x}", CARA_DLP_CHILD_SHA256=digest)
    with subprocess.Popen([folder / "host"], stdin=subprocess.PIPE, text=True,
                          stdout=subprocess.PIPE) as host:
        try:
            host.stdin.write(room + "\n")
            host.stdin.close()
            config = dict(endpoint="cara-nearby://join", room=room, password="")
            guest = subprocess.run([binary, "--download-play", "--relay-stdin"],
                                   text=True, input=json.dumps(config) + "\n", env=env,
                                   stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=165)
            assert not list(user.glob("cara-child-*"))
            if valid:
                assert guest.returncode == 0 and "Native load result: 0" in guest.stdout, guest.stdout[-500:]
                assert host.wait(timeout=10) == 0 and "PASS received" in host.stdout.read()
                assert json.loads((user / "native-shutdown-status.json").read_text())["core_closed"]
            else:
                assert guest.returncode != 0 and "did not match the approved file" in guest.stdout
                assert "Native load result:" not in guest.stdout
        finally:
            if host.poll() is None:
                host.terminate()


def main():
    binary = Path(sys.argv[1]).resolve()
    src = HERE.parent / "emulator/src"
    with tempfile.TemporaryDirectory(prefix="cara-nearby-") as temp:
        folder = Path(temp)
        padding = 25 * 1024 * 1024 if "--large" in sys.argv[2:] else 0
        child = make_child(padding)
        compact = child[:19200] + child[19200+padding:]
        (folder / "synthetic-bytes.inc").write_text(",".join(map(str, compact)))
        subprocess.run(["clang++", "-std=c++20", "-fobjc-arc", "-O2",
                        f"-DCARA_TEST_PADDING={padding}", "-DCARA_APPLE_NEARBY_PLAY=1", "-I", src, "-I", folder,
                        HERE / "dlp_nearby_host.mm", src / "network/relay_client_apple.mm",
                        "-framework", "Foundation", "-framework", "Security",
                        "-framework", "MultipeerConnectivity", "-lz", "-o", folder / "host"],
                       check=True)
        check(folder, binary, "0" * 64, False)
        check(folder, binary, hashlib.sha256(child).hexdigest(), True)
        print("PASS local mismatch rejection, child launch, acknowledgement and cleanup")


if __name__ == "__main__":
    main()
