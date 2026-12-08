"""Postexit only; strict tested parser first, then noncausal caller/count summaries."""
import sys,json,csv,io,collections
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'m1/copy-boundary-census-source-v6'))
from read_boundary import parse,MARK,HEAD
NAMES=['Unknown','Abort','Record','RecordPica','Fill','Copy','Display','Decode','Present','Invalidate','Flush','Read','Drain','Color','Depth','UnbackedDepth','SampledBuild']
p=Path(sys.argv[1]);assert p.stat().st_size<=192*2**20;raw=p.read_bytes();result=parse(raw)
old,body=raw.split(MARK);oldrows=csv.reader(io.StringIO(old.decode('ascii')))
for _ in range(3):next(oldrows)
clock={int(r[0]):(r[1],int(r[6])-int(r[5]),int(r[8])-int(r[7])) for r in oldrows}
rows=csv.DictReader(io.StringIO('\n'.join(body.decode('ascii').splitlines()[2:])))
callers={};pubs={};follow=collections.Counter();overlap=collections.Counter()
for rr in rows:
 e={k:int(v) for k,v in rr.items()}
 if e['kind']==4:
  route,cpu,wall=clock[e['commit']];key=route+'/'+NAMES[e['op']];a=callers.setdefault(key,{'count':0,'owner_commit_cpu_ns':0,'owner_commit_wall_ns':0});a['count']+=1;a['owner_commit_cpu_ns']+=cpu;a['owner_commit_wall_ns']+=wall
 if e['kind']==3:pubs[e['id']]=e;overlap[NAMES[e['op']]+'/'+['unknown','conservative_disjoint','overlap'][e['overlap']]]+=1
 if e['following_publication']:
  previous=pubs[e['following_publication']];follow[NAMES[previous['op']]+' -> '+NAMES[e['op']]]+=1
assert sum(x['count'] for x in callers.values())==result['commit_summary']['record_count']
result.update(callers=callers,publication_callers_and_footprints=dict(overlap),next_observed_operation=dict(follow),limitations=['Invocation counts and owner-thread commit spans are not driver-worker or GPU time.','Disjoint footprints are not canonical alias proof.','Next observed operation is not a safe batching opportunity or complete next-barrier coverage.','No quiet performance claim from this diagnostic.'])
print(json.dumps(result,sort_keys=True))
