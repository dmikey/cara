"""Bounded post-exit geometry reader; no timing/performance inference."""
from pathlib import Path
import csv,io,json
HEADER='source,destination,input_width,input_height,output_width,output_height,flags,address_override,pending,recorded,copy_batch,color_import,scale,color_begin,color_end,color_generation_valid,rgba_layout,layout_begin,layout_end,layout_width,layout_height,layout_tiled,depth_begin,depth_end,count'.split(',')
def read_geometry(path):
 p=Path(path);assert 0<p.stat().st_size<=128*1024
 raw=p.read_bytes();assert len(raw)<=128*1024 and raw.endswith(b'\n');lines=raw.decode('ascii').splitlines();assert 4<=len(lines)<=259
 assert lines[0]=='schema,total,overflow,invalid,rows'
 def uint(s):
  assert s and len(s)<=20 and s.isascii() and s.isdecimal() and (s=='0' or not s.startswith('0'));v=int(s);assert v<2**64;return v
 meta=list(map(uint,lines[1].split(',')));assert len(meta)==5 and meta[0]==1 and meta[2:4]==[0,0] and 0<meta[4]<=256
 reader=csv.DictReader(io.StringIO('\n'.join(lines[2:])));assert reader.fieldnames==HEADER
 rows=[];keys=set()
 for row in reader:
  assert set(row)==set(HEADER) and None not in row;d={k:uint(v) for k,v in row.items()};key=tuple(d[k] for k in HEADER[:-1]);assert key not in keys;keys.add(key)
  for k in ('address_override','pending','recorded','copy_batch','color_import','color_generation_valid','rgba_layout','layout_tiled'):assert d[k] in (0,1)
  assert d['count']>0 and d['scale']==1 and d['pending']==d['recorded']
  for k in ('source','destination','flags','color_begin','color_end','layout_begin','layout_end','depth_begin','depth_end'):assert d[k]<2**32
  for k in ('input_width','input_height','output_width','output_height','layout_width','layout_height'):assert d[k]<=65535
  if d['pending']:
   assert d['color_begin']<d['color_end'] and d['color_generation_valid']==1
  if not d['pending']:
   assert all(d[k]==0 for k in HEADER[13:24])
  if not d['rgba_layout']:
   assert all(d[k]==0 for k in ('layout_begin','layout_end','layout_width','layout_height','layout_tiled'))
  assert (d['depth_begin']==d['depth_end']==0) or d['depth_begin']<d['depth_end']
  if d['rgba_layout']:assert d['layout_begin']==d['color_begin'] and d['layout_end']==d['color_end'] and d['layout_width']*d['layout_height']*4==d['layout_end']-d['layout_begin']
  rows.append(d)
 assert len(rows)==meta[4] and sum(x['count'] for x in rows)==meta[1]==34786
 assert sum(x['count'] for x in rows if x['pending'])==16844
 flags={}
 for d in rows:
  if d['pending']:
   key=hex(d['flags']);flags[key]=flags.get(key,0)+d['count']
 return {'passed':True,'total':meta[1],'pending_draw_displays':16844,'distinct_geometry':len(rows),'pending_flags':flags,'rows':rows,'scope':'actual geometry incidence only; no authority exactslot or safe-composite eligibility proof/no performance claim'}
