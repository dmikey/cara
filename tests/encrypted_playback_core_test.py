#!/usr/bin/env python3
"""Fresh private sysdata for every initialization-policy case; authored data only."""
import pathlib
import subprocess
import sys
import tempfile

MODES = ('defaults', 'normal', 'xy', 'x', 'y', 'common', 'common-only',
         'invalid', 'ncch-normal', 'ncch-x', 'early-normal', 'containers')
with tempfile.TemporaryDirectory(prefix='cara-encrypted-playback-') as temporary:
    for mode in MODES:
        subprocess.run([sys.argv[1], str(pathlib.Path(temporary) / mode), mode],
                       check=True, timeout=20)
