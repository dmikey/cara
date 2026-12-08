"""Validate complete, owner-bound Android frame chunks. Never infer missing tails."""
import argparse,json,math,re,statistics
from pathlib import Path

ENDS=(121,241,361,481,601,721)
def read_frames(text,pid,tid):
    prefix=re.compile(r'^\s*[0-9.]+\s+'+str(pid)+r'\s+'+str(tid)+r'\s+I CaraPerf:\s*(.*)$')
    chunks={}; windows={}; roi=None
    for line in text.splitlines():
        m=prefix.fullmatch(line)
        if not m:continue
        body=m[1]
        if body.startswith('frame_only_samples '):raise ValueError('obsolete incomplete-export protocol')
        if body.startswith('frame_samples_v2 '):
            m=re.fullmatch(r'frame_samples_v2 end=(\d+) part=(\d+) parts=6 count=20 valid=1 values=([0-9:,]+) done=1',body)
            if not m or len(line)>=900:raise ValueError('invalid or truncated chunk')
            end,part=int(m[1]),int(m[2]);key=end,part
            if end not in ENDS or part not in range(6) or key in chunks:raise ValueError('duplicate/unknown chunk')
            pairs=m[3].split(',')
            if len(pairs)!=20 or any(not re.fullmatch(r'\d+:\d+',x) for x in pairs):raise ValueError('incomplete or invalid sample')
            rows=[tuple(map(int,x.split(':'))) for x in pairs]
            if any(ns>150000000000 for f,ns in rows):raise ValueError('time out of source bounds')
            chunks[key]=rows
        elif body.startswith('frame_only end='):
            m=re.fullmatch(r'frame_only end=(\d+) clock=100 p50_ms=([0-9.]+) p99_ms=([0-9.]+) worst_ms=([0-9.]+) worst_frame=(\d+)',body)
            if not m:raise ValueError('invalid window/guest clock')
            end=int(m[1])
            if end not in ENDS or end in windows:raise ValueError('duplicate/unknown window')
            windows[end]=(float(m[2]),float(m[3]),float(m[4]),int(m[5]))
        elif body.startswith('frame_only_roi '):
            m=re.fullmatch(r'frame_only_roi begin=120 end=720 clock_ok=1 clock_reads=2 cpu_ns=(\d+) wall_ns=(\d+)',body)
            if not m or roi is not None:raise ValueError('invalid/duplicate owner CPU interval')
            cpu,wall=map(int,m.groups())
            if not 0<cpu<=wall+100000 or not 0<wall<=150000000000:raise ValueError('nonphysical owner CPU/wall')
            roi={'cpu_ns':cpu,'wall_ns':wall}
    if set(chunks)!={(e,p) for e in ENDS for p in range(6)} or set(windows)!=set(ENDS) or roi is None:raise ValueError('missing complete windows/chunks/CPU interval')
    samples={}
    for end in ENDS:
        rows=sum((chunks[end,p] for p in range(6)),[])
        if len({f for f,ns in rows})!=120 or {f for f,ns in rows}!=set(range(end-119,end+1)):raise ValueError('duplicate/missing/wrong refresh ID')
        ordered=sorted(rows,key=lambda x:(x[1],x[0]));p50,p99,worst,wframe=windows[end]
        if any(abs(x-y)>0.000002 for x,y in [(p50,ordered[60][1]/1e6),(p99,ordered[118][1]/1e6),(worst,ordered[-1][1]/1e6)]) or wframe not in {f for f,ns in rows if ns==ordered[-1][1]}:raise ValueError('window/raw mismatch')
        for frame,ns in rows:
            if frame in samples:raise ValueError('refresh repeated between windows')
            samples[frame]=ns
    assert set(samples)==set(range(2,722))
    scored=sorted((ns,f) for f,ns in samples.items() if 121<=f<=720)
    assert len(scored)==600
    return dict(passed=True,protocol=2,pid=pid,owner_tid=tid,samples=600,p50_ms=statistics.median(ns for ns,f in scored)/1e6,p99_ms=scored[math.ceil(.99*600)-1][0]/1e6,worst_ms=scored[-1][0]/1e6,worst_refresh=scored[-1][1],owner_cpu_ms_per_refresh=roi['cpu_ns']/600e6,wall_ms_per_refresh=roi['wall_ns']/600e6,**roi)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('log');p.add_argument('--pid',type=int,required=True);p.add_argument('--tid',type=int,required=True);a=p.parse_args()
    print(json.dumps(read_frames(Path(a.log).read_text(),a.pid,a.tid),indent=2))
