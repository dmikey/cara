"""Strict owner-bound diagnostic join. Elapsed host scopes are not GPU execution time."""
import re, math, json
from pathlib import Path
ENDS=(121,241,361,481,601,721)
FLOATS=('draw_ms','upload_ms','state_ms','attachment_ms','mailbox_ms','lock_ms','cv_ms','compose_ms','fence_ms','flush_ms','publish_ms')
COUNTS=('calls','cv_calls','timeouts','queued_sum','failures')
def read(text,pid,tid):
 if not isinstance(pid,int) or not isinstance(tid,int) or min(pid,tid)<=0 or len(text)>16*1024*1024:raise ValueError('owner/size')
 prefix=re.compile(r'^\s*[\d.]+\s+'+str(pid)+r'\s+'+str(tid)+r'\s+I CaraPerf:\s*(.*)$')
 fields=' '.join(k+r'=([0-9]+(?:\.[0-9]+)?)' for k in FLOATS)+' '+' '.join(k+r'=(\d+)' for k in COUNTS)
 detail=re.compile(r'boundary_tail end=(\d+) rank=(\d+) frame=(\d+) '+fields+r' done=1')
 old={};new={}
 for line in text.splitlines():
  m=prefix.fullmatch(line)
  if not m:continue
  body=m[1]
  if body.startswith('tail end='):
   m=re.fullmatch(r'tail end=(\d+) rank=(\d+) frame=(\d+) (.*)',body)
   if not m:raise ValueError('tail header')
   key=tuple(map(int,m.group(1,2)));frame=int(m[3]);values=dict(re.findall(r'(\w+)=([0-9.]+)',m[4]))
   if key in old or 'elapsed_ms' not in values:raise ValueError('duplicate/invalid original tail')
   old[key]={'frame':frame,**{k:float(v) for k,v in values.items()}}
  elif body.startswith('boundary_tail '):
   m=detail.fullmatch(body)
   if not m or len(line)>=1200:raise ValueError('malformed/truncated boundary')
   end,rank,frame=map(int,m.group(1,2,3));key=end,rank
   if key in new:raise ValueError('duplicate boundary')
   v=dict(zip(FLOATS+COUNTS,m.groups()[3:]));v={k:float(x) if k in FLOATS else int(x) for k,x in v.items()}
   if any(not math.isfinite(v[k]) or v[k]<0 or v[k]>150000 for k in FLOATS):raise ValueError('nonphysical span')
   if v['failures'] or v['timeouts']>v['cv_calls'] or v['cv_calls']>v['calls'] or v['queued_sum']>6*v['cv_calls']:raise ValueError('failure/queue bounds')
   parts=sum(v[k] for k in ('lock_ms','cv_ms','compose_ms','fence_ms','flush_ms','publish_ms'))
   if parts>v['mailbox_ms']+.025:raise ValueError('mailbox subset closure')
   new[key]={'end':end,'rank':rank,'frame':frame,**v}
 keys={(e,r) for e in ENDS for r in range(115,121)}
 if set(old)!=keys or set(new)!=keys:raise ValueError('incomplete owner-bound rows')
 joined=[]
 for key in sorted(keys):
  a,b=old[key],new[key]
  if a['frame']!=b['frame'] or not key[0]-119<=b['frame']<=key[0]:raise ValueError('refresh mismatch')
  joined.append({**a,**b})
 if not any(x['calls']>0 for x in joined):raise ValueError('no actual mailbox coverage')
 return {'passed':True,'pid':pid,'owner_tid':tid,'rows':joined,'scope':'36 selected slow diagnostic refreshes; nested host wall and CPU fields, not quiet gain/GPU time'}
if __name__=='__main__':
 import argparse
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('log');p.add_argument('--pid',type=int,required=True);p.add_argument('--tid',type=int,required=True);a=p.parse_args();print(json.dumps(read(Path(a.log).read_text(),a.pid,a.tid),indent=2))
