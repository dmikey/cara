"""Read-only original installed-data inventory; never copies or writes user files."""
import hashlib
import json
import os
from pathlib import Path
import stat
import time

def digest(path, pulse):
    value=hashlib.sha256()
    with Path(path).open('rb') as stream:
        for block in iter(lambda:stream.read(2**20),b''):
            value.update(block);pulse()
    return value.hexdigest()

def snapshot(installed_apps, guard, limits):
    deadline=time.monotonic()+limits['seconds'];last=[0.0]
    def pulse():
        if time.monotonic()>deadline:raise TimeoutError('Original user-data inventory deadline')
        if time.monotonic()-last[0]>=.5:guard();last[0]=time.monotonic()
    guard();aliases={};roots={};total_bytes=0;entries_count=0
    for name,record in sorted(installed_apps.items()):
        manifest=Path(record['manifest'])
        if not manifest.is_file() or digest(manifest,pulse)!=record['sha256']:
            raise RuntimeError('Installed manifest changed/missing: '+name)
        value=json.loads(manifest.read_text())
        root=Path(value['user_dir']).expanduser().absolute()
        if root!=Path(record['user_dir']).expanduser().absolute():
            raise RuntimeError('Installed original user directory changed: '+name)
        info=root.lstat() # Missing/unreadable is an error, never an empty tree.
        target=os.readlink(root) if stat.S_ISLNK(info.st_mode) else None
        resolved=root.resolve(strict=True)
        if not resolved.is_dir():raise RuntimeError('Original user root is not a directory')
        aliases[name]={'path':str(root),'resolved':str(resolved),'root_symlink':target}
        roots.setdefault(str(resolved),{})
    for rootname,inventory in sorted(roots.items()):
        root=Path(rootname)
        def walk(folder):
            nonlocal entries_count,total_bytes
            pulse()
            with os.scandir(folder) as iterator:items=sorted(iterator,key=lambda entry:entry.name)
            names=[entry.name for entry in items]
            for entry in items:
                pulse();path=Path(entry.path);relative=str(path.relative_to(root))
                before=path.lstat();entries_count+=1
                if entries_count>limits['entries']:raise RuntimeError('Original data entry bound exceeded')
                if stat.S_ISLNK(before.st_mode):
                    target=os.readlink(path)
                    inventory[relative]={'kind':'symlink','target':target}
                    after=path.lstat()
                    if (before.st_dev,before.st_ino,before.st_mode,before.st_size,before.st_mtime_ns)!=(after.st_dev,after.st_ino,after.st_mode,after.st_size,after.st_mtime_ns) or os.readlink(path)!=target:
                        raise RuntimeError('Original symlink changed while inventoried')
                elif stat.S_ISDIR(before.st_mode):
                    inventory[relative]={'kind':'directory'};walk(path)
                elif stat.S_ISREG(before.st_mode):
                    total_bytes+=before.st_size
                    if total_bytes>limits['bytes']:raise RuntimeError('Original data byte bound exceeded')
                    checksum=digest(path,pulse);after=path.lstat()
                    if (before.st_dev,before.st_ino,before.st_size,before.st_mtime_ns)!=(after.st_dev,after.st_ino,after.st_size,after.st_mtime_ns):
                        raise RuntimeError('Original file changed while inventoried')
                    inventory[relative]={'kind':'file','bytes':before.st_size,
                                         'mtime_ns':before.st_mtime_ns,'sha256':checksum}
                else:raise RuntimeError('Unsupported original user-data entry: '+relative)
            with os.scandir(folder) as iterator:after_names=sorted(entry.name for entry in iterator)
            if names!=after_names:raise RuntimeError('Original directory changed while inventoried')
        walk(root)
    result={'aliases':aliases,'roots':roots,'regular_file_bytes':total_bytes,
            'entries':entries_count,'rom_payload_byte_exclusions':[],
            'scope':'All regular bytes and symlink identity; child symlinks are not followed; resolved original roots deduplicated. No user-file copies/mutation. atime excluded.'}
    if len(json.dumps(result).encode())>limits['json_bytes']:raise RuntimeError('Original data JSON bound exceeded')
    guard();return result

def verify(ready, guard):
    record=ready['original_user_data'];path=Path(record['path'])
    if digest(path,guard)!=record['sha256']:raise RuntimeError('Original data baseline changed')
    baseline=json.loads(path.read_text())
    actual=snapshot(ready['installed_apps'],guard,record['limits'])
    if actual!=baseline:raise RuntimeError('Original installed user data changed')
    return {'passed':True,'baseline_sha256':record['sha256'],
            'regular_file_bytes':actual['regular_file_bytes'],'entries':actual['entries'],
            'scope':'Read-only full comparison outside native timing; no unreadable-as-empty or ROM-byte exclusions.'}
