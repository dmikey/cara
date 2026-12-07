from pathlib import Path
import json,hashlib,shutil,subprocess,sys,time
sys.dont_write_bytecode=True;HERE=Path(__file__).resolve().parent;R=HERE.parent;sys.path.insert(0,str(HERE));import owned
s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build';a=s.parent/'baseline-products';assert not a.exists();ready=json.loads((R/'m1/combined-wait-policy-source-v1/SOURCE-READY.json').read_text());candidate=R/'m1/combined-wait-policy-source-v1';assert json.loads((R/'m1/combined-wait-policy-cpu-attempt-1/CPU-PROOF.json').read_text())['passed'];owned.quiet()
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def git(*args):return subprocess.check_output(['/usr/bin/git','-c','core.hooksPath=/dev/null','-c','commit.gpgsign=false','-C',str(s),*args],text=True,timeout=30).strip()
assert git('rev-parse','HEAD')=='a97349d1f67b849fb16c9907718d0b388e65f890' and git('status','--porcelain')==''
a.mkdir();shutil.copytree(b/'bin/cara-metal-rom.app',a/'cara-metal-rom.app',symlinks=True);owned.quiet();shutil.copy2(b/'bin/cara',a/'cara')
for n in ['native-metal-audit.json','native-metal-compiler-policy.json','native-metal-configure.json','CMakeCache.txt','build.ninja','src/core/cara_state_version.h']:
 p=a/n;p.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(b/n,p)
assert sha(a/'cara-metal-rom.app/Contents/MacOS/cara-metal-rom')=='933c4b5fbe19c6ca2a3c0af148e15bff94bed3ecbfc4b6036d4e385e2968a2b2'
copy={str(p.relative_to(a)):sha(p) for p in a.rglob('*') if p.is_file()};(HERE/'BASELINE-PRODUCT-COPY.json').write_text(json.dumps({'directory':str(a),'files':copy},indent=2)+'\n')
changed=[]
for p in (candidate/'overlay').rglob('*'):
 if p.is_file():
  rel=str(p.relative_to(candidate/'overlay'));assert sha(s/rel)==json.loads((candidate/'ORIGINAL-FILES.json').read_text())[rel];assert sha(p)==ready['files']['overlay/'+rel];(s/rel).write_bytes(p.read_bytes());changed.append(rel)
assert len(changed)==2;git('add','--',*changed);git('-c','user.name=Cara private performance','-c','user.email=cara-private@localhost','commit','-m','Privately evaluate combined owner-wait retention for Metal adaptive queue');assert git('status','--porcelain')==''
(HERE/'POLICY-CANDIDATE-PREPARED.json').write_text(json.dumps({'source':str(s),'revision':git('rev-parse','HEAD'),'parent':'a97349d1f67b849fb16c9907718d0b388e65f890','source_ready_sha256':sha(candidate/'SOURCE-READY.json'),'changed_files':changed,'baseline_preserved':str(a)},indent=2)+'\n');owned.quiet();print(git('rev-parse','HEAD'))
