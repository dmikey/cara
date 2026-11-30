"""SOURCE ONLY: one bounded read-only preparation, no source/app/build mutation.
Requires independent source review, explicit exact preparation release, and the
actual component PASS gate. Produces a single new engine build READY, not release.
"""
from pathlib import Path
import hashlib
import json
import os
import re
import time
import build_engine as b

HERE=Path(__file__).resolve().parent
OLD=HERE.parent/'cara-m1-allocation-caller-attribution-20261130/depth-staging-candidate'
PARENT='680a138218fe532a0ef110e50c23a47b98ea84a7'
DRAFT='7908fb0741336ad13f5d5a33afd7a526b2ba481b6e6556fdd8739ab74cd42b97'
OLD_BINARY_READY='eb956b47a91d9ed5ccbaaf3f702580961f5a9c7d5578b2b67da030e226761293'
OLD_BUILD_READY='bd7b160294e0f9c522e88ffc7e1ca6dcfa282dca18fd212f1e7210d7b5624f17'

def main():
    source_inventory=HERE/'ENGINE-BUILD-SOURCE.json'
    assert json.loads((HERE/'PREPARE-BUILD-RELEASE.json').read_text())=={
        'released':True,'source_inventory_sha256':b.sha(source_inventory)}
    inventory=json.loads(source_inventory.read_text())
    for name,want in inventory['files'].items():assert b.sha(HERE/name)==want,name
    out=HERE/'prepare-build-attempt-1';out.mkdir()
    result={'passed':False,'scope':'Read-only bounded source/build-product binding; no compiler/source mutation/app/device/native execution.',
            'source_inventory_sha256':b.sha(source_inventory)}
    try:
        ready=json.loads((HERE/'ENGINE-BUILD-TEMPLATE.json').read_text())
        end=time.monotonic()+180;last=[0.0]
        def pulse():
            if time.monotonic()>end:raise TimeoutError('Prepare build binding exceeded180s')
            if time.monotonic()-last[0]>=.5:b.guard(ready,deadline=end);last[0]=time.monotonic()
        b.guard(ready,deadline=end)
        assert b.sha(HERE/'SOURCE-DRAFT.json',pulse)==DRAFT
        assert b.sha(OLD/'ENGINE-BINARY-READY.json',pulse)==OLD_BINARY_READY
        assert b.sha(OLD/'ENGINE-BUILD-READY.json',pulse)==OLD_BUILD_READY
        parent=json.loads((OLD/'ENGINE-BINARY-READY.json').read_text())
        baseline=json.loads((OLD/'ENGINE-BUILD-READY.json').read_text())
        draft=json.loads((HERE/'SOURCE-DRAFT.json').read_text())
        gate=json.loads((HERE/'COMPONENT-GATE.json').read_text())
        assert gate['passed'] and gate['candidate_source_draft_sha256']==DRAFT
        assert gate['component_ready_path']=='component/COMPONENT-ATTEMPT3-READY.json'
        assert gate['component_result_path']=='component/attempt-3/RESULT.json'
        component_ready=HERE/gate['component_ready_path'];component_result=HERE/gate['component_result_path']
        assert gate['component_ready_sha256']==b.sha(component_ready,pulse)
        assert gate['component_result_sha256']==b.sha(component_result,pulse)
        assert json.loads(component_result.read_text())['passed']
        original_header=HERE/'component/attempt-1/real-production-header-typecheck.json'
        assert b.sha(original_header,pulse)=='7e733d4aa6078ee8ab08770941ddde9ed7184575f9bda2ba9ceb368572450dff'
        header_receipt=json.loads(original_header.read_text())
        assert header_receipt['passed'] and header_receipt['exit']==0 and header_receipt['reaped']
        assert header_receipt['group_empty'] and header_receipt['cleanup']==[]
        original_failure=HERE/'component/attempt-1/RESULT.json'
        original_result=json.loads(original_failure.read_text())
        assert original_result['passed'] is False
        assert original_result['stages']==[{'name':'real-production-header-typecheck','receipt_sha256':b.sha(original_header,pulse)}]
        original_off=HERE/'component/attempt-2/fixture-OFF.json'
        assert b.sha(original_off,pulse)=='1610b74f0086fdbf91fa991561bab5a593ef35f3f6af515cc708acc16806e685'
        off_receipt=json.loads(original_off.read_text())
        assert off_receipt['passed'] and off_receipt['exit']==0 and off_receipt['reaped']
        assert off_receipt['group_empty'] and off_receipt['cleanup']==[]
        original_failure2=HERE/'component/attempt-2/RESULT.json'
        assert b.sha(original_failure2,pulse)=='1204d7bcc349dc429788413b594f5f1b6f3b0b012337824ff505790aecaef0d4'
        assert json.loads(original_failure2.read_text())['passed'] is False
        assert parent['passed'] and parent['revision']==draft['parent']==ready['engine_revision']==PARENT
        assert len(draft['files'])==3
        S=Path(ready['engine_source']);B=Path(ready['build_dir'])
        bound={}
        def bind(path,expected=None):
            path=Path(path);digest=b.sha(path,pulse)
            if expected is not None:assert digest==expected,str(path)
            bound[str(path.resolve())]=digest;return digest
        seq=[0]
        def git(*args):
            left=min(30,end-time.monotonic());assert left>0
            n='git-'+str(seq[0]);seq[0]+=1
            b.phase({'name':n,'kind':'READONLY_PREPARE_GIT','argv':['/usr/bin/git',*args],
                     'timeout_seconds':left},ready,out)
            return (out/(n+'.log')).read_text().strip()
        assert git('rev-parse','HEAD')==PARENT
        assert not git('status','--porcelain','--untracked-files=normal')
        assert not git('for-each-ref','--format=%(refname)','refs/heads/'+ready['branch'])
        # Retain every prior approved compiler/tool/source binding. Only the
        # parent depth candidate's exact source afterimages override old hashes.
        for name,want in baseline['bound_files'].items():
            path=Path(name)
            if path.is_relative_to(S) and not path.is_relative_to(B):
                rel=str(path.relative_to(S))
                if rel in parent['source_files']:want=parent['source_files'][rel]['after']
                bind(path,want)
            elif not path.is_relative_to(OLD) and not path.is_relative_to(B):
                bind(path,want)
        for rel,pair in parent['source_files'].items():bind(S/rel,pair['after'])
        for rel,pair in draft['files'].items():
            target=S/rel
            if pair['before']:bind(target,pair['before'])
            else:assert not target.exists()
            bind(HERE/'production-overlay'/rel,pair['after'])
        # All code/metadata used by this one preparation and build is bound.
        for rel in inventory['files']:bind(HERE/rel)
        for path in [HERE/'COMPONENT-GATE.json',component_ready,component_result,original_header,
                     original_failure,original_off,original_failure2,OLD/'ENGINE-BINARY-READY.json',
                     OLD/'ENGINE-BUILD-READY.json'] :bind(path)
        for label,item in parent['binaries'].items():bind(item['path'],item['sha256'])
        for rel in ready['archive_files']:bind(B/rel)
        bind(B/ready['fingerprint_header_relative'],parent['generated_header_sha256'])
        fp=re.fullmatch(r'#define CARA_STATE_FINGERPRINT "([a-f0-9]{64})"\s*',
                        (B/ready['fingerprint_header_relative']).read_text())[1]
        assert fp==parent['state_fingerprint']
        for audit_name in ['native-metal-audit.json','native-cpu-jit-audit.json']:
            audit=json.loads((B/audit_name).read_text());assert audit['source_revision']==PARENT
        metal=json.loads((B/'native-metal-audit.json').read_text())
        assert metal['runtime_shader_compilers']==parent['runtime_shader_compilers']
        assert metal['runtime_metal_libraries']==parent['runtime_metal_libraries']
        assert metal['cpu_jit_enabled'] and not metal['shader_jit_enabled']
        app=B/'bin/cara-metal-rom.app';links={};files=0;total=0
        for path in sorted(app.rglob('*')):
            pulse()
            if path.is_symlink():links[str(path.relative_to(B))]=os.readlink(path);continue
            if path.is_dir():continue
            assert path.is_file()
            files+=1;total+=path.stat().st_size
            assert files<=10000 and total<=1024**3
            bind(path)
        for name,want in parent['runtime_metal_libraries'].items():
            bind(app/'Contents/Resources'/name,want)
        lane=Path(ready['lane_object']);old_object=bind(lane)
        ready.update(status='ACTUAL_BOUND_READY_UNRELEASED_COMPONENT_PASSED',
                     runner_sha256=b.sha(HERE/'build_engine.py'),bound_files=bound,
                     source_draft_sha256=DRAFT,original_binaries=parent['binaries'],
                     original_fingerprint=fp,old_lane_object_sha256=old_object,
                     original_runtime_shader_compilers=parent['runtime_shader_compilers'],
                     original_app_symlinks=links,preparation_sha256=None)
        assert not git('status','--porcelain','--untracked-files=normal')
        b.guard(ready,deadline=end)
        # Recheck all prepared bindings after the last guard, with live pulses.
        for name,want in bound.items():assert b.sha(name,pulse)==want,name
        destination=HERE/'ENGINE-BUILD-READY.json'
        with destination.open('x') as stream:stream.write(json.dumps(ready,indent=2)+'\n')
        result.update(passed=True,ready_sha256=b.sha(destination),bound_files=len(bound),
                      app_files=files,app_regular_bytes=total,app_symlinks=links,
                      native_or_build_released=False)
    except BaseException as error:result['error']=repr(error)
    finally:b.write(out/'RESULT.json',result)
    print(json.dumps(result));return 0 if result['passed'] else 1

if __name__=='__main__':raise SystemExit(main())
