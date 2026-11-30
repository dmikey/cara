"""ONE bounded post-exit read of a new metadata trace, never a live reader."""
import sys
sys.dont_write_bytecode=True
import argparse, hashlib, importlib.util, json
from pathlib import Path
from collections import Counter
p=argparse.ArgumentParser()
p.add_argument('--parser',type=Path,required=True)
p.add_argument('--parser-sha256',required=True)
p.add_argument('--trace',type=Path,required=True)
p.add_argument('--pid',type=int,required=True)
p.add_argument('--source-sha256',required=True)
p.add_argument('--replay-sha256',required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args()
sha=lambda path:hashlib.sha256(path.read_bytes()).hexdigest()
assert a.pid>0 and sha(a.parser)==a.parser_sha256
assert 320<=a.trace.stat().st_size<=256+131072*128+64
assert not a.output.exists()
spec=importlib.util.spec_from_file_location('bound_ordered_parser',a.parser)
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
b=a.trace.read_bytes();digest=hashlib.sha256(b).hexdigest()
v=m.parse(b,pid=a.pid,source_sha256=a.source_sha256,replay_sha256=a.replay_sha256)
assert v['passed'] and v['merge_authority'] is False
# Bounded descriptive attribution from the already-validated metadata; no merge inference.
by_frame=Counter();by_site=Counter();by_operation=Counter();birth_sites={};operations={}
source_edges=Counter();track_birth_sites=Counter()
for row in m.iter_records(b):
    _,frame,kind,op,cmd,serial,site,flags,*_=row
    by_frame[(frame,kind)]+=1;by_site[(kind,site)]+=1
    if kind==3:operations[op]=row[13]
    if kind==5:birth_sites[cmd]=site
    if kind==7:
        by_operation[operations.get(op,0)]+=1
        track_birth_sites[birth_sites[cmd]]+=1
    if kind==9:source_edges[(frame,site)]+=1
v['attribution']={
    'frame_kind_counts':[[*key,value] for key,value in sorted(by_frame.items())],
    'top_kind_site_counts':[[*key,value] for key,value in by_site.most_common(32)],
    'tracked_by_observed_operation_type':[[key,value] for key,value in sorted(by_operation.items())],
    'top_tracked_birth_sites':[[key,value] for key,value in track_birth_sites.most_common(32)],
    'top_source_edge_sites':[[*key,value] for key,value in source_edges.most_common(32)],
    'limits':'Operation0 or birthsite0 may be uncaptured/prewindow context. Counts are incidence, never CPU duration, physical alias proof or legal batching.'}

assert sha(a.trace)==digest
v.update(trace_sha256=digest,parser_sha256=a.parser_sha256,native_pid=a.pid,
         source_sha256=a.source_sha256,replay_sha256=a.replay_sha256,
         scope='Post-exit fixed-slice metadata only. No performance or merge authorization.')
a.output.write_text(json.dumps(v,indent=2)+'\n')
print(json.dumps(v),flush=True)
