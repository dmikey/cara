"""Compile actual group methods with scalar-only collaborators. No GPU/emulator."""
from pathlib import Path
import sys,json,hashlib,shlex,re
H=Path(__file__).resolve().parent;R=H.parent;sys.path.insert(0,str(H));import owned
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest();s=Path('/Volumes/Fast/GPT/cara-m1-copy-boundary-20261207/cara');b=s.parent/'build'
p=R/'m1/sealed-draw-prefix-cpu-source-v1';component=R/'m1/sealed-draw-prefix-source-v3';out=R/'m1/sealed-draw-prefix-cpu-attempt-2';assert not out.exists()
j=json.loads((p/'SOURCE-DESIGN.json').read_text());review=json.loads((component/'INDEPENDENT-SOURCE-REVIEW.json').read_text());assert review['passed'] if 'passed' in review else 'PASS' in review['status']
assert sha(component/'SOURCE-READY.json')==j['actual_group_source_ready_sha256']==review['source_ready_sha256']
for n,h in j['files'].items():assert sha(p/n)==h
for n,h in j['actual_group_files'].items():assert sha(Path(n))==h
text=(b/'build.ninja').read_text();block=text.split('build src/video_core/CMakeFiles/video_core.dir/renderer_metal/pica_metal_draw_group.mm.o:',1)[1].split('\n\nbuild ',1)[0]
def var(n):return shlex.split(re.search(r'^  '+n+r' = (.*)$',block,re.M).group(1))
defs=[x for x in var('DEFINES') if x!='-DNDEBUG'];includes=var('INCLUDES')
clang=Path('/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++');sdk=Path('/Volumes/Fast/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX27.2.sdk');overlay=component/'overlay/emulator/src'
flags=['-std=gnu++2a','-O0','-fno-lto','-fobjc-arc','-arch','arm64','-isysroot',str(sdk),'-Wall','-Wno-attributes','-Wno-invalid-specialization','-ffunction-sections','-fdata-sections','-I'+str(overlay),'-I'+str(s/'emulator/src/video_core/renderer_metal')]+defs+includes+['-UNDEBUG']
owned.quiet();out.mkdir();stages=[];failure=None
ready={'fixture_sha256':sha(p/'fixture.mm'),'actual_component_source_sha256':sha(component/'SOURCE-READY.json'),'compiler_sha256':sha(clang),'sysroot':str(sdk),'flags':flags,'scope':'Actual Seal/Commit/Abort source methods only with scalarNSObject and external collaborator doubles; no MTLDevice/GPUpipeline/dummydraw/nativegame. No substituted tested method or fake SDK headers; dependency/link closure must pass before execution.'};(out/'READY.json').write_text(json.dumps(ready,indent=2)+'\n')
env={'PATH':'/usr/bin:/bin:/usr/sbin:/sbin','HOME':str(Path.home()),'LANG':'C','LC_ALL':'C','TMPDIR':str(H),'DEVELOPER_DIR':'/Volumes/Fast/Applications/Xcode.app/Contents/Developer'}
try:
 for label,src in [('actual-group',overlay/'video_core/renderer_metal/pica_metal_draw_group.mm'),('fixture',p/'fixture.mm')]:
  stages.append(owned.run([str(clang)]+flags+['-MD','-MF',str(out/(label+'.d')),'-c',str(src),'-o',str(out/(label+'.o'))],env,out/('compile-'+label),90))
 # Postcompile closure before link/run: exact source/header selected and all inputs real.
 deps={}
 for label in ['actual-group','fixture']:
  raw=(out/(label+'.d')).read_text().replace('\\\n',' ');paths=shlex.split(raw.split(':',1)[1]);assert len(paths)<12000
  assert str((overlay/'video_core/renderer_metal/pica_metal_draw_group.h').resolve()) in {str(Path(n).resolve()) for n in paths}
  for n in paths:
   x=Path(n).resolve();assert x.is_file();assert any(str(x).startswith(str(root.resolve())+'/') for root in [s,b,component,p,sdk,clang.parent.parent]),str(x)
   deps[str(x)]=sha(x)
 assert deps[str((overlay/'video_core/renderer_metal/pica_metal_draw_group.h').resolve())]==j['actual_group_files'][str(overlay/'video_core/renderer_metal/pica_metal_draw_group.h')]
 (out/'ACTUAL-DEPENDENCIES.json').write_text(json.dumps(deps,indent=2)+'\n')
 for n,h in j['actual_group_files'].items():assert sha(Path(n))==h
 assert sha(p/'fixture.mm')==j['files']['fixture.mm']
 stages.append(owned.run([str(clang),'-arch','arm64','-isysroot',str(sdk),'-fobjc-arc',str(out/'actual-group.o'),str(out/'fixture.o'),'-framework','Foundation','-Wl,-dead_strip','-Wl,-map,'+str(out/'link.map'),'-o',str(out/'fixture')],env,out/'link',30))
 stages.append(owned.run(['/usr/bin/nm','-g',str(out/'fixture')],env,out/'symbols',15))
 symbols=(out/'symbols/process.log').read_text();assert 'MTLCreateSystemDefaultDevice' not in symbols and '__assert_rtn' in symbols
 for name in ['SealDisplayPrefix','IsCurrentDisplayPrefix','Commit','Abort']:assert any(' T ' in line and 'PicaMetalDrawGroup' in line and name in line for line in symbols.splitlines())
 for n,h in j['actual_group_files'].items():assert sha(Path(n))==h
 assert sha(p/'fixture.mm')==j['files']['fixture.mm']
 stages.append(owned.run([str(out/'fixture')],env,out/'run',15));assert (out/'run/process.log').read_text()=='sealed_group_actual_method_cases=7\n'
 for n,h in deps.items():assert sha(Path(n))==h
except BaseException as e:failure=repr(e);raise
finally:
 (out/'RESULT.json').write_text(json.dumps({'passed':failure is None and len(stages)==5,'failure':failure,'completed_stages':stages,'scope':ready['scope']},indent=2)+'\n')
print(json.dumps({'passed':True,'stages':len(stages),'actual_method_cases':7}))
