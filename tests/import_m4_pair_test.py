"""Synthetic Apple two-screen replay controls. No ROM, live device or user data."""
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import import_m4_pair as imp

TITLE = '0004000000123400'


def write(path, data):
    path.write_text(json.dumps(data))


def fixture(path, warm):
    path.mkdir()
    plan = dict(imp.PLAN, CARA_BENCHMARK_FRAMES='4', CARA_GLES_PARITY_START='3',
                CARA_TIMING_WINDOW_FRAMES='2', CARA_TEST_PRESS_A_FRAMES='3')
    write(path/'plan.json', plan)
    common = dict(cpu_backend='fastinterp', title_id=int(TITLE,16), guest_cpu_percent=100,
                  maximum_speed_percent=100, adaptive_guest_cpu=False)
    build = dict(engine_build_fingerprint='b'*64, engine_revision='a'*40)
    write(path/'runtime-status.json',dict(**common,**build,frame=4,thermal_state=0,
                                         physical_footprint_bytes=1000,host_physical_memory_bytes=2000))
    write(path/'benchmark-status.json',dict(**common,frames=4,target_frames=4,rom_filename='test',
        host_presentation_submissions=4,host_presentation_coalesced=0,result_code=0,paused_seconds=0,
        gpu_backend='native_gles3',internal_resolution_scale=1,paced=True,jit=False,
        software_renderer=False,new_3ds=False,presentation_mode='mono_left_top',factor_3d_percent=0))
    write(path/'audio-status.json',dict(muted=False))
    windows=[]
    for end in [2,4]:
        w = dict.fromkeys(imp.LEDGER,0)
        w.update(frames=2,end_frame=end,mean_ms=end-.5,guest_ticks=end,guest_pc=[end,0,0,0],
                 guest_core_ticks=[end,0,0,0],host_cpu_timing=True,guest_cpu_percent=100)
        for key in ('emulation_thread_cpu','process_cpu','gpu_wait','draw_submit','shader_compile'):
            w[key+'_ms_per_frame']=1.5
        windows.append(w)
    write(path/'frame-timing.json',dict(**common,**build,windows=windows,cpu_category_timing=False,
                                        uncapped=False,rom_filename='test'))
    (path/'emulator.log').write_text(f'Program ID: {TITLE}\nGL_RENDERER: Apple M4 GPU\n'
        'Cara iOS local pipeline cache enabled\n' +
        ('Cara iOS prewarm: 0 binary hits, 10 source links, 2300 us' if warm else ''))
    (path/'refresh-timing.csv').write_text('refresh,elapsed_ns\n1,1000000\n2,2000000\n3,3000000\n4,4000000\n')
    for frame, prefix in [(3,'parity-3-'),(4,'')]:
        stem=path/(prefix+'benchmark-frame')
        write(stem.with_suffix('.json'),dict(frame=frame,width=400,height=480,format='RGBA8',
                                              origin='bottom_left',gl_error=0))
        stem.with_suffix('.rgba').write_bytes(bytes(range(256))*3000)


class PairTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.cold, self.warm = (Path(tmp.name)/x for x in ('cold','warm'))
        fixture(self.cold,False)
        fixture(self.warm,True)

    def run_pair(self):
        return imp.pair(self.cold,self.warm,TITLE,'gameplay',3,True)

    def test_conflicting_button_scripts(self):
        for folder in (self.cold, self.warm):
            path = folder/'plan.json'
            write(path, dict(imp.read(path), CARA_TEST_BUTTON_SEGMENTS='1:4:button_a'))
        with self.assertRaisesRegex(ValueError, 'A segments ignored'):
            self.run_pair()
        for folder in (self.cold, self.warm):
            path = folder/'plan.json'
            write(path, dict(imp.read(path), CARA_TEST_PRESS_A_FRAMES=''))
        self.run_pair()
        for folder in (self.cold, self.warm):
            path = folder/'plan.json'
            write(path, dict(imp.read(path), CARA_TEST_BUTTON_SEGMENTS='1:4:button_start',
                             CARA_TEST_HOLD_START_FRAME='1'))
        with self.assertRaisesRegex(ValueError, 'Start segments ignored'):
            self.run_pair()

    def test_segment(self):
        cold, warm = self.run_pair()
        self.assertEqual([cold['cache'],warm['cache']],['cold','warm'])
        self.assertEqual(warm['prewarm_ms'],2.3)
        self.assertEqual(warm['wall_ms'],3.5)
        self.assertEqual(warm['pacing']['worst_offset'],1)
        self.assertEqual(warm['shader_ms'],3)
        self.assertEqual(warm['top'],'matched pair')
        self.assertEqual(warm['gameplay'],'pass')
        self.assertIsNone(warm['gpu_ms'])
        self.assertIsNone(warm['peak_mib'])

    def test_startup_never_implies_gameplay(self):
        row=imp.pair(self.cold,self.warm,TITLE,'startup',1,False)[0]
        self.assertEqual(row['gameplay'],'untested')
        with self.assertRaises(ValueError):
            imp.pair(self.cold,self.warm,TITLE,'gameplay',3,False)

    def test_ledger_mismatch_keeps_only_diagnostics(self):
        path=self.warm/'frame-timing.json'
        data=imp.read(path)
        data['windows'][0]['pica_draw_requests']+=1
        write(path,data)
        for row in self.run_pair():
            self.assertFalse(row['matched_workload'])
            self.assertEqual(row['mismatched_window_ends'], {'pica_draw_requests': [2]})
            self.assertEqual(row['identical_lcd_frames'], {'top': [3, 4], 'bottom': [3, 4]})
            self.assertEqual(row['gameplay'],'unverified')
            self.assertEqual(row['top'],'unverified')

    def test_top_bottom_and_padding(self):
        for name,pos,failed in (('parity-3-',160,'bottom'),('',384000,'top'),('',0,None)):
            with self.subTest(bad=failed):
                image=self.warm/(name+'benchmark-frame.rgba')
                data=image.read_bytes()
                image.write_bytes(data[:pos]+bytes([data[pos]^1])+data[pos+1:])
                row=self.run_pair()[0]
                image.write_bytes(data)
                for side in ('top','bottom'):
                    self.assertEqual(row[side],'unverified' if side==failed else 'matched pair')
                if failed:
                    self.assertEqual(row['gameplay'],'unverified')

    def test_wrong_input_or_build_or_frame(self):
        for name,key,value in [('plan','CARA_TEST_PRESS_A_FRAMES','2'),
                               ('runtime-status','engine_build_fingerprint','c'*64),
                               ('benchmark-status','title_id',1),('benchmark-frame','frame',3),
                               ('parity-3-benchmark-frame','gl_error',123)]:
            with self.subTest(name=name):
                path=self.warm/(name+'.json')
                old=imp.read(path)
                write(path,{**old,key:value})
                with self.assertRaises(ValueError):
                    self.run_pair()
                write(path,old)

    def test_uniform_panels_do_not_prove_play(self):
        for path in (self.cold, self.warm):
            for image in path.glob('*.rgba'):
                image.write_bytes(bytes(768000))
        row = self.run_pair()[0]
        self.assertEqual(row['uniform_panels']['bottom'], [3, 4])
        self.assertEqual(row['gameplay'], 'unverified')
        self.assertEqual(row['bottom'], 'unverified')

    def test_duplicate_refresh(self):
        path=self.cold/'refresh-timing.csv'
        path.write_text(path.read_text().replace('2,2000000','1,2000000'))
        with self.assertRaises(ValueError):
            self.run_pair()

    def test_checkpoint_cache(self):
        entry = 'GL_RENDERER: Apple M4 GPU\nCara iOS prewarm: 0 binary hits, 7 source links, 1200 us\n'
        log = 'Cara iOS local pipeline cache enabled\n'+entry
        self.assertEqual(imp.cache_info(log+entry,'warm',True), (7,2.4))
        with self.assertRaises(ValueError):
            imp.cache_info(log+entry,'warm')
        with self.assertRaises(ValueError):
            imp.cache_info(log+entry.replace('7 source','8 source'),'warm',True)

    def test_wrong_cache(self):
        with self.assertRaises(ValueError):
            imp.pair(self.warm,self.cold,TITLE,'startup',1,False)


if __name__ == '__main__':
    unittest.main()
