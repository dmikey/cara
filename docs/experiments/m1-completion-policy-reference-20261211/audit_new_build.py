from pathlib import Path
import sys,json,importlib.util,hashlib,subprocess
sys.dont_write_bytecode=True
r=Path(__file__).resolve().parent;plan=json.loads((r/'MAC-ENGINE-BUILD-READY.json').read_text());repo=Path(plan['source']);build=Path(plan['build_dir']);spec=importlib.util.spec_from_file_location('builder',repo/'tools/build_native_metal.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
deps=tuple(m.pinned_source(Path(plan['shader_sources']),d,False)for d in m.COMPILERS)
m.bundle_and_audit(build,'cara-metal-rom',True,True,deps,False,False,None,'frontend')
a=json.loads((build/'native-metal-audit.json').read_text());assert a['source_revision']==plan['revision']and a['cpu_jit_enabled']and not a['shader_jit_enabled']and not a['tracked_source_modified'];assert a['compiler_policy']['lto_configured']is False
metal=build/'bin/cara-metal-rom.app/Contents/MacOS/cara-metal-rom';gl=build/'bin/cara';assert b'CARA_PICA_COMPLETION_POLICY_REFERENCE\0'in metal.read_bytes()and b'CARA_PICA_COMPLETION_POLICY_REFERENCE\0'in gl.read_bytes()
assert subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD'],text=True).strip()==plan['revision']
result={'passed':True,'revision':plan['revision'],'metal_sha256':hashlib.sha256(metal.read_bytes()).hexdigest(),'gl_sha256':hashlib.sha256(gl.read_bytes()).hexdigest(),'actual_option_literal_in_both_binaries':True,'normal_fp_policy':'CMake/source fingerprint generatednormally; no header/state modifications; newgenuine normalboot only before runtime.','scope':'NewprivateMacengine/bundle/audit proof only; notactualflagactivation/gameplay/performance.'};(r/'BINARY-READY.json').write_text(json.dumps(result,indent=2)+'\n');print('PASS private Mac JIT Metal/OpenGL binary audit; no install/runtime')
