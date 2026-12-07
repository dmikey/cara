"""SYNTHETIC witness parser guards only. Never actual admission evidence."""
from pathlib import Path
import tempfile,unittest,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from read_joint_display import read_joint,FIELDS
class Parser(unittest.TestCase):
 def text(self,**changes):
  d=dict(schema=1,enabled=1,invalid=0,candidates=34786,shape_reject=29099,record_reject=5000,authority_reject=587,materialized_reject=20,committed=100,logical_draw_records=200,legacy_validation_writes=400,output_bytes=15360000);d.update(changes)
  return ','.join(FIELDS)+'\n'+','.join(str(d[k]) for k in FIELDS)+'\n'
 def read(self,text):
  with tempfile.TemporaryDirectory(prefix='cara-SYNTHETIC-joint-') as folder:
   p=Path(folder)/'witness.csv';p.write_text(text);return read_joint(p)
 def bad(self,text):
  with self.assertRaises((AssertionError,ValueError,TypeError)):self.read(text)
 def test_positive(self):self.assertEqual(self.read(self.text())['committed'],100)
 def test_bad_metadata_and_closure(self):
  for k,v in [('schema',2),('enabled',0),('invalid',1),('candidates',34787),('shape_reject',29100),('materialized_reject',588),('logical_draw_records',0),('legacy_validation_writes',199),('output_bytes',15360001)]:
   with self.subTest(k=k):self.bad(self.text(**{k:v}))
 def test_zero_and_excess_admission(self):
  self.bad(self.text(committed=0,shape_reject=29199,logical_draw_records=0,legacy_validation_writes=0,output_bytes=0))
  self.bad(self.text(committed=5688,shape_reject=23511,logical_draw_records=5688,legacy_validation_writes=5688,output_bytes=5688*153600))
 def test_schema_size_uint_and_truncation(self):
  for text in [self.text().rstrip('\n'),self.text().replace('15360000','NaN'),self.text().replace('15360000','1'*21),self.text().replace('schema,enabled','enabled,schema'),'x'*4097,self.text()+self.text().splitlines()[1]+'\n']:
   with self.subTest(text=text[:20]):self.bad(text)
if __name__=='__main__':unittest.main()
