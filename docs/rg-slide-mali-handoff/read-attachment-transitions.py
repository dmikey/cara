"""Read a bounded, complete renderer-owner attachment trace; spans include observer overhead."""
import argparse,collections,json
from pathlib import Path

def read_trace(path,owner):
    raw=Path(path).read_bytes()
    if len(raw)>4*1024*1024:raise ValueError('trace exceeds byte cap')
    def unique(pairs):
        d={}
        for k,v in pairs:
            if k in d:raise ValueError('duplicate JSON key')
            d[k]=v
        return d
    values=[json.loads(x,object_pairs_hook=unique) for x in raw.splitlines()]
    if len(values)<3:raise ValueError('empty/incomplete trace')
    h,footer=values[0],values[-1];rows=values[1:-1]
    if set(h)!={'schema','begin','end_exclusive','owner','count','surfaces','overflow','foreign','unknown','clock_failures'} or any(type(v)!=int for v in h.values()):raise ValueError('invalid header integer/schema')
    if set(footer)!={'complete','count'} or type(footer['complete'])!=bool or type(footer['count'])!=int:raise ValueError('invalid footer')
    if h['schema']!=1 or h['begin']!=120 or h['end_exclusive']!=240 or h['owner']!=owner:raise ValueError('wrong owner/protocol/bounds')
    if any(h[k]!=0 for k in ['overflow','foreign','unknown','clock_failures']):raise ValueError('failed trace accounting')
    if not 0<h['count']==len(rows)<=8192 or footer!={'complete':True,'count':len(rows)}:raise ValueError('missing completion/count')
    if not 0<h['surfaces']<=256:raise ValueError('surface table out of bounds')
    frames=collections.Counter();sites=collections.defaultdict(lambda:dict(calls=0,cpu_ns=0,wall_ns=0));edges=collections.Counter();last={};repeats=0
    for i,r in enumerate(rows):
        if r['seq']!=i or not 120<=r['frame']<240 or any(type(v)!=int or v<0 for k,v in r.items() if k!='site'):raise ValueError('invalid event integer/sequence/frame')
        if i and r['frame']<rows[i-1]['frame']:raise ValueError('backward frame')
        if r['target']!=0x8ca9 or r['textarget']!=0xde1 or r['level']!=0 or r['attachment'] not in [0x8ce0,0x821a,0x8d00,0x8d20] or not r['fbo']:raise ValueError('unknown attachment arguments')
        if r['texture'] and not 0<r['surface']<=h['surfaces']:raise ValueError('unbound texture identity')
        if r['surface'] and not (r['width'] and r['height'] and r['end']>r['address'] and r['scale']):raise ValueError('invalid surface metadata')
        if not r['site'] or not isinstance(r['site'],str):raise ValueError('missing site')
        frames[r['frame']]+=1;group=sites[r['site']];group['calls']+=1;group['cpu_ns']+=r['cpu_ns'];group['wall_ns']+=r['wall_ns']
        key=r['fbo'],r['attachment'];value=r['surface'],r['texture']
        if key in last:
            edges[(last[key][0],r['site'],last[key][1],value)]+=1
            if last[key][1]==value:repeats+=1
        last[key]=r['site'],value
    if set(frames)!=set(range(120,240)):raise ValueError('incomplete refresh coverage')
    return dict(passed=True,events=len(rows),surfaces=h['surfaces'],per_frame=dict(frames),sites=dict(sites),observed_identical_reattachments=repeats,top_edges=[{'from_site':k[0],'to_site':k[1],'from_surface_texture':k[2],'to_surface_texture':k[3],'count':v} for k,v in edges.most_common(20)],limitations='Only profiled rasterizer attachment sites; identical observed arguments alone do not prove safe omission. Host CPU/elapsed include diagnostic overhead, not GPU times.')

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('trace');p.add_argument('--owner',type=int,required=True);a=p.parse_args();print(json.dumps(read_trace(a.trace,a.owner),indent=2))
