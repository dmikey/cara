"""SOURCE ONLY until root review: read-only bindings and original-data snapshot, no native."""
import hashlib
import json
from pathlib import Path
import shutil
import sys
import time
sys.dont_write_bytecode=True
sys.path.insert(0,'/Users/derekanderson/Documents/Codex/2026-11-02/can-you-get-the-latest-citra-3/outputs/cara-m1-jit-metal-current-20261125')
import replay_dual as d
import original_user_data

HERE=Path(__file__).resolve().parent
R=Path('/Volumes/Fast/CaraBuild/cara-m1-metal-results-20261127.noindex')
SOURCE=Path('/Volumes/Fast/CaraBuild/cara-m1-jit-metal-current-20261125')
OUT=HERE/'PUBLISHED-BUFFER-SOURCE-READY.json'
def write(path,value):path.write_text(json.dumps(value,indent=2)+'\n')
def main():
    assert not OUT.exists() and not (HERE/'original-user-data.json').exists()
    inputs=json.loads((HERE/'PREPARE-INPUTS.json').read_text())
    review=json.loads((HERE/'PREPARE-SOURCE-REVIEW.json').read_text())
    assert review['passed']
    def sha(path,pulse=None):
        result=hashlib.sha256()
        with Path(path).open('rb') as stream:
            for chunk in iter(lambda:stream.read(2**20),b''):
                result.update(chunk)
                if pulse:pulse()
        return result.hexdigest()
    for name,want in review['files'].items():assert sha(HERE/name)==want,name
    assert review['prepare_inputs_sha256']==sha(HERE/'PREPARE-INPUTS.json')
    end=time.monotonic()+180;last=[0.0]
    def pulse():
        if time.monotonic()>end:raise TimeoutError('Runtime binding inventory exceeded180s')
        if time.monotonic()-last[0]>=.5:d.base.quiet();last[0]=time.monotonic()
    d.base.quiet();assert shutil.disk_usage(HERE).free>=4*2**30
    base=Path(inputs['base_ready']['path']);assert sha(base,pulse)==inputs['base_ready']['sha256']
    v=json.loads(base.read_text())
    binary_path=Path(inputs['binary_ready']['path']);assert sha(binary_path,pulse)==inputs['binary_ready']['sha256']
    binary=json.loads(binary_path.read_text());assert binary['passed'] and not binary['runtime_released']
    build_result=json.loads(Path(inputs['engine_result']['path']).read_text())
    assert sha(inputs['engine_result']['path'],pulse)==inputs['engine_result']['sha256']
    assert build_result['passed'] and build_result['revision']==binary['revision']
    for path,want in inputs['gate_files'].items():
        assert sha(path,pulse)==want and json.loads(Path(path).read_text())['passed'],path
    # Only the two reviewed build audits may differ from the parent inventory.
    for name,want in v['harness_hashes'].items():
        if name == binary['generated_header']:
            assert sha(name,pulse)==binary['generated_header_sha256']
            v['harness_hashes'][name]=binary['generated_header_sha256']
        elif name in inputs['mutable_audits']:
            override=inputs['mutable_audits'][name]
            assert sha(name,pulse)==override['sha256']
            assert json.loads(Path(name).read_text())==build_result[override['result_key']]
            v['harness_hashes'][name]=override['sha256']
        else:assert sha(name,pulse)==want,name
    for name,want in list(v['source_hashes'].items()):
        changed=binary['source_files'].get(name)
        if changed:
            assert changed['before']==want
            want=changed['after'];v['source_hashes'][name]=want
        assert sha(SOURCE/name,pulse)==want,name
    for name,changed in binary['source_files'].items():
        if changed['before'] is None:
            assert name not in v['source_hashes']
            assert sha(SOURCE/name,pulse)==changed['after'];v['source_hashes'][name]=changed['after']
    v['gate_hashes']={str(Path(name) if Path(name).is_absolute() else R/name):want
                      for name,want in v['gate_hashes'].items()}
    for name,want in v['gate_hashes'].items():assert sha(name,pulse)==want and json.loads(Path(name).read_text())['passed']
    revision,binaries,audits=d.signin(SOURCE/'work/m1-jit-dual',SOURCE)
    assert revision==binary['revision']
    for backend,path in binaries.items():assert str(path)==binary['binaries'][backend]['path'] and sha(path,pulse)==binary['binaries'][backend]['sha256']
    v['revision']=revision;v['binaries']=binary['binaries']
    assert sha(binary['generated_header'],pulse)==binary['generated_header_sha256']
    v['harness_hashes'][binary['generated_header']]=binary['generated_header_sha256']
    v['runner_sha256']=sha(HERE/'matched_published_buffers.py')
    for name,want in review['files'].items():v['harness_hashes'][str(HERE/name)]=want
    v['harness_hashes'][str(HERE/'PREPARE-SOURCE-REVIEW.json')]=sha(HERE/'PREPARE-SOURCE-REVIEW.json')
    v['harness_hashes'][str(HERE/'PREPARE-INPUTS.json')]=sha(HERE/'PREPARE-INPUTS.json')
    for name,want in inputs['gate_files'].items():
        v['harness_hashes'][name]=want;v['gate_hashes'][name]=want
    for backend,case in [('metal','metal-off-2'),('gl','gl-final')]:
        folder=R/'native-segments-ledger-matched-1'/case
        v['references'][backend]={'folder':str(folder),'case_file':str(folder/'CASE.json'),'case_key':[]}
        guest=folder/'guest';paths=[folder/'CASE.json',guest/'native-replay-ledger.csv']
        for frame in d.CAPTURES:
            if backend=='metal':paths.extend(q for q in d.base.checkpoint(guest,frame).rglob('*') if q.is_file())
            else:paths.extend([guest/f'native-frame-{frame}.json',guest/f'native-frame-{frame}.rgba'])
        paths.extend(q for q in (guest/'sdmc').rglob('*') if q.is_file())
        for path in paths:
            actual=sha(path,pulse)
            if str(path) in v['harness_hashes']:assert actual==v['harness_hashes'][str(path)]
            v['harness_hashes'][str(path)]=actual
    preset=R/'PRIVATE-PERFORMANCE-PRESET.json'
    assert sha(preset,pulse)==inputs['preset_sha256'];v['harness_hashes'][str(preset)]=inputs['preset_sha256']
    rom=Path(v['rom']['path']);assert sha(rom,pulse)==v['rom']['sha256']
    d.base.ROM=rom;assert list(d.base.rom_identity())==v['rom']['identity']
    v['installed_apps']=inputs['installed_apps']
    for record in v['installed_apps'].values():
        assert sha(record['manifest'],pulse)==record['sha256']
        v['harness_hashes'][record['manifest']]=record['sha256']
    # Outside any native timing: all regular bytes, deduplicated resolved roots.
    snapshot=original_user_data.snapshot(v['installed_apps'],d.base.quiet,inputs['user_data_limits'])
    original=HERE/'original-user-data.json';write(original,snapshot)
    v['original_user_data']={'path':str(original),'sha256':sha(original),'limits':inputs['user_data_limits']}
    v['harness_hashes'][str(original)]=sha(original)
    v['scope']=inputs['scope'];v['mode']='ONE six-case matched published buffer experiment; runtime not released by preparation'
    v['binary_ready_sha256']=sha(binary_path);v['source_ready_preparer_sha256']=sha(Path(__file__))
    v['activation_scope']='Cumulative wholeprocess reuse only, no ROI-local reuse or causal per-call CPU claim'
    d.base.quiet();assert shutil.disk_usage(HERE).free>=4*2**30
    write(OUT,v);print('READY',sha(OUT),'NO RELEASE/NATIVE')
if __name__=='__main__':main()
