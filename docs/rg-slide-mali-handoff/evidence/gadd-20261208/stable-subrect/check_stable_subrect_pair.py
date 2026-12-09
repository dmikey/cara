from pathlib import Path
import re,json,hashlib
p=Path(__file__).resolve().parent
cases=['R11','R12']
def rows(case,tag,fields=None):
 out={};r=json.loads((p/case/'RECEIPT.json').read_text())
 for line in (p/case/'logcat.txt').read_text().splitlines():
  if not re.match(r'^\s*[\d.]+\s+'+str(r['pid'])+r'\s+'+str(r['owner_tid'])+r'\s+I ',line):continue
  m=re.search(r'CaraPerf: '+tag+r' end=(\d+) (.*)',line)
  if m:
   e=int(m[1]);assert e not in out;d=dict(re.findall(r'(\w+)=([^ ]+)',m[2]));out[e]={k:v for k,v in d.items() if not k.endswith('_ms') and (fields is None or k in fields)}
 assert sorted(out)==[121,241,361,481,601,721]
 return out
for case in cases:assert json.loads((p/case/'LAYOUT-GATE.json').read_text())['passed']
for f in [120,240,480,720]:
 for ext in ['json','rgba']:assert (p/cases[0]/f'frame-{f}.{ext}').read_bytes()==(p/cases[1]/f'frame-{f}.{ext}').read_bytes()
for directory in ['nand','sdmc','sysdata']:assert json.loads((p/cases[0]/f'guest-files-{directory}.json').read_text())==json.loads((p/cases[1]/f'guest-files-{directory}.json').read_text())
for tag in ['staging','lut_phases','lut_sources','lit_index','work','reuse']:assert rows(cases[0],tag)==rows(cases[1],tag),tag
assert rows(cases[0],'window',{'clock','draws'})==rows(cases[1],'window',{'clock','draws'})
import configparser
for case,value in [('R11',False),('R12',True)]:
 c=configparser.ConfigParser();c.read(p/case/'profile.ini')
 assert c['Core'].getboolean('use_cpu_jit') and c['Play'].getint('guest_clock_percent')==100 and c['Play'].getboolean('fixed_guest_clock')
 assert not c['Play'].getboolean('adaptive_frame_skip') and not c['Debug'].getboolean('pica_completion_policy_reference')
 assert c['Debug'].getboolean('surface_stable_subrect_ties')==value
steady={}
for case in cases:
 rows_=rows(case,'remap_owner_window')
 steady[case]={'calls':sum(int(rows_[e]['total_calls']) for e in [241,361,481,601,721]),'bytes':sum(int(rows_[e]['total_bytes']) for e in [241,361,481,601,721])}
assert steady['R12']=={'calls':1800,'bytes':117964800},steady
avoided=steady['R11']=={'calls':3000,'bytes':372940800}
assert avoided or steady['R11']==steady['R12'],'Unexpected physical work: stop rather than weaken known-route checks'
result={'passed':True,'cases':cases,'both_LCD_raw_metadata_ticks_exact':True,'selected_proof_frames':[120,240,480,720],'guest_files_exact':True,'all_logged_required_work_exact':True,'steady_600_refreshes':steady,'completion_reference_OFF_both':True,'canonical_actual_owner_flag_0_1':True,'extra_remaps_avoided':avoided,'required_three_tiled_linear_remaps_preserved':True,'performance_release_allowed':avoided,'scope':'Same fixed-source diagnostic pair; selected parity and work, not wholeVRAM/CPU proof. If original already3, close zero-avoidance window with no quiet gain test.'}
(p/'STABLE-SUBRECT-PAIR-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
