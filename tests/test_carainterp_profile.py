import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest

from tools.carainterp_profile import LIMIT, update


class ProfileTests(unittest.TestCase):
    def setUp(self):
        tmp = TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.block = dict(pc=0x1000, end_pc=0x1004, thumb=False, executions=20,
                          opcodes=[1], source_bytes=[1, 2, 3, 4])
        self.data = dict(source_fingerprint='build', cores=[
            dict(core=i, resident_executions=20, blocks=[self.block] if not i else [],
                 alu_pairs_enabled=False, decoded_inst_bytes=20) for i in range(4)])

    def run_profile(self, game='game-v1', engine='rev', hardware='M1', learn=True):
        return update(self.root, self.data, game, engine, hardware, learn)

    def test_reuse_and_decay(self):
        self.assertEqual(self.run_profile()['matches'], 0)
        path, = self.root.iterdir()
        first = path.read_bytes()
        self.assertEqual(self.run_profile(learn=False)['reused'], 20)
        self.assertEqual(path.read_bytes(), first)
        self.run_profile()
        record = json.loads(path.read_bytes())
        self.assertEqual(list(record['heat'].values()), [30])
        self.assertEqual(set(record), {'schema', 'identity', 'heat', 'check'})
        self.assertNotIn('game-v1', path.read_text())

    def test_identity(self):
        self.run_profile()
        for changed in [dict(game='v2'), dict(engine='new'), dict(hardware='M4')]:
            self.assertEqual(self.run_profile(**changed, learn=False)['prior'], 0)
        self.data['cores'][0]['alu_pairs_enabled'] = True
        self.assertEqual(self.run_profile(learn=False)['prior'], 0)
        self.data['cores'][0]['alu_pairs_enabled'] = False
        self.data['source_fingerprint'] = 'other'
        self.assertEqual(self.run_profile(learn=False)['prior'], 0)

    def test_code_identity(self):
        self.run_profile()
        for key, value in [('thumb', True), ('opcodes', [2]), ('source_bytes', [2]*4),
                           ('source_bytes', [1]), ('pc', 0x1002)]:
            original = self.block[key]
            self.block[key] = value
            self.assertEqual(self.run_profile(learn=False)['matches'], 0)
            self.block[key] = original

    def test_invalid_cache_and_atomic_recovery(self):
        self.run_profile()
        path, = self.root.iterdir()
        for bad in [b'{', b'0' * 70000, b'[]', path.read_bytes().replace(b': 20', b': 30')]:
            path.write_bytes(bad)
            self.assertEqual(self.run_profile()['prior'], 0)
            self.assertEqual(self.run_profile(learn=False)['matches'], 1)

    def test_bounded_storage(self):
        for i in range(3):
            self.data['cores'][0].update(resident_executions=128*20, blocks=[
                dict(self.block, pc=j*4, end_pc=j*4+4)
                for j in range(i*128, (i+1)*128)])
            self.run_profile()
        self.assertEqual(self.run_profile(learn=False)['prior'], LIMIT)


if __name__ == '__main__':
    unittest.main()
