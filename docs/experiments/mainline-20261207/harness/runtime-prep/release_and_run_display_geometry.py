from pathlib import Path
import json,hashlib,runpy
p=Path(__file__).resolve().parent;r=p.parent;sha=lambda q:hashlib.sha256(q.read_bytes()).hexdigest()
peer=p/'GEOMETRY-RUNTIME-INDEPENDENT-REVIEW.json';review=json.loads(peer.read_text());assert review['passed'];ready=p/'GEOMETRY-RUNTIME-SOURCE-READY.json';assert sha(ready)==review['source_ready_sha256'];j=json.loads(ready.read_text())
for n,h in j['files'].items():assert sha(p/n)==h
assert sha(Path(j['supervisor']['path']))==j['supervisor']['sha256']
e=r/'m1/draw-display-geometry-source-v1';assert sha(e/'SOURCE-READY.json')==j['engine_source_ready_sha256'] and sha(e/'INDEPENDENT-REVIEW.json')==j['engine_peer_sha256']
assert sha(p/'GEOMETRY-READER-SOURCE.json')==review['reader_source_ready_sha256']
cpu=r/'m1/draw-display-geometry-reader-attempt-1/PROCESS.json';assert json.loads(cpu.read_text())['passed']
release=p/'ROOT-GEOMETRY-RELEASE.json';assert not release.exists();release.write_text(json.dumps({'released':True,'source_ready_sha256':sha(ready),'peer_sha256':sha(peer),'reader_cpu_receipt_sha256':sha(cpu),'native_runs_limit':1,'stop_first_failure_no_retry':True,'no_optimization':True},indent=2)+'\n')
runpy.run_path(str(p/'run_display_geometry.py'),run_name='__main__')
