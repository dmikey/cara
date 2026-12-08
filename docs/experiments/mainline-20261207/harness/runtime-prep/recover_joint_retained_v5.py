from pathlib import Path
import sys,json,hashlib
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
R=H.parent;out=R/'m1/draw-display-composite-correctness-attempt-1'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
f=H/'JOINT-CORRECTNESS-V5-SOURCE-READY.json';assert sha(f)=='832e8d7586835db277604976bca5b4f7dd652f66e509807a0f3812d377f15557'
j=json.loads(f.read_text())
for n,h in j['files'].items():assert sha(H/n)==h
assert sha(Path(j['supervisor']['path']))==j['supervisor']['sha256']
from read_joint_display import read_joint
from read_joint_declines import read_declines
report=json.loads((out/'REPORT.json').read_text());assert report['passed'] is False and report['failure']=="ModuleNotFoundError(\"No module named 'read_joint_display'\")" and report['original_data_unchanged'] is True
assert [c['name'] for c in report['cases']]==['O1','J1']
for c in report['cases']:
 assert json.loads((out/c['name']/'RESULT.json').read_text())==c
 assert c['correctness_passed'] and c['original_user_data_unchanged'] and c['native_runs']==1
 p=json.loads((out/c['name']/'native/PROCESS.json').read_text());assert p==c['process'] and p['passed'] and p['exit']==0 and p['reaped'] and not p['cleanup'] and not p['session_members_after_reap']
assert report['cases'][1]['same_renderer']['exact_both_lcds_and_work']
assert not report['cases'][1]['same_renderer']['state_mismatch_refreshes']
assert report['cases'][1]['same_renderer']['guest_sdmc_match']
aux=read_declines(out/'J1/guest/metal-draw-display-declines.csv');main=read_joint(out/'J1/guest/metal-draw-display-joint.csv')
assert aux['record_rejection_observations']==main['record_reject'] and aux['authority_slot0_observations']==main['authority_reject']
f=out/'RETAINED-RECOVERY-GATE.json';assert not f.exists()
f.write_text(json.dumps({'passed':True,'actual_native_runs':2,'new_native_runs':0,'original_failure_preserved':True,'failure_scope':'postexit Python import under -I/runpy, after both correctness markers','original_report_sha256':sha(out/'REPORT.json'),'case_results_sha256':{n:sha(out/n/'RESULT.json') for n in ['O1','J1']},'native_receipts_sha256':{n:sha(out/n/'native/PROCESS.json') for n in ['O1','J1']},'raw_csv_sha256':{n:sha(out/'J1/guest'/n) for n in ['metal-draw-display-joint.csv','metal-draw-display-declines.csv']},'joint_display':main,'joint_declines':aux,'original_data_unchanged':True,'both_selected_screen_sets_exact':True,'performance_claim':False},indent=2)+'\n')
print(json.dumps({'passed':True,'joint':main}))
