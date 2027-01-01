"""Exercise the frontend's actual refresh and profiling flag expressions."""
from pathlib import Path
import subprocess
import tempfile
import unittest

SOURCE = (Path(__file__).resolve().parents[1] / 'emulator/src/ios/main.mm').read_text()


class RefreshModeTest(unittest.TestCase):
    def test_modes(self):
        def snippet(begin, end):
            start = SOURCE.index(begin)
            return SOURCE[start:SOURCE.index(end, start)]

        mode = snippet('const char* refreshMode =', '#ifdef CARA_IOS_GLES')
        counters = snippet('const bool capture_refresh_timing =', 's.init_clock =')
        code = r"""
#include <cassert>
#include <cstdlib>
#include <cstring>
namespace Common::FrameTiming { struct { bool enabled; } counters; }
int main() {
    const char* keys[] = {"CARA_BENCHMARK_FRAMES", "CARA_REFRESH_TIMING", "CARA_FRAME_TIMING"};
    for (unsigned mask=0;mask<8;mask++) {
        for (unsigned i=0;i<3;i++) {
            if (mask & (1u<<i)) setenv(keys[i],"1",1);
            else unsetenv(keys[i]);
        }
        for (int option=-1;option<=1;option++) {
            if (option<0) unsetenv("CARA_REFRESH_ONLY");
            else setenv("CARA_REFRESH_ONLY",option?"1":"0",1);
            unsigned target_frames=mask&1;
""" + mode + counters + r"""
            assert(refreshOnly == (mask==1 && option==1));
            assert(capture_refresh_timing == (target_frames && (refreshOnly || (mask&2))));
            assert(Common::FrameTiming::counters.enabled == bool((mask&4) || ((mask&3)==3)));
        }
    }
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "modes"
            subprocess.run(["c++", "-std=c++17", "-x", "c++", "-", "-o", exe],
                           input=code, text=True, check=True)
            subprocess.run([exe], check=True)


if __name__ == '__main__':
    unittest.main()
