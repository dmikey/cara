"""Strict join of a bounded GLES copy census to actual parent transfer requests.
These nested host spans do not measure GPU execution or a quiet speed gain.
"""
import json,math,collections
from pathlib import Path
MAX=(1<<64)-1

def integer(x,limit=MAX):
 if type(x) is not int or not 0<=x<=limit:raise ValueError('unsigned integer')
 return x

def load(path):
 b=Path(path).read_bytes()
 if len(b)>4*1024*1024:raise ValueError('size cap')
 def pairs(items):
  r={}
  for k,v in items:
   if k in r:raise ValueError('duplicate JSON key')
   r[k]=v
  return r
 return json.loads(b,object_pairs_hook=pairs,parse_constant=lambda v:(_ for _ in ()).throw(ValueError('nonfinite')))

def fields(d,keys):
 if type(d) is not dict or set(d)!=set(keys.split()):raise ValueError('schema fields')

def image(i):
 fields(i,'registered custom rgba8 color name width height scale max_level address bytes host host_available last_host')
 for k,v in i.items():integer(v,(1 if k in ['registered','custom','rgba8','color'] else MAX))
 for k in ['name','width','height','scale','max_level']:integer(i[k],(1<<32)-1)

def reject(s,a,d,b):
 if not(s['registered'] and d['registered'] and not s['custom'] and not d['custom'] and s['rgba8'] and d['rgba8'] and s['color'] and d['color']):return 1
 if not(s['name'] and d['name'] and s['name']!=d['name'] and s['scale']==d['scale']==1 and s['max_level']==d['max_level']==0):return 2
 def bounds(r,i):return 0<=r[0]<r[2]<=i['width']<=0x7fffffff and 0<=r[1]<r[3]<=i['height']<=0x7fffffff
 if not(bounds(a,s) and bounds(b,d)):return 3
 if a[2]-a[0]!=b[2]-b[0] or a[3]-a[1]!=b[3]-b[1]:return 4
 def apart(x,n,y,m):return 0<n<=MAX-x and 0<m<=MAX-y and (x+n<=y or y+m<=x)
 if not apart(s['address'],s['bytes'],d['address'],d['bytes']):return 5
 if not(s['host'] and d['host'] and s['host_available']>=s['bytes'] and d['host_available']>=d['bytes'] and apart(s['host'],s['bytes'],d['host'],d['bytes']) and s['last_host']==s['host']+s['bytes']-1 and d['last_host']==d['host']+d['bytes']-1):return 6
 return 0

def read(census,parent,pid,tid):
 integer(pid);integer(tid)
 if not pid or not tid:raise ValueError('owner')
 fields(census,'schema pid tid api version requested calls eligible applied dropped failures records done')
 if census['schema']!=1 or census['pid']!=pid or census['tid']!=tid or census['done'] is not True:raise ValueError('identity/header')
 for k in ['pid','tid','api','requested','calls','eligible','applied','dropped','failures']:integer(census[k])
 if census['requested']>1 or census['api']>3 or census['dropped'] or census['failures']:raise ValueError('failed capability/recording')
 if type(census['version']) is not str or len(census['version'])>255 or not census['version'].startswith('OpenGL ES '):raise ValueError('actual context version')
 if parent.get('schema')!=1 or parent.get('complete')!=1 or parent.get('start_frame')!=241 or parent.get('duration_vblanks')!=4 or parent.get('dropped_request_details')!=0:raise ValueError('parent header/completion')
 requests=parent['records'];rows=census['records']
 if not 0<len(rows)==census['calls']<=256 or not 0<len(requests)==parent['requests']<=256:raise ValueError('record closure')
 if sum(parent['reasons'].values())!=len(requests) or parent['reasons'].get('unknown')!=0:raise ValueError('reason closure')
 parents={}
 for r in requests:
  seq=integer(r['sequence']);frame=integer(r['frame'])
  if seq in parents or not 241<=frame<=244:raise ValueError('parent identity')
  parents[seq]=r
  if r['download_details_dropped'] or r['dirty_flush_details_dropped']:raise ValueError('parent detail loss')
  for p in r['phases'].values():
   fields(p,'wall_ns thread_cpu_ns calls clock_failures')
   for k,v in p.items():integer(v)
   if p['clock_failures']:raise ValueError('parent clock failure')
 if set(parents)!=set(range(1,len(parents)+1)):raise ValueError('parent sequence coverage')
 eligible=applied=0;offsets=set();main=collections.Counter();formats=collections.Counter();total_driver=0;qualified_driver=0
 for row in rows:
  fields(row,'parent parent_frame video_frame phase reject api source_format destination_format source destination source_rect destination_rect total_wall_ns total_cpu_ns total_failures driver_wall_ns driver_cpu_ns driver_calls driver_failures')
  for k,v in row.items():
   if k not in ['source','destination','source_rect','destination_rect']:integer(v)
  p=parents.get(row['parent'])
  if not p or row['parent_frame']!=p['frame'] or row['phase']>11:raise ValueError('parent join')
  offsets.add(row['video_frame']-row['parent_frame'])
  s,d=row['source'],row['destination'];image(s);image(d)
  if s['rgba8']!=int(row['source_format']==0) or d['rgba8']!=int(row['destination_format']==0):raise ValueError('format contradiction')
  a,b=row['source_rect'],row['destination_rect']
  for r in [a,b]:
   if type(r) is not list or len(r)!=4:raise ValueError('rect schema')
   for x in r:integer(x,0xffffffff)
  expected=reject(s,a,d,b)
  if row['reject']!=expected or row['api'] not in (0,census['api']):raise ValueError('admission/API contradiction')
  eligible+=int(expected==0 and census['api']>0);applied+=int(row['api']>0)
  if row['api'] and (expected or not census['requested']):raise ValueError('unsafe activation')
  if row['driver_calls']!=1 or row['total_failures'] or row['driver_failures']:raise ValueError('driver/clock closure')
  if not 0<row['driver_wall_ns']<=row['total_wall_ns']<=150000000000:raise ValueError('wall bounds')
  if row['driver_cpu_ns']>row['driver_wall_ns']+100000 or row['total_cpu_ns']>row['total_wall_ns']+100000:raise ValueError('CPU bounds')
  total_driver+=row['driver_wall_ns']
  if not expected and census['api']:qualified_driver+=row['driver_wall_ns']
  formats[(row['source_format'],row['destination_format'],row['phase'],expected)]+=1
  if row['phase']==4:
   main[row['parent']]+=1
   if p['reason']!='accelerated':raise ValueError('unexpected main transfer')
   for name,i,fmt in [('source',s,row['source_format']),('destination',d,row['destination_format'])]:
    old=p[name+'_surface']
    if not old['valid'] or any(old[k]!=i[q] for k,q in [('address','address'),('size','bytes'),('width','width'),('height','height'),('scale','scale')]) or old['format']!=fmt:raise ValueError('surface identity')
   if not expected and (a[2]-a[0])*(a[3]-a[1])*4!=p['aligned_size']:raise ValueError('exact RGBA byte coverage')
 if len(offsets)!=1 or not offsets.issubset({-1,0,1}):raise ValueError('frame clock reconciliation')
 for seq,r in parents.items():
  if r['reason']=='accelerated' and main[seq]!=1:raise ValueError('missing/duplicate main copy')
 if census['eligible']!=eligible or census['applied']!=applied:raise ValueError('coverage count closure')
 return {'passed':True,'pid':pid,'tid':tid,'actual_api':census['api'],'version':census['version'],'requests':len(requests),'surface_blits':len(rows),'eligible':eligible,'applied':applied,'video_minus_parent_frame':next(iter(offsets)),'driver_host_ms':total_driver/1e6,'eligible_driver_host_ms':qualified_driver/1e6,'formats_phase_rejection':[{'source_format':a,'destination_format':b,'phase':c,'reject':d,'calls':n} for (a,b,c,d),n in sorted(formats.items())],'scope':'four observed request frames; nested host blocking, not GPU execution, missing-scene coverage or quiet performance'}
if __name__=='__main__':
 import argparse
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('census');p.add_argument('requests');p.add_argument('--pid',type=int,required=True);p.add_argument('--tid',type=int,required=True);a=p.parse_args();print(json.dumps(read(load(a.census),load(a.requests),a.pid,a.tid),indent=2))
