"""Read retained, hash-qualified XML only. Statistical exclusive leaf attribution."""
from pathlib import Path
import json,hashlib,xml.etree.ElementTree as E,collections,sys
r=Path(__file__).resolve().parent;assert len(sys.argv)==2 and sys.argv[1]in('M1','G1');label=sys.argv[1];p=r/'runtime-attempt-1'/label;gate=json.loads((p/'FINAL-TRACE-GATE.json').read_text());assert gate['passed'];sample=p/'samples.xml';assert hashlib.sha256(sample.read_bytes()).hexdigest()==gate['samples_sha256']and sample.stat().st_size<=64*2**20
x=E.parse(sample).getroot();ids={e.attrib['id']:e for e in x.iter()if'id'in e.attrib}
def res(e):
 while e is not None and'ref'in e.attrib:e=ids[e.attrib['ref']]
 return e
def val(e):
 e=res(e);return(e.text or'').strip()if e is not None else''
start=int(gate['marker_times_ns']['2400']);stop=int(gate['marker_times_ns']['2800']);pid=gate['native_pid'];owner=gate['owner_thread_id'];groups={n:collections.Counter()for n in ['_tlv_get_addr','_platform_memcmp','_platform_memmove']};weights=collections.Counter();process_weights=collections.Counter();counts=collections.Counter();selected=0;binary_name='cara-metal-rom'if label=='M1'else'cara'
for node in x.findall('node'):
 schema=node.find('schema')
 if schema is None or schema.attrib.get('name')!='time-profile':continue
 columns=[c.findtext('mnemonic')for c in schema]
 for row in node.findall('row'):
  c=dict(zip(columns,row))
  if int(val(res(c['process']).find('pid')))!=pid:continue
  ns=int(val(c['time']))
  if not start<=ns<stop:continue
  assert val(c['thread-state'])=='Running'
  if int(val(res(c['thread']).find('tid')))==owner:selected+=1
  frames=[res(f)for f in res(c['stack']).findall('frame')]
  if not frames:continue
  leaf=frames[0].attrib.get('name','')
  if leaf not in groups:continue
  w=int(val(c['weight']));assert 0<w<=10**9;process_weights[leaf]+=w
  if int(val(res(c['thread']).find('tid')))!=owner:continue
  weights[leaf]+=w;counts[leaf]+=1
  callers=[]
  for f in frames[1:]:
   b=res(f.find('binary'))
   if b is not None and b.attrib.get('name')==binary_name:callers.append(f.attrib.get('name','<unresolved>'))
  groups[leaf][tuple(callers[:3])or('<no-resolved-Cara-frame>',)]+=w
roi=json.loads((p/'CPU-ROI.json').read_text());assert selected==roi['threads'][str(owner)]['sample_count']
for leaf in groups:
 assert process_weights[leaf]==sum(g['weight_ns']for g in roi['leaf_symbols']if g['symbol']==leaf),'Leaf weight reconciliation failed'
result={'passed':True,'pid':pid,'owner_id':owner,'selected_owner_samples':selected,'source_samples_sha256':gate['samples_sha256'],'groups':{n:{'samples':counts[n],'statistical_weight_ns':weights[n],'all_process_leaf_weight_ns':process_weights[n],'nearest_three_Cara_callers':[{'callers':list(k),'weight_ns':v}for k,v in c.most_common()]}for n,c in groups.items()},'scope':'Exact400refreshROI2401..2800 ownerRunning samples. Exclusive leafweight grouped bynearestthree Cara frames. Statisticalsampleweights, not measuredCPUdurations/recoverablesavings; absent/unresolvedcallers explicit. ReadsqualifiedretainedXMLonly; no native/profile/driver work.'}
(p/'OWNER-LEAF-ATTRIBUTION.json').write_text(json.dumps(result,indent=2)+'\n')
for n,d in result['groups'].items():print(n,d['samples'],d['statistical_weight_ns'],d['nearest_three_Cara_callers'][:6])
