#!/usr/bin/env python3
"""Fail if the linked product or build graph contains excluded JIT facilities."""
import argparse
import hashlib
import json
import plistlib
import re
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser()
parser.add_argument('platform', choices=['mac', 'ios', 'simulator'])
parser.add_argument('--renderer', choices=['software', 'gles3'], default='software')
parser.add_argument('--build-dir', type=Path)
parser.add_argument('--store', action='store_true', help='Require release iOS settings before packaging')
args = parser.parse_args()
build = ROOT / 'work' / ('build-' + args.platform + ('-gles3' if args.renderer == 'gles3' else ''))
if args.build_dir:
    build = args.build_dir.resolve()
binary = build / 'bin' / ('cara-no-jit-probe' if args.platform == 'mac' else 'cara-ios.app/cara-ios')
# Stale platform guards can compile but select desktop GL requirements on iOS.
obsolete = re.compile(rb'\bCITRA_(?:IOS(?:_GLES|_HARDWARE_RENDERER)?|ENABLE_JIT|SOFTWARE_PRESENTATION|INTERPRETER_GUEST_DEBUG|NO_GUEST_DEBUGGER)\b')
source_files = [p for p in (ROOT / 'emulator/src').rglob('*') if p.suffix in ('.cpp', '.h', '.mm', '.txt')]
source_files.append(ROOT / 'emulator/externals/CMakeLists.txt')
for source in source_files:
    assert not obsolete.search(source.read_bytes()), 'Obsolete build switch in ' + str(source)
cache = (build / 'CMakeCache.txt').read_text()
if args.store:
    if (args.platform, args.renderer) != ('ios', 'gles3'):
        raise SystemExit('Expected the iOS GLES3 release target')
    required = {name: 'OFF' for name in (
        'CARA_ENABLE_JIT', 'CARA_INTERPRETER_GUEST_DEBUG', 'CARA_IOS_PUBLIC_SHARING',
        'CARA_IOS_PRIVATE_DLP', 'CARA_PRIVATE_IOS_METAL_LCD', 'CARA_PRIVATE_METAL_DRAWS',
        'CARA_PRIVATE_METAL_TRANSFERS', 'CARA_SOFTWARE_PRESENTATION')}
    required['CARA_IOS_HARDWARE_RENDERER'] = 'ON'
    flags = set(cache.splitlines())
    invalid = [key for key, value in required.items() if f'{key}:BOOL={value}' not in flags]
    if invalid:
        raise SystemExit('Release settings missing or incorrect: ' + ', '.join(invalid))
    app = binary.parent
    info = plistlib.loads((app / 'Info.plist').read_bytes())
    if info.get('CFBundleIdentifier') != 'com.dmikey.cara':
        raise SystemExit('Expected the public Cara app identifier')
    if info.get('NSBonjourServices') or info.get('NSLocalNetworkUsageDescription'):
        raise SystemExit('Unexpected private network metadata in the restricted release')
    for key in ('NSCameraUsageDescription', 'NSMicrophoneUsageDescription',
                'NSMotionUsageDescription', 'NFCReaderUsageDescription'):
        if not isinstance(info.get(key), str) or not info[key].strip():
            raise SystemExit('Missing device permission explanation: ' + key)
    manifest = plistlib.loads((app / 'PrivacyInfo.xcprivacy').read_bytes())
    if not any(item.get('NSPrivacyAccessedAPIType') == 'NSPrivacyAccessedAPICategoryUserDefaults'
               and 'CA92.1' in item.get('NSPrivacyAccessedAPITypeReasons', [])
               for item in manifest.get('NSPrivacyAccessedAPITypes', [])):
        raise SystemExit('Missing privacy declaration for app preferences')
    product = binary.read_bytes()
    markers = (b'CARA_HUD_CHECK', b'CARA_PICA_REUSE_WORDS',
               b'CARA_PICA_DRAW_IO', b'CARA_TIMING_BORROW_TIMER')
    if any(marker in product for marker in markers):
        raise SystemExit('Private status test or performance experiment present in release')
assert 'CARA_ENABLE_JIT:BOOL=OFF' in cache, 'JIT is not disabled in the cache'
assert ('CARA_SOFTWARE_PRESENTATION:BOOL=' + ('ON' if args.renderer == 'software' else 'OFF')) in cache
commands = (build / 'build.ninja').read_text()
for excluded in ['arm/dynarmic/arm_dynarmic.cpp.o', 'shader/shader_jit_x64.cpp.o']:
    assert excluded not in commands, 'Unexpected JIT object: ' + excluded
symbols = subprocess.check_output(['nm', str(binary)], text=True)
forbidden = re.findall(r'^.*(?:ARM_Dynarmic|JitX64Engine| _mmap$| _mprotect$| _vm_protect$).*$', symbols, re.M)
assert not forbidden, 'Unexpected JIT/executable-memory symbols: ' + repr(forbidden)
libraries = subprocess.check_output(['otool', '-L', str(binary)], text=True)
for line in libraries.splitlines()[1:]:
    lib = line.strip().split(' (')[0]
    assert lib.startswith(('/System/Library/', '/usr/lib/')), 'Non-system dynamic dependency: ' + lib
report = {'source_revision': subprocess.check_output(['git','rev-parse','HEAD'],cwd=ROOT,text=True).strip(), 'binary_sha256': hashlib.sha256(binary.read_bytes()).hexdigest(), 'platform': args.platform, 'jit_enabled': False, 'software_presentation': args.renderer == 'software', 'renderer': args.renderer,
          'forbidden_symbols': forbidden, 'linkage': 'static emulator; Apple system libraries dynamic'}
(build / 'no-jit-audit.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
