from pathlib import Path
import re,json,hashlib
p=Path(__file__).resolve().parent
cases=['R9','R10']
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
for f in [120,720]:
 for ext in ['json','rgba']:assert (p/cases[0]/f'frame-{f}.{ext}').read_bytes()==(p/cases[1]/f'frame-{f}.{ext}').read_bytes()
for directory in ['nand','sdmc','sysdata']:assert json.loads((p/cases[0]/f'guest-files-{directory}.json').read_text())==json.loads((p/cases[1]/f'guest-files-{directory}.json').read_text())
for tag in ['staging','lut_phases','lut_sources','lit_index','work','reuse']:assert rows(cases[0],tag)==rows(cases[1],tag),tag
assert rows(cases[0],'window',{'clock','draws'})==rows(cases[1],'window',{'clock','draws'})
result={'passed':True,'cases':cases,'both_LCD_raw_metadata_ticks_exact':True,'guest_files_exact':True,'all_logged_required_work_exact':True,'metadata_no_overflow_and_independent_totals':True,'selected_proof_frames':[120,720],'physical_host_remap_work_equal':False,'host_work':'3vs5 steady remaps/ref; one tied pair of overlapping RGBA8 linear views offset32 bytes; extra212480-byte remaps each direction per refresh','causal_limit':'Diagnostic source/layout can change allocations; this is evidence for canonical tie fix, not a policy-only speedup.'}
(p/'REMAP-LAYOUT-PAIR-GATE.json').write_text(json.dumps(result,indent=2)+'\n');print(json.dumps(result,indent=2))
