"""Bounded postexit decline evidence; observations are not GPU/call timings."""
from pathlib import Path
import csv,io
META='schema,capacity,rows,observation_attempts,retained_observations,unretained_observations,owner_refusals,invalid_inputs,capacity_overflow,counter_overflow,unknown_owner'.split(',')
FIELDS='reason,flags,source_begin,source_end,first_color_begin,first_color_end,first_depth_begin,first_depth_end,slot,requested_begin,requested_end,lookup,found_begin,found_end,native_proof,materialized,count'.split(',')
def read_declines(path):
 p=Path(path);assert 0<p.stat().st_size<=65536;raw=p.read_bytes();assert len(raw)<=65536 and raw.endswith(b'\n');lines=raw.decode('ascii').splitlines();assert 3<=len(lines)<=67
 def uint(x):
  assert x and len(x)<=20 and x.isascii() and x.isdecimal() and (x=='0' or not x.startswith('0'));v=int(x);assert v<2**64;return v
 assert lines[0]==','.join(META);values=list(map(uint,lines[1].split(',')));assert len(values)==len(META);meta=dict(zip(META,values))
 assert meta['schema']==1 and meta['capacity']==64 and meta['rows']<=64
 for k in META[5:]:assert meta[k]==0,(k,meta[k])
 reader=csv.DictReader(io.StringIO('\n'.join(lines[2:])));assert reader.fieldnames==FIELDS;rows=[];keys=set()
 for row in reader:
  assert set(row)==set(FIELDS);d={k:uint(v) for k,v in row.items()};key=tuple(d[k] for k in FIELDS[:-1]);assert key not in keys;keys.add(key)
  assert d['count']>0 and d['reason'] in (1,2,3) and (d['flags']&~1)==0x2000 and d['source_begin']<d['source_end']<2**32
  for begin,end in [('first_color_begin','first_color_end'),('first_depth_begin','first_depth_end')]:assert d[begin]==d[end]==0 or 0<=d[begin]<d[end]<2**32
  if d['reason'] in (1,2):
   assert d['slot']==3 and all(d[k]==0 for k in ['requested_begin','requested_end','lookup','found_begin','found_end','native_proof','materialized'])
  else:
   assert d['slot'] in (0,1,2) and d['requested_begin']<d['requested_end']<2**32 and d['lookup'] in (1,2,3,4) and d['materialized'] in (1,2)
   if d['lookup']==1:assert d['found_begin']==d['found_end']==d['native_proof']==0
   else:
    assert d['found_begin']<d['found_end']<2**32 and d['native_proof'] in (1,2)
    if d['lookup']==2:assert d['found_begin']==d['requested_begin']
    if d['lookup']==3:assert d['found_begin']<d['requested_begin']<d['found_end']
    if d['lookup']==4:assert d['found_begin']>d['requested_begin']
  rows.append(d)
 assert len(rows)==meta['rows'] and sum(d['count'] for d in rows)==meta['retained_observations']==meta['observation_attempts']
 return {'metadata':meta,'rows':rows,'record_rejection_observations':sum(x['count'] for x in rows if x['reason'] in (1,2)),'authority_slot0_observations':sum(x['count'] for x in rows if x['reason']==3 and x['slot']==0),'scope':'Per-bound scalar decline observations, not total rejected calls or timing; no active route/GPU proof.'}
