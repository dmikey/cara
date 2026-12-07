#!/usr/bin/env python3
"""Bound current-main private native JIT builds, matched Luigi normal boot and dual LCDs."""
import argparse, csv, hashlib, json, math, os, re, signal, statistics, struct, subprocess, sys, time, zlib
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import warm_bracket as warm
assert Path(warm.__file__).resolve()==HERE/"warm_bracket.py"
assert Path(warm.base.__file__).resolve()==HERE/"replay.py"
base=warm.base

FRAMES=3000
CAPTURES=(800,1600,2400,3000)
WINDOW=(2400,2800)
PRESSES=tuple(range(60,2851,150))
SEQUENCE=(("gl-1","gl"),("metal-1","metal"),("metal-2","metal"),("gl-2","gl"))
WORK=("draw_requests","command_lists","display_transfers","texture_copies","fills",
      "software_vertex_draws","skipped_draws")
STATE=("ticks","global_ticks","pc0","pc1","pc2","pc3")+WORK
CLOCKS=("owner_cpu_ns","process_cpu_ns")
FIELDS=("refresh","elapsed_ns",*CLOCKS,*STATE)

def read(path):return json.loads(path.read_text())
def write(path,obj):path.write_text(json.dumps(obj,indent=2)+"\n")
def sha(path):return base.sha(path)
def hash_bytes(b):return hashlib.sha256(b).hexdigest()

def host_flags(backend,source,guest,diagnostic=False,retile=False):
    env={k:v for k,v in os.environ.items() if not k.startswith("CARA_")}
    env.update(CARA_USER_DIR=str(guest),CARA_CPU_BACKEND="jit",
               CARA_NATIVE_DIAGNOSTICS="1",CARA_NATIVE_REPLAY_LEDGER="1",
               CARA_NATIVE_SCRIPT_ONLY_INPUT="1",CARA_MAX_SPEED_PERCENT="100")
    if backend=="metal":
        env.update(CARA_PROFILE_GUEST_CPU_PERCENT="100",CARA_COMPAT_CAPTURE_INTERVAL="800",
            CARA_PAUSE_ON_FOCUS_LOSS="0", CARA_MAC_METAL_LEARN="0",CARA_METAL_PIPELINE_LEARNING="0",
            CARA_METAL_FRAME_COST=str(int(diagnostic)), CARA_METAL_EARLY_PROFILE=str(int(diagnostic)),
            CARA_METAL_VERTEX_FALLBACK="0", CARA_METAL_RUNTIME_TEV="1",CARA_METAL_GENERAL_FRAGMENT="1",
            CARA_METAL_DIRECT_EXPORT_CONSUMPTION="0",CARA_METAL_RETIRE_CACHED_INPUTS_AT_RECORD="0",
            CARA_METAL_COLOR_EXPORT_IN_PLACE="0",CARA_METAL_REUSE_PREVIOUS_VS_UNIFORM="0",
            CARA_METAL_FUSED_RETILE_RESTORE=str(int(retile)),
            CARA_METAL_QUEUE_POLICY_REPORT="1")
    else:
        normal=read(source/"tools/mac_runtime.json")
        env.update(normal)
        env.update(CARA_USER_DIR=str(guest),CARA_CPU_BACKEND="jit",CARA_NATIVE_DIAGNOSTICS="1",
            CARA_NATIVE_REPLAY_LEDGER="1",CARA_NATIVE_SCRIPT_ONLY_INPUT="1",
            CARA_NATIVE_BENCHMARK="1",CARA_NATIVE_BENCHMARK_WARMUP="2400",
            CARA_NATIVE_BENCHMARK_FRAMES=str(FRAMES),
            CARA_NATIVE_CAPTURE_FRAMES=",".join(map(str,CAPTURES)),
            CARA_NATIVE_TIMING_COUNTERS=str(int(diagnostic)),
            CARA_NATIVE_PROFILE_SNAPSHOT="0",CARA_NATIVE_END_GL_ERROR_CHECK="1",
            CARA_NATIVE_GL_ERROR_AUDIT="1",CARA_NATIVE_SHADER_CACHE="1",
            CARA_GL_QUEUE_RECORD_DELETION="0",CARA_MAX_SPEED_PERCENT="100",
            CARA_NATIVE_LOCK_WINDOW="1",CARA_NATIVE_EXPECT_DRAWABLE_WIDTH="800",
            CARA_NATIVE_EXPECT_DRAWABLE_HEIGHT="960")
    return env


def read_ledger(guest,backend):
    with (guest/"native-replay-ledger.csv").open(newline="") as stream:
        reader=csv.DictReader(stream)
        if set(reader.fieldnames)!=set(FIELDS):raise RuntimeError("Incorrect shared ledger schema")
        rows=[{k:int(v) for k,v in r.items()} for r in reader]
    end=rows[-1]["refresh"]
    if end not in ((FRAMES,) if backend=="metal" else (FRAMES,FRAMES+1)):
        raise RuntimeError(f"Unexpected final refresh {end}")
    if [r["refresh"] for r in rows]!=list(range(end+1)):
        raise RuntimeError("Ledger incomplete or duplicated")
    if rows[0]["elapsed_ns"]!=0 or any(r["elapsed_ns"]<=0 for r in rows[1:]):
        raise RuntimeError("Refresh timing invalid")
    for key in (*WORK,*CLOCKS):
        a=[r[key] for r in rows]
        if any(b<a1 for a1,b in zip(a,a[1:])) or a[0]<0:raise RuntimeError(f"Nonmonotonic {key}")
    if any(rows[-1][key]!=rows[0][key] for key in ("software_vertex_draws","skipped_draws")):
        raise RuntimeError("Replay counted software vertex fallback or omitted guest draw work")
    if not all(rows[-1][key]>rows[0][key] for key in WORK[:4]):
        raise RuntimeError("Replay failed to exercise realistic guest work")
    return rows

def stats(rows):
    start,stop=WINDOW; count=stop-start
    vals=[r["elapsed_ns"]/1e6 for r in rows[start+1:stop+1]]
    ordered=sorted(vals)
    peak=max(vals); worst=vals.index(peak)+start+1
    rolling=max((statistics.mean(vals[i:i+120]),i+start+120) for i in range(count-119))
    return dict(mean=statistics.mean(vals),p50=statistics.median(vals),p99=ordered[math.ceil(.99*count)-1],
                max=peak,worst_refresh=worst,worst_rolling_120=rolling[0],worst_rolling_end=rolling[1],
                owner_cpu_ms_per_refresh=(rows[stop][CLOCKS[0]]-rows[start][CLOCKS[0]])/count/1e6,
                process_cpu_ms_per_refresh=(rows[stop][CLOCKS[1]]-rows[start][CLOCKS[1]])/count/1e6,
                work={key:rows[stop][key]-rows[start][key] for key in WORK})

def rgb_gl(guest,frame):
    stem=guest/f"native-frame-{frame}"
    meta=read(Path(str(stem)+".json")); raw=Path(str(stem)+".rgba").read_bytes()
    w,h=meta["width"],meta["height"]
    if (w,h) not in ((400,480),(800,960)) or len(raw)!=w*h*4:
        raise RuntimeError("Unrecognized native GL capture layout")
    if not meta["png_written"] or meta["guest_cpu_percent"]!=100:
        raise RuntimeError("GL capture witness invalid")
    scale=w//400
    rgb=bytearray()
    for y in range(480):
        for x in range(400):
            i=4*((y*scale+scale//2)*w+x*scale+scale//2)
            rgb.extend(raw[i:i+3])
    return bytes(rgb),{"width":w,"height":h,"scale":scale,"source_sha256":hash_bytes(raw)}

def rgb_metal(guest,frame):
    d=base.checkpoint(guest,frame)
    # The prior parser checks frame format, origin, panel rects and stride.
    base.panels(d)
    meta=read(d/"metal-benchmark-frame.json");raw=(d/"metal-benchmark-frame.bgra").read_bytes()
    rgb=bytearray()
    for y in range(480):
        for x in range(400):
            i=y*meta["row_stride"]+4*x
            rgb.extend((raw[i+2],raw[i+1],raw[i]))
    return bytes(rgb),{"width":400,"height":480,"scale":1,"source_sha256":hash_bytes(raw)}

def pixels(rgb):
    return {"top":rgb[:400*240*3],
            "bottom":b"".join(rgb[(y*400+40)*3:(y*400+360)*3] for y in range(240,480))}

def png(path,rgb,w=400,h=480):
    def chunk(tag,data):return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data)&0xffffffff)
    data=b"".join(b"\0"+rgb[y*w*3:(y+1)*w*3] for y in range(h))
    path.write_bytes(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+
                     chunk(b"IDAT",zlib.compress(data,4))+chunk(b"IEND",b""))

def summarize(guest,log,case,folder):
    backend=case["backend"]
    expected=[(f,a) for p in PRESSES for f,a in ((p,"down"),(p+6,"up"))]
    seen=[(int(f),a) for f,a in re.findall(r"^INPUT frame=(\d+) (down|up) A(?: 0 0)?$",log,re.MULTILINE)]
    if seen!=expected or "Opened SDL audio device" not in log:
        raise RuntimeError("Input/audio witness missing or mismatched")
    if backend=="metal":
        if not all(x in log for x in ("CPU_BACKEND jit jit_cores=4","GUEST_TIMING clock=100 p3d=0 ppf=0 soft_knee=0 bounded_pacing=0 speed_limit=1 max_speed=100",
                                      "TITLE 4000000055f00",f"RESULT frames={FRAMES} presented={FRAMES} captured=1")):
            raise RuntimeError("Metal full guest/render settings witness invalid")
    else:
        settings=read(guest/"native-settings.json")
        required=dict(guest_cpu_percent=100,maximum_speed_percent=100,use_cpu_jit=True,use_shader_jit=False,use_gles=False,use_hw_renderer=True,use_hw_shader=True,resolution_factor=1)
        if any(settings.get(key)!=value for key,value in required.items()) or not all((read(guest/"native-end-gl-error.json")["passed"],"Native load result: 0" in log)):
            raise RuntimeError("GL work/clock/presentation/error setting witness invalid")
        if not settings["diagnostic_clock"]["all_active_timers_match_target"]:
            raise RuntimeError("Guest clock timers failed to match")
        case["gl_settings"]=settings
    rows=read_ledger(guest,backend)
    case["stats"]=stats(rows);case["panels"]={}
    rgb={}
    for f in CAPTURES:
        data,meta=(rgb_metal if backend=="metal" else rgb_gl)(guest,f)
        pp=pixels(data)
        case["panels"][str(f)]={**meta,**{name:hash_bytes(v) for name,v in pp.items()},
                               "nonblack_top":sum(any(pp["top"][i:i+3]) for i in range(0,len(pp["top"]),3)),
                               "nonblack_bottom":sum(any(pp["bottom"][i:i+3]) for i in range(0,len(pp["bottom"]),3))}
        png(folder/f"normalized-{f}.png",data)
        rgb[f]=pp
    case["guest_sdmc"]={str(p.relative_to(guest)):sha(p) for p in sorted((guest/"sdmc").rglob("*")) if p.is_file()}
    case["passed"]=True
    return rows,rgb

def compare(prev,cur,reference,case):
    ar,ap=prev;br,bp=cur
    result={"state_mismatch_refreshes":0,"first_state_mismatch":None,"work_count_mismatches":0,
            "pixels":{},"guest_sdmc_match":reference["guest_sdmc"]==case["guest_sdmc"]}
    for r,s in zip(ar[:FRAMES+1],br[:FRAMES+1]):
        diff={key:[r[key],s[key]] for key in STATE if r[key]!=s[key]}
        if diff:
            result["state_mismatch_refreshes"]+=1
            if result["first_state_mismatch"] is None:
                result["first_state_mismatch"]=dict(refresh=r["refresh"],mismatch=diff)
        if any(key in diff for key in WORK):result["work_count_mismatches"]+=1
    for f in CAPTURES:
        result["pixels"][str(f)]={}
        for label in ("top","bottom"):
            x,y=ap[f][label],bp[f][label]
            error=tuple(abs(u-v) for u,v in zip(x,y))
            result["pixels"][str(f)][label]={"exact":x==y,"rgb_mae":statistics.mean(error),
                                           "rgb_max_error":max(error),"different_channels":sum(e>0 for e in error)}
    result["exact_both_lcds_and_work"]=all(m["exact"] for p in result["pixels"].values() for m in p.values()) and not result["state_mismatch_refreshes"] and result["guest_sdmc_match"]
    return result

