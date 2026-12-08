"""Small postexit actual mechanism witness, not a speed estimator."""
from pathlib import Path
import csv,io
FIELDS='schema,enabled,invalid,candidates,shape_reject,record_reject,authority_reject,materialized_reject,committed,logical_draw_records,legacy_validation_writes,output_bytes'.split(',')
def read_joint(path):
 p=Path(path);assert 0<p.stat().st_size<=4096;raw=p.read_bytes();assert len(raw)<=4096 and raw.endswith(b'\n')
 reader=csv.DictReader(io.StringIO(raw.decode('ascii')));assert reader.fieldnames==FIELDS;rows=list(reader);assert len(rows)==1 and set(rows[0])==set(FIELDS)
 def uint(x):
  assert x and len(x)<=20 and x.isascii() and x.isdecimal() and (x=='0' or not x.startswith('0'));v=int(x);assert v<2**64;return v
 d={k:uint(v) for k,v in rows[0].items()};assert d['schema']==d['enabled']==1 and d['invalid']==0 and d['candidates']==34786
 assert d['shape_reject']+d['record_reject']+d['authority_reject']+d['committed']==34786
 assert d['materialized_reject']<=d['authority_reject']
 assert 0<d['committed']<=5687,'NO_EXACT_JOINT_ADMISSION_CLOSE_NO_PERFORMANCE_RETRY'
 assert d['committed']<=d['logical_draw_records']<=64*d['committed']
 assert d['logical_draw_records']<=d['legacy_validation_writes']<=2*d['logical_draw_records']
 assert d['output_bytes']==240*320*2*d['committed']
 return d
