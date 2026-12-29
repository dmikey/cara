"""Import paired Apple startup runs only after the shared two-screen qualification."""
import json
from pathlib import Path
import sys

from game_evidence import add, DB
from qualify_apple_warmup import qualify, read

def import_pairs(paths, database=DB):
    approved = qualify(paths)
    db = json.loads(database.read_bytes()) if database.exists() else {}
    for index, folder in enumerate(paths):
        key, mode, metrics = read(folder)
        hardware, title, fingerprint = key[:3]
        data = json.loads((folder / 'RESULT.json').read_bytes())
        window = data['slices']['1-960']
        row = dict(hardware=hardware, scene='startup', source=fingerprint, revision=fingerprint[:8],
                   cpu='FastInterp', renderer='GLES', clock=100, scale=1, first=1, intervals=960,
                   cache='warm', pair=index//2+1, predictive=mode=='1', first_pica_ms=round(metrics[0],3),
                   wall_ms=round(window['mean_ms'],4), thread_ms=window['owner_cpu_ms'],
                   process_ms=window['process_cpu_ms'], gpu_wait_ms=None, gpu_ms=None,
                   submission_ms=None, peak_mib=None, shader_ms=None, regression=None,
                   pacing=dict(p50=window['p50_ms'], p99=window['p99_ms'], worst=window['worst_ms'],
                               worst_offset=window['worst_refresh']-1),
                   boot='refreshes observed', gameplay='untested', top='matched control',
                   bottom='matched control', checkpoints=[600,960],
                   recommendation='predictive warmup' if mode=='1' else None)
        add(db, f'{title:016X}', row)
    temp = database.with_suffix('.tmp')
    temp.write_text(json.dumps(db,sort_keys=True,indent=2,allow_nan=False)+'\n')
    temp.replace(database)
    print(approved)

if __name__ == '__main__':
    import_pairs(list(map(Path,sys.argv[1:])))
