import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import game_evidence as ge


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.db = json.loads(ge.DB.read_bytes())
        self.base = dict(self.db['0004000000030800'][0], cache='cold', control='1'*64)

    def test_screen_and_cache_boundaries(self):
        newer = dict(self.base,revision='12345678',wall_ms=self.base['wall_ms']*2,top='fail')
        self.base['top'] = 'pass'
        self.assertEqual(ge.compare(self.base,newer)['review'],['top','mean'])
        for key, value in dict(hardware='M4', cache='warm', control=None, first=99, scene='lab',
                               renderer='Metal', cpu='FastInterp', clock=80).items():
            self.assertIsNone(ge.compare(self.base,dict(newer, **{key:value})))

    def test_duplicate(self):
        db = {}
        ge.add(db,'title',self.base)
        ge.add(db,'title',self.base.copy())
        self.assertEqual(len(db['title']),1)

    def test_tails(self):
        p = ge.timing([1,10,3,2])
        self.assertEqual((p['p50'],p['p99'],p['worst_offset']), (2,10,1))
        for bad in ([],[float('nan')],[-1],[True]):
            with self.assertRaises(ValueError):
                ge.timing(bad)

    def test_qualification(self):
        for title, history in self.db.items():
            self.assertRegex(title,r'^00040000[0-9A-F]{8}$')
            for row in history:
                if row['recommendation']:
                    self.assertEqual(row['top'], 'matched control')
                    self.assertEqual(row['bottom'], 'matched control')
                    self.assertEqual(row['checkpoints'],[600,960])
                self.assertNotIn('/',json.dumps(row))

if __name__ == '__main__':
    unittest.main()
