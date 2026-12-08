"""Clearly SYNTHETIC parser safety cases, never gameplay/performance evidence."""
from pathlib import Path
import tempfile,unittest,sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from read_display_geometry import read_geometry,HEADER
class Parser(unittest.TestCase):
 def text(self):
  a=dict.fromkeys(HEADER,0);a.update(source=0x18000000,destination=0x18100000,input_width=64,input_height=64,output_width=64,output_height=64,flags=4096,pending=1,recorded=1,scale=1,color_begin=0x18000000,color_end=0x18004000,color_generation_valid=1,rgba_layout=1,layout_begin=0x18000000,layout_end=0x18004000,layout_width=64,layout_height=64,layout_tiled=1,depth_begin=0x18200000,depth_end=0x18204000,count=16844)
  b=dict.fromkeys(HEADER,0);b.update(source=0x18300000,destination=0x18400000,input_width=64,input_height=64,output_width=64,output_height=64,scale=1,count=17942)
  return 'schema,total,overflow,invalid,rows\n1,34786,0,0,2\n'+','.join(HEADER)+'\n'+'\n'.join(','.join(str(d[k]) for k in HEADER) for d in [a,b])+'\n'
 def read(self,t):
  with tempfile.TemporaryDirectory(prefix='cara-SYNTHETIC-geometry-') as td:
   p=Path(td)/'synthetic.csv';p.write_text(t);return read_geometry(p)
 def bad(self,t):
  with self.assertRaises((AssertionError,ValueError,UnicodeError,TypeError)):self.read(t)
 def test_synthetic_valid(self):self.assertEqual(self.read(self.text())['pending_flags'],{'0x1000':16844})
 def test_overflow(self):self.bad(self.text().replace('1,34786,0,0,2','1,34786,1,0,2'))
 def test_invalid(self):self.bad(self.text().replace('1,34786,0,0,2','1,34786,0,1,2'))
 def test_metadata_count(self):self.bad(self.text().replace('1,34786,0,0,2','1,34786,0,0,1'))
 def test_duplicate(self):
  t=self.text().splitlines();t[4]=t[3];self.bad('\n'.join(t)+'\n')
 def test_total(self):self.bad(self.text().replace('17942','17941'))
 def test_missing_pending(self):self.bad(self.text().replace('16844','16843').replace('17942','17943'))
 def test_schema(self):
  self.bad(self.text().replace('schema,total','schema,totals'));self.bad(self.text().rstrip('\n'))
 def test_header(self):self.bad(self.text().replace('source,destination','destination,source'))
 def test_oversize(self):self.bad('x'*131073)
 def test_nonuint(self):
  self.bad(self.text().replace('34786','3.4786e4'));self.bad(self.text().replace('34786','1'*21))
 def test_bad_layout(self):
  t=self.text().splitlines();v=t[3].split(',');v[19]='63';t[3]=','.join(v);self.bad('\n'.join(t)+'\n')
if __name__=='__main__':unittest.main()
