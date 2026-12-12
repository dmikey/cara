from pathlib import Path
import json,hashlib,os,sys
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;sha=lambda p:hashlib.sha256(Path(p).read_bytes()).hexdigest()
ready=json.loads((r/'MAC-CODEGEN-SOURCE-READY.json').read_text());release=json.loads((r/'MAC-CODEGEN-RELEASE.json').read_text());assert release['released']and release['source_ready_sha256']==sha(r/'MAC-CODEGEN-SOURCE-READY.json')
for p,h in ready['files'].items():assert sha(p)==h,p
plan=json.loads((r/'MAC-CODEGEN-PLAN.json').read_text());os.chdir(plan['cwd'])
prep=Path('/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-parallel-resume-20261207/build-prep');sys.path.insert(0,str(prep));import owned
owned.quiet();out=r/'codegen-attempt-1';out.mkdir(exist_ok=False)
oldbinary=Path(plan['cwd'])/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom';oldobject=Path(plan['cwd'])/'src/video_core/CMakeFiles/video_core.dir/command_processor.cpp.o';before={'binary':sha(oldbinary),'object':sha(oldobject)}
env={k:v for k,v in os.environ.items()if not k.startswith(('CARA_','DYLD_'))}
receipt=owned.run(plan['argv'],env,out/'compile',240)
assert receipt['passed']and receipt['reaped']and not receipt['cleanup']and not receipt['session_members_after_reap']
for p,h in ready['files'].items():assert sha(p)==h,p
assert before=={'binary':sha(oldbinary),'object':sha(oldobject)}
product=out/'command_processor.cpp.o';assert product.is_file()and product.stat().st_size>0
result={'passed':True,'source_ready_sha256':sha(r/'MAC-CODEGEN-SOURCE-READY.json'),'object_sha256':sha(product),'original_engine_binary_and_object_unchanged':before,'scope':'ActualcurrentMacarm64scalartranslationunitcompiledoncewithoriginalconfiguredcompiler/options, outputsredirected. CPUcodegenobjectonly; noengine/link/newFP/runtime/104oracle execution.'}
(out/'RESULT.json').write_text(json.dumps(result,indent=2)+'\n');print('PASS actual Mac scalar object compile; old engine untouched')
