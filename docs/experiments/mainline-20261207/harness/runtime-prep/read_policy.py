"""Strict152-key postinit witness. No API timing or GPU-query reader."""
import csv,hashlib,io,json,re
from pathlib import Path
HEADER=['schema','inventory_sha256','jit','internal_scale','guest_clock','adaptive_guest_cpu','critical_completed_predecessors','critical_completed_writers','actual_draw_group_limit']
def read(path,inventory,expected,critical):
 p=Path(path);assert p.is_file()and not p.is_symlink()and 0<p.stat().st_size<=2**20
 raw=p.read_bytes();rows=list(csv.reader(io.StringIO(raw.decode('ascii'))))
 keys=json.loads(Path(inventory).read_text())['keys'];assert len(keys)==152 and len(set(keys))==152
 assert rows[0]==HEADER and len(rows[1])==9
 assert rows[1][1]==hashlib.sha256(Path(inventory).read_bytes()).hexdigest()
 actual={k:int(v)for k,v in zip(HEADER,rows[1])if k!='inventory_sha256'}
 assert actual==critical
 assert rows[2]==['key','post_init_state','raw_hex']and rows[-1]==['end','configured_snapshot_valid','1']
 values={}
 for row in rows[3:-1]:
  assert len(row)==3 and row[0]not in values
  if row[1]=='UNSET':assert row[2]=='';value=None
  else:
   assert row[1]=='SET'and re.fullmatch(r'(?:[0-9a-f]{2}){0,128}',row[2]);value=bytes.fromhex(row[2]).decode('ascii')
  values[row[0]]=value
 assert list(values)==keys and values==expected
 return {'passed':True,'actual_critical_policy':actual,'actual_postinit_policy':values,'csv_sha256':hashlib.sha256(raw).hexdigest(),'inventory_sha256':rows[1][1]}
