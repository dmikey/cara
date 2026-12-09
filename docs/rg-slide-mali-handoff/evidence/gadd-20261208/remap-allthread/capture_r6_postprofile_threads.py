from pathlib import Path
import time,json,subprocess,shlex
p=Path(__file__).resolve().parent/'R6';start=time.monotonic();out={'available':False,'scope':'One read-only app task snapshot after all process perf recording ended, not an added observer inside the matched8-second profile.'}
for _ in range(120):
 f=p/'offcpu-record.stderr'
 if f.exists() and 'Samples recorded:' in f.read_text(errors='replace'):break
 if (p/'RECEIPT.json').exists() and json.loads((p/'RECEIPT.json').read_text()).get('passed'):break
 time.sleep(.25)
try:
 r=json.loads((p/'RECEIPT.json').read_text());pid=r['pid'];adb='/Volumes/Fast/CaraBuild/cara-slide-main-profile-20261208/tools/platform-tools/adb'
 script='cat /proc/'+str(pid)+'/task/*/stat'
 command='run-as org.cara.emu.debug sh -c '+shlex.quote(script)
 result=subprocess.run([adb,'-s','RGSLD005271591','shell',command],capture_output=True,text=True,timeout=15)
 (p/'postprofile-task-stat.txt').write_text(result.stdout);(p/'postprofile-task-stat.stderr').write_text(result.stderr)
 tasks=[]
 for line in result.stdout.splitlines():
  left=line.index('(');right=line.rindex(')');tid=int(line[:left]);name=line[left+1:right];fields=line[right+2:].split();assert len(fields)>38
  tasks.append({'tid':tid,'name':name,'state':fields[0],'priority':int(fields[15]),'nice':int(fields[16]),'last_cpu':int(fields[36]),'rt_priority':int(fields[37]),'policy':int(fields[38])})
 if result.returncode==0 and tasks:out.update(available=True,pid=pid,tasks=tasks)
 else:out['reason']='Process/task snapshot unavailable after capture; not zero work or unknown priority proof'
except Exception as e:out['reason']=repr(e)
out['elapsed_seconds']=time.monotonic()-start
(p/'POSTPROFILE-TASK-PRIORITY.json').write_text(json.dumps(out,indent=2)+'\n')
print(json.dumps(out,indent=2))
