"""Join actual switch-out/in spans to the immediately preceding switch sample.
Off-core intervals are scheduler time, not GPU execution or recoverable savings.
"""
import re,json,gzip,bisect,collections,hashlib
from pathlib import Path

def analyze(text,symbols,owner,presenter):
    table=[]
    for line in symbols.splitlines():
        m=re.match(r'^([0-9a-f]+) [tT] (.*)$',line)
        if m:table.append((int(m[1],16),m[2]))
    if not table:raise ValueError("missing matching native symbols")
    table.sort();addrs=[a for a,_ in table]
    def symbol(addr,fallback):
        i=bisect.bisect_right(addrs,addr)-1
        return table[i][1]+'+0x'+format(addr-addrs[i],'x') if i>=0 else fallback
    records=re.split(r'(?m)^(sample|context_switch):\n',text)
    pending={};out={};spans=[];names={};unmatched=collections.Counter();switch_samples=collections.Counter();times=[];maxdelay=0
    for kind,body in zip(records[1::2],records[2::2]):
        body=body.split('\n\n')[0]
        def value(k):
            m=re.search(r'^  '+k+r': (.+)$',body,re.M)
            if not m:raise ValueError('missing '+k)
            return m[1]
        t=int(value('time'));tid=int(value('thread_id'));times.append(t)
        if kind=='sample':
            names[tid]=value('thread_name')
            if value('event_type')!='sched:sched_switch':continue
            switch_samples[tid]+=1
            frames=[]
            for addr,file,name in re.findall(r'vaddr_in_file: ([0-9a-f]+)\n\s+file: (.*)\n\s+symbol: (.*)',body):
                if 'libmain.so' in file:name=symbol(int(addr,16),name)
                if file!='[kernel.kallsyms]':frames.append({'address':addr,'file':file,'symbol':name})
            if tid in pending:unmatched['overwritten_sample']+=1
            pending[tid]=(t,frames)
        else:
            on=value('switch_on')=='true'
            if not on:
                if tid in out:raise ValueError('duplicate switch-out')
                sample=pending.pop(tid,None)
                out[tid]=(t,sample)
            elif tid in out:
                start,sample=out.pop(tid)
                if t<start:raise ValueError('negative scheduler interval')
                if sample:
                    st,frames=sample
                    if st>start:raise ValueError('sample after switch-out')
                    maxdelay=max(maxdelay,start-st)
                    spans.append({'tid':tid,'start_ns':start,'end_ns':t,'off_ns':t-start,'sample_to_switch_ns':start-st,'stack':frames})
                else:unmatched['switch_without_sample']+=1
    if unmatched:raise ValueError("unmatched internal switch samples")
    targets={}
    for tid in [owner,presenter]:
        rows=[s for s in spans if s['tid']==tid]
        if not rows:raise ValueError("missing target scheduler intervals")
        top=collections.Counter()
        for s in rows:
            own=next((x['symbol'] for x in s['stack'] if 'libmain.so' in x['file']),'<no Cara frame>')
            top[own]+=s['off_ns']
        targets[str(tid)]={'thread':names.get(tid),'matched_switch_intervals':len(rows),'switch_samples':switch_samples[tid],'off_ms':sum(s['off_ns'] for s in rows)/1e6,'largest_off_ms':max((s['off_ns'] for s in rows),default=0)/1e6,'top_cara_frames_ms':[(a,b/1e6) for a,b in top.most_common(20)],'largest_intervals':sorted(rows,key=lambda x:x['off_ns'],reverse=True)[:12]}
    return {'targets':targets,'observed_ns':max(times)-min(times),'max_sample_to_switch_ns':maxdelay,'unmatched':dict(unmatched),'pending_edge_samples':len(pending),'open_edge_switches':len(out),'spans':spans,'scope':'Only complete sampled off-core spans. No kernel symbols; cannot separate runnable preemption from blocked sleeps. Not GPU execution, exact cross-thread GL overlap, or performance savings.'}

if __name__=='__main__':
    import argparse
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('output_root',type=Path)
    cli.add_argument('--case',required=True)
    cli.add_argument('--symbols',type=Path,required=True)
    args=cli.parse_args()
    if not re.fullmatch(r'[A-Z][0-9]',args.case):raise ValueError('case name')
    case=args.output_root/args.case
    r=json.loads((case/'RECEIPT.json').read_text());assert r['passed'] and not r.get('cleanup_error')
    identity=json.loads((case/'SYMBOL-IDENTITY.json').read_text());assert identity['passed'] and identity['recorded_build_id_verified']
    text=(case/'offcpu-samples.txt').read_text()
    assert 'lost_count: 0' in text and not re.search(r'lost_count: [1-9]',text)
    symbols=gzip.decompress(args.symbols.read_bytes()).decode()
    result=analyze(text,symbols,r['owner_tid'],r['pid'])
    (case/'OFFCPU-GATE.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps({**{k:v for k,v in result.items() if k!='spans'},'targets':{k:{a:b for a,b in v.items() if a!='largest_intervals'} for k,v in result['targets'].items()}},indent=2))
