"""Source-only strict parser. Counts/edges are observations, never merge authority."""
import struct
from collections import Counter
MAGIC=0x434152414f424f31
FOOTER=0x434152414f424631
START,END,CAP=2704,2709,131072
BEGIN,FINISH,OP_BEGIN,OP_END,BIRTH,COMMIT,TRACK,EXTERNAL=range(1,9)
UNKNOWN,CANCEL,DISPLAY_REGS,ANCHOR=19,24,25,26
# Values follow the exact enum in the bound portable header.
def parse(data, *, pid, source_sha256, replay_sha256):
    if len(data)<320 or len(data)>256+CAP*128+64:raise ValueError('size')
    h=struct.unpack_from('<32Q',data)
    if (h[0],h[1],h[2],h[3])!=(MAGIC,1,16,CAP):raise ValueError('schema')
    if h[4]!=pid or not h[5] or h[5]!=h[30] or h[31]!=1:raise ValueError('PID/owner pthread_threadid_np identity')
    if (h[6],h[7])!=(START,END) or not 0<h[8]<=CAP or h[9] or h[15] or h[28]:raise ValueError('window/count/invalid/lifecycle')
    if h[13:15]!=(1,1) or h[24:27]!=(256,64,len(data)) or h[29]!=1:raise ValueError('closure')
    if ''.join(f'{x:016x}' for x in h[16:20])!=source_sha256 or ''.join(f'{x:016x}' for x in h[20:24])!=replay_sha256:raise ValueError('identity hashes')
    if len(data)!=256+h[8]*128+64:raise ValueError('exact length')
    footer=struct.unpack_from('<8Q',data,len(data)-64)
    if footer!=(FOOTER,h[8],0,0,1,31,0,0):raise ValueError('footer')
    live={};ids=set();serials=set();last_serial=0;kinds=Counter();ops=[];op_ids=set();begins=ends=0;ended=False;frame_mask=0;opaque=0;alias_unknown=0;last_frame=START;anchor_count=None;anchor_indices=set();anchor_serials=set();anchor_last=0;source_without_timeline=0
    for i in range(h[8]):
        e=struct.unpack_from('<16Q',data,256+i*128);seq,frame,kind,op,cmd,serial,site,flags=e[:8]
        if seq!=i+1 or not 1<=kind<=26 or e[15]:raise ValueError('event header/reserved')
        if flags&~63:raise ValueError('flags')
        if frame<last_frame:raise ValueError('nonmonotonic frames')
        last_frame=frame
        # Only lifecycle closure tail may carry a postwindow operation not observed here.
        if not ended and kind not in (OP_BEGIN,OP_END,BEGIN,FINISH) and op!=(ops[-1] if ops else 0):raise ValueError('event operation context')
        if kind in (BEGIN,FINISH) and (op or ops):raise ValueError('window operation closure')
        if START<=frame<END:frame_mask|=1<<(frame-START)
        if ended:
            if kind not in (COMMIT,TRACK,EXTERNAL,CANCEL) or frame<END or not flags&1:
                raise ValueError('only documented lifecycle resolution tail may follow END')
        elif kind==FINISH:
            if frame!=END:raise ValueError('END frame')
            ended=True
        elif not START<=frame<END:raise ValueError('event outside frozen window')
        if kind in (20,21):
            begin,end,width,stride,rows=e[8:13]
            if not begin<end<=1<<32 or not width or stride<width or not rows or end-begin!=(rows-1)*stride+width:
                raise ValueError('row geometry')
        if kind in (9,11) and not 0<=e[8]<e[9]<=1<<32:raise ValueError('nonempty source/write interval')
        # Original read/invalidate/materialize/export entry guards can observe an empty request.
        if kind in (10,12,13,14) and not 0<=e[8]<=e[9]<=1<<32:raise ValueError('interval bounds')
        if kind==UNKNOWN:
            if e[8]==e[9]==0:
                if not flags&32:raise ValueError('unknown geometry requires opaque barrier')
            elif not 0<=e[8]<e[9]<=1<<32:raise ValueError('unknown source interval')
        if kind in (17,18) and not serial and not flags&4:raise ValueError('unknown queue serial requires barrier')
        if kind==ANCHOR:
            index,count=e[13:15]
            if count==0 and index<=32:
                if anchor_count is not None or serial or flags:raise ValueError('duplicate/malformed queue anchor header')
                anchor_count=index
            else:
                if anchor_count is None or count!=anchor_count or not 1<=index<=count or index in anchor_indices:raise ValueError('queue anchor coverage')
                anchor_indices.add(index)
                if index!=len(anchor_indices):raise ValueError('queue anchor index order')
                if serial:
                    if flags or serial in anchor_serials or serial<=anchor_last:raise ValueError('queue anchor serial order')
                    anchor_serials.add(serial);anchor_last=serial;last_serial=max(last_serial,serial)
                elif flags!=4:raise ValueError('unsealed anchor must be explicit generic barrier')
        if kind==DISPLAY_REGS:
            if not flags&32:raise ValueError('opaque display geometry must be barrier')
            opaque+=1
        alias_unknown+=bool(flags&8)
        if kind==9 and serial not in serials and serial not in anchor_serials:source_without_timeline+=1
        if kind==9 and (not cmd or cmd not in live or live[cmd] or not serial):raise ValueError('source consumer/producer identity')
        if kind==UNKNOWN and cmd and (cmd not in live or live[cmd]):raise ValueError('unknown source consumer identity')
        kinds[kind]+=1
        if kind==BEGIN:
            begins+=1
            if i or frame!=START:raise ValueError('begin')
        elif kind==FINISH:ends+=1
        elif kind==OP_BEGIN:
            if not op or op in op_ids or len(ops)>=64:raise ValueError('operation begin')
            ops.append(op);op_ids.add(op)
        elif kind==OP_END:
            if not ops or ops.pop()!=op:raise ValueError('operation end')
        elif kind==BIRTH:
            if not cmd or cmd in ids or cmd in live:raise ValueError('duplicate generated command ID')
            if flags&2:
                if frame!=START or e[13] not in (0,1):raise ValueError("prewindow anchor")
                committed=bool(e[13])
            else:
                if e[13]:raise ValueError("unexpected committed birth")
                committed=False
            ids.add(cmd);live[cmd]=committed
        elif kind==COMMIT:
            if cmd not in live or live[cmd]:raise ValueError('missing/duplicate commit')
            live[cmd]=True
        elif kind==TRACK:
            if not live.get(cmd) or not serial or serial in serials:raise ValueError('track lifecycle')
            if serial<=last_serial:raise ValueError('serial order')
            serials.add(serial);last_serial=serial;del live[cmd]
        elif kind==EXTERNAL:
            if cmd not in live or live[cmd]:raise ValueError('external lifecycle')
            del live[cmd]
        elif kind==CANCEL:
            if cmd not in live or live[cmd]:raise ValueError('cancel lifecycle')
            del live[cmd]
        # Unknown producer and physical-alias flags remain barriers, not parser corruption.
    if anchor_count is not None and len(anchor_indices)!=anchor_count:raise ValueError('incomplete queue anchor')
    if begins!=1 or ends!=1 or frame_mask!=31 or live or ops:raise ValueError('unclosed window/operations/births')
    if (kinds[BIRTH],kinds[TRACK],kinds[EXTERNAL],kinds[UNKNOWN])!=(h[10],h[11],h[12],h[27]):raise ValueError('count closure')
    if not kinds[TRACK]:raise ValueError('no actual tracked commands')
    return {'passed':True,'events':h[8],'births':h[10],'tracked':h[11],'untracked_barriers':h[12],
            'unknown_barriers':h[27],'opaque_geometry_barriers':opaque,'physical_alias_unknown_events':alias_unknown,
            'source_uses_without_prior_producer_timeline':source_without_timeline,
            'frame_coverage_mask':frame_mask,'kinds':dict(kinds),'merge_authority':False,
            'pid':h[4],'owner_thread':h[5],'metadata_thread':h[30],'thread_scheme':h[31],
            'window':[START,END],'source_sha256':source_sha256,'replay_sha256':replay_sha256,
            'scope':'One fixed ordered slice; unknown/alias/CPU/export/present edges forbid inference; no CPU/GPU timing.'}


def iter_records(data):
    """Use only after parse succeeds; yields the fixed16 numeric words, no payload."""
    count=struct.unpack_from("<Q",data,8*8)[0]
    for i in range(count):yield struct.unpack_from("<16Q",data,256+i*128)
