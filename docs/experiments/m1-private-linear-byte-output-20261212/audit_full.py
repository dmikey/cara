from pathlib import Path
import json,subprocess,re,hashlib
r=Path(__file__).resolve().parent;p=json.loads((r/'FULL-COMPONENT-PLAN.json').read_text());b=Path(p['native_argv'][0]);loads=subprocess.check_output(['/usr/bin/otool','-L',str(b)],text=True,timeout=5);imports=subprocess.check_output(['/usr/bin/nm','-u',str(b)],text=True,timeout=5)
assert not re.search(r'libSDL|SDL2|SDL3',loads,re.I),'Unused SDL loader still present'
assert not re.search(r'\b_SDL\w*',imports),'SDL imports remain; cannot drop a required dependency'
assert '/Metal.framework/' in loads and '_MTLCreateSystemDefaultDevice' in imports,'Required Metal dependency missing'
assert '/Foundation.framework/' in loads and '_OBJC_CLASS_$_NSURL' in imports,'Required Foundation dependency missing'
summary={'passed':True,'binary_sha256':hashlib.sha256(b.read_bytes()).hexdigest(),'load_commands':loads.splitlines()[1:],'SDL_imports':0,'Metal_create_device_import':True,'scope':'Read-only Mach-O audit, not native/GPU execution.'};(Path(p['attempt'])/'LOADER-AUDIT.json').write_text(json.dumps(summary,indent=2)+'\n')
