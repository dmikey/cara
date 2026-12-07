from pathlib import Path
import json,hashlib,runpy
p=Path(__file__).resolve().parent;r=p.parent;sha=lambda q:hashlib.sha256(q.read_bytes()).hexdigest()
peer=p/'UPLOAD-COMPARISON-INDEPENDENT-REVIEW.json';j=json.loads(peer.read_text());assert j['passed']
assert sha(p/'UPLOAD-COMPARISON-SOURCE.json')==j['source_ready_sha256']
assert sha(p/'run_upload_comparison.py')==j['runner_sha256']
assert sha(p/'UPLOAD-PERFORMANCE-GATES.md')==j['performance_gates_sha256']
for n,h in j['unchanged_dependency_hashes_verified'].items():assert sha(r/n)==h
release=p/'ROOT-UPLOAD-COMPARISON-RELEASE.json';assert not release.exists();release.write_text(json.dumps({'released':True,'source_ready_sha256':j['source_ready_sha256'],'peer_sha256':sha(peer),'case_order':j['case_order'],'native_runs_limit':6,'stop_first_failure':True,'same_binary':True},indent=2)+'\n')
runpy.run_path(str(p/'run_upload_comparison.py'),run_name='__main__')
