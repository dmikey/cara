import os,stat,time
from pathlib import Path
import replay_dual as d
import original_user_data as ud
PERSISTENT_ROOTS=('sdmc','nand','sysdata')
def persistent_inventory(guest):
    """Every guest-visible persistent byte; no metadata/time normalization."""
    result={};entries=0;total=0;deadline=time.monotonic()+90;last=[0.]
    def pulse():
        if time.monotonic()>deadline:raise TimeoutError('Private persistent inventory bound')
        if time.monotonic()-last[0]>=.5:d.base.quiet();last[0]=time.monotonic()
    def walk(path):
        nonlocal entries,total
        pulse();before=path.lstat();entries+=1
        if entries>25000:raise RuntimeError('Private persistent entry bound')
        mode=before.st_mode
        if stat.S_ISDIR(mode):
            with os.scandir(path) as scan:names=sorted(item.name for item in scan)
            value={'kind':'directory','children':{name:walk(path/name) for name in names}}
            with os.scandir(path) as scan:after_names=sorted(item.name for item in scan)
            if names!=after_names:raise RuntimeError('Private persistent directory changed during inventory')
        elif stat.S_ISREG(mode):
            total+=before.st_size
            if total>512*2**20:raise RuntimeError('Private persistent byte bound')
            value={'kind':'file','bytes':before.st_size,'sha256':ud.digest(path,pulse)}
        else:raise RuntimeError('Unexpected private persistent symlink/special entry: '+str(path))
        after=path.lstat()
        if (before.st_dev,before.st_ino,before.st_mode,before.st_size,before.st_mtime_ns)!=(after.st_dev,after.st_ino,after.st_mode,after.st_size,after.st_mtime_ns):
            raise RuntimeError('Private persistent entry changed during inventory')
        return value
    d.base.quiet()
    for root in PERSISTENT_ROOTS:
        path=guest/root
        try:path.lstat()
        except FileNotFoundError:result[root]={'kind':'absent'}
        else:result[root]=walk(path)
    d.base.quiet()
    return {'roots':result,'regular_bytes':total,'entries':entries,
            'scope':'All SDMC, NAND and sysdata regular bytes and directory/absence identity; no unreadable-as-empty, byte exclusions, content normalization or symlink following. Host mtimes/inodes checked stable within inventory but not compared between processes. Backend diagnostics, caches, logs and host configuration are outside guest persistent roots.'}
