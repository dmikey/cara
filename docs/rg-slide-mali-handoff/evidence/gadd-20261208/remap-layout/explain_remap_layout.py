from pathlib import Path
import json,sys
p=Path(__file__).resolve().parent/sys.argv[1]
d=json.loads((p/'remap-layout.json').read_text())
report=[]
for r in d['remaps']:
 a,b,q=r['a'],r['b'],r['query'];start,end,origin,entry,ownstart,ownend,actual,valid=r['extra']
 assert a[8] in [0,1] and b[8] in [0,1]
 bpp=4 if a[8]==0 else 3
 rejected=[]
 if q[1]<a[1]:rejected.append('query starts before source')
 if q[2]>a[2]:rejected.append('query extends beyond source')
 if q[8]!=a[8]:rejected.append('pixel format differs')
 if q[10]!=a[10]:rejected.append('tiling differs')
 if q[1]>=a[1]:
  offset=q[1]-a[1]
  if offset%(bpp*(64 if a[10] else 1)):rejected.append('pixel/tile offset alignment')
  if q[6]!=a[6] and q[5]>(8 if a[10] else 1):rejected.append('multirow stride differs')
  if a[6]:
   begin_pixel=offset//bpp
   x0=(begin_pixel%(a[6]*(8 if a[10] else 1)))//(8 if a[10] else 1)
   if x0+q[4]>a[6]:rejected.append('subrectangle right exceeds source stride')
 assert bool(actual)==(not rejected),(r,rejected)
 report.append({'source_creation':a[0],'destination_creation':b[0],'source_layout':a,'destination_layout':b,'query':q,'first_frame':r['first_frame'],'last_frame':r['last_frame'],'calls':r['calls'],'bytes':r['bytes'],'last_owner_origin':origin,'last_owner_vs_entry':entry-1,'source_valid':bool(valid),'subrect_rejections':rejected})
(p/'REMAP-EXPLANATION.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
