#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Run two isolated Apple Nearby service witnesses using a generated ARM guest."""

import argparse
import json
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("witness", type=Path)
    parser.add_argument("scratch", type=Path)
    args = parser.parse_args()
    directory = Path(tempfile.mkdtemp(prefix="nearby-uds-", dir=args.scratch)).resolve()
    print(f"Evidence in {directory}", flush=True)
    guest = directory / "guest.elf"
    generator = Path(__file__).with_name("make_uds_test_elf.py")
    subprocess.run([sys.executable, "-B", generator, guest], check=True)
    code = f"{secrets.randbelow(10**12):012}"
    peers = {}
    try:
        for role in ("host", "join"):
            with (directory / f"{role}.log").open("wb") as output:
                peer = subprocess.Popen(
                    [args.witness.resolve(), guest, directory / role, "--nearby"],
                    stdin=subprocess.PIPE, stdout=output, stderr=subprocess.STDOUT,
                )
            peers[role] = peer
            with peer.stdin as pipe:
                config = dict(room=code, password="", role=role)
                pipe.write((json.dumps(config) + "\n").encode())
        for role, peer in peers.items():
            status = peer.wait(timeout=65)
            if status:
                raise SystemExit(f"{role} failed ({status}), see {directory / (role + '.log')}")
        print("PASS two nearby UDS peers joined, exchanged payloads and disconnected")
    finally:
        for peer in peers.values():
            if peer.poll() is None:
                peer.kill()
            peer.wait()


if __name__ == "__main__":
    main()
