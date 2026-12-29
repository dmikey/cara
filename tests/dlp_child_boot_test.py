#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate two non-retail NCCH fixtures for the DLP reboot IPC witness."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from apple_cia_launch_test import BASE_TITLE, executable


def main():
    witness = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(prefix="dlp-child-", dir=sys.argv[2]) as folder:
        work = Path(folder)
        parent, child = work / "parent.cxi", work / "child.cxi"
        image = bytearray(executable(0))
        # Replace the intentional break with an idle branch.
        struct.pack_into("<I", image, 0xc00, 0xeafffffe)
        parent.write_bytes(image)
        for offset in (0x108, 0x118, 0x400):
            struct.pack_into("<Q", image, offset, BASE_TITLE | (1 << 32))
        child.write_bytes(image)
        subprocess.run([witness, parent, child, work / "user"], check=True, timeout=45)


if __name__ == "__main__":
    main()
