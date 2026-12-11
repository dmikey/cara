from pathlib import Path
import subprocess,os,sys
r=Path('/Volumes/Fast/GPT/cara-m1-private-byte-output-20261209/artifacts/m4-cpu-only-trace-20261211');n=sys.argv[1];env=dict(os.environ,DEVELOPER_DIR='/Volumes/Fast/Applications/Xcode.app/Contents/Developer')
subprocess.run(['/usr/bin/xcrun','xctrace','export','--input',str(r/(n+'.trace')),'--toc','--output',str(r/(n+'-toc.xml'))],env=env,check=True,timeout=60)
subprocess.run(['/usr/bin/python3','-B','/private/tmp/verify-m4-cpu-only.py',n],check=True)
for schema,out in (("/trace-toc/run[@number=\"1\"]/data/table[@schema=\"os-signpost\" and @category=\"PointsOfInterest\"]",n+'-signposts.xml'),("/trace-toc/run[@number=\"1\"]/data/table[@schema=\"time-profile\"]",n+'-samples.xml')):
 subprocess.run(['/usr/bin/xcrun','xctrace','export','--input',str(r/(n+'.trace')),'--xpath',schema,'--output',str(r/out)],env=env,check=True,timeout=60)
print('Full trace gate and exports PASS '+n)
