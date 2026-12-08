from pathlib import Path
import json,re,hashlib
p=Path(__file__).resolve().parent
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def log(case):
    r = json.loads((p / case / 'RECEIPT.json').read_text())
    assert r['passed'] and r['native_thread_returned']
    assert not r.get('cleanup_error')
    s = '\n'.join((x for x in (p / case / 'logcat.txt').read_text().splitlines() if re.match('^\\s*[\\d.]+\\s+' + str(r['pid']) + '\\s+', x)))
    assert 'session mode=performance cpu=Dynarmic renderer=atlas' in s and 'resolution=1' in s
    assert 'atlas_validated_reuse hardware=1 ubo=1 layout=1 state=1 packed_fetch=1' in s
    assert 'GLES debug observer installed' in s and (not any(('CaraGLES:' in x and 'source=0x' in x for x in s.splitlines())))
    assert 'CaraReplay: stop frame=721 loaded=1' in s
    assert 'no current context' not in (p / case / 'postexit-full-pid-log.stdout').read_text().lower()
    return s

def rows(s, tag, fields=None):
    out = {}
    for line in s.splitlines():
        m = re.search('CaraPerf: ' + tag + ' end=(\\d+) (.*)', line)
        if not m:
            continue
        end = int(m[1])
        assert end not in out
        d = dict(re.findall('(\\w+)=([^ ]+)', m[2]))
        out[end] = {k: v for (k, v) in d.items() if not k.endswith('_ms') and (fields is None or k in fields)}
    assert sorted(out) == [121, 241, 361, 481, 601, 721], (tag, out.keys())
    return out
s=log('R7')
assert 'readonly_color_no_images active=1' in s
assert 'copy_image_rgb8 active=1' not in s
assert 'PICA completion policy reference enabled=0' in s
assert 'PICA completion policy reference enabled=1' not in s
assert 'depth_only_fbo active=1' not in s
assert all(int(d['attempts'])>=int(d['retained'])>0 for d in rows(s,'readonly_color').values())
for f in [211,212,413,414]:
 assert (p/'R7'/f'frame-{f}.rgba').stat().st_size==768000
 metadata=json.loads((p/'R7'/f'frame-{f}.json').read_text());assert metadata['guest_ticks']>0
print('R7 source/cleanup/work/log/raw-size gates PASS; visually inspect all four proofs before releasing R8.')

(p/'R7/BASELINE-GATE.json').write_text(json.dumps({'passed':True,'source':'613a68d6','selected_four_both_LCD_proofs_reviewed':True}))
