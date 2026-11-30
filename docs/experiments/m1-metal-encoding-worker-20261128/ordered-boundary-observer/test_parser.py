"""NEW clearly SYNTHETIC wire fixture; not native trace/performance evidence."""
import struct
from parse_ordered_boundary import parse,MAGIC,FOOTER,START,END,CAP
SOURCE='a'*64;REPLAY='b'*64;PID=77
def event(kind,op=0,cmd=0,serial=0,frame=START,flags=0):
    a=[0]*16;a[1:8]=[frame,kind,op,cmd,serial,1,flags];return a
def base():
    return [event(1),event(3,op=7),event(5,op=7,cmd=99),event(19,op=7,flags=36),
            event(6,op=7,cmd=99),event(7,op=7,cmd=99,serial=3),event(4,op=7),
            event(22,frame=2705),event(22,frame=2706),event(22,frame=2707),event(22,frame=2708),event(2,frame=END)]
def wire(rows,header_edit=None,footer_edit=None):
    rows=[list(a) for a in rows]
    for i,a in enumerate(rows):a[0]=i+1
    h=[0]*32;h[:16]=[MAGIC,1,16,CAP,PID,123,START,END,len(rows),0,
        sum(a[2]==5 for a in rows),sum(a[2]==7 for a in rows),sum(a[2]==8 for a in rows),1,1,0]
    h[16:24]=[int(SOURCE[i:i+16],16) for i in range(0,64,16)]+[int(REPLAY[i:i+16],16) for i in range(0,64,16)]
    h[24:32]=[256,64,320+128*len(rows),sum(a[2]==19 for a in rows),0,1,123,1]
    f=[FOOTER,len(rows),0,0,1,31,0,0]
    if header_edit:header_edit(h)
    if footer_edit:footer_edit(f)
    return struct.pack('<32Q',*h)+b''.join(struct.pack('<16Q',*a) for a in rows)+struct.pack('<8Q',*f)
def check(data):return parse(data,pid=PID,source_sha256=SOURCE,replay_sha256=REPLAY)
def rejected(data):
    try:check(data)
    except ValueError:return
    raise AssertionError('invalid SYNTHETIC wire accepted')
def main():
    good=check(wire(base()));assert good['passed'] and good['unknown_barriers']==1 and not good['merge_authority']
    rows=base();rows.insert(4,event(5,op=7,cmd=100));rows.insert(5,event(8,op=7,cmd=100));assert check(wire(rows))['untracked_barriers']==1
    rows=base();rows.insert(4,event(5,op=7,cmd=100));rows.insert(5,event(24,op=7,cmd=100));assert check(wire(rows))['passed']
    rows=base();rows[2][7]=2;rows[2][13]=1;del rows[4];assert check(wire(rows))['passed'] # committed prewindow anchor
    rows=base();a=event(9,op=7,cmd=99,serial=2,flags=8);a[8:10]=[100,116];rows.insert(4,a);assert check(wire(rows))['passed']
    rows=base();a=event(9,op=7,cmd=100,serial=2,flags=8);a[8:10]=[100,116];rows.insert(4,a);rejected(wire(rows)) # missing consumer
    for field,value in [(0,0),(1,2),(2,15),(3,1),(4,999),(5,0),(6,2703),(7,2710),
                        (8,CAP+1),(9,1),(13,0),(14,0),(15,1),(16,0),(20,0),(24,0),(25,0),(26,0),
                        (28,1),(29,0),(30,999),(31,2)]:
        rejected(wire(base(),lambda h,f=field,v=value:h.__setitem__(f,v)))
    rejected(wire(base(),footer_edit=lambda f:f.__setitem__(2,1)))
    rejected(wire(base())[:-1]);rejected(wire(base())+b'\0')
    rows=base();rows[4][4]=100;rejected(wire(rows)) # missing birth
    rows=base();rows.insert(5,event(6,op=7,cmd=99));rejected(wire(rows)) # duplicate commit
    rows=base();rows.insert(4,event(5,op=7,cmd=99));rejected(wire(rows)) # duplicate generatedID
    rows=base();del rows[4];rejected(wire(rows)) # track withoutcommit
    rows=base();del rows[5];rejected(wire(rows)) # unclosedbirth
    rows=base();rows[4][15]=1;rejected(wire(rows)) # nonzero reservedword
    rows=base();rows[4][2]=27;rejected(wire(rows)) # unknownschema kind
    rows=base();rows[3][7]=64;rejected(wire(rows)) # undefined flags
    rows=base();rows[4][1]=2703;rejected(wire(rows)) # outsidefixedwindow
    rows=base();rows[6][3]=8;rejected(wire(rows)) # wrongoperationend
    rows=base();rows[5][5]=0;rejected(wire(rows)) # no trackedqueue serial
    rows=base();rows.append(event(22,frame=END));rejected(wire(rows)) # event afterEND
    rows=base();rows[8][1]=2705;rejected(wire(rows)) # missing frame2706
    rows=base();a=event(20,op=7);a[8:13]=[100,200,16,32,2];rows.insert(4,a);rejected(wire(rows)) # bad row geometry
    rows=base();rows.insert(4,event(25,op=7));rejected(wire(rows)) # opaque display notbarrier
    rows=base();rows[3][3]=8;rejected(wire(rows)) # wrong ordinary operation
    rows=base();rows[0][3]=7;rejected(wire(rows)) # begin operation forbidden
    rows=base();rows[-1][3]=7;rejected(wire(rows)) # end operation forbidden
    rows=base();rows[8][1]=2707;rows[9][1]=2706;rejected(wire(rows)) # nonmonotonic
    for kind in (9,10,11,12,13,14):
        rows=base();a=event(kind,op=7);a[8:10]=[120,100];rows.insert(4,a);rejected(wire(rows))
        rows=base();a=event(kind,op=7);a[8:10]=[100,(1<<32)+1];rows.insert(4,a);rejected(wire(rows))
    rows=base();rows[3][7]=4;rejected(wire(rows)) # unspecified geometry must remain opaque
    def anchors(values):
        header=event(26,op=7);header[13]=len(values);items=[header]
        for i,value in enumerate(values):
            a=event(26,op=7,serial=value,flags=0 if value else 4);a[13:15]=[i+1,len(values)];items.append(a)
        return items
    rows=base();rows[2:2]=anchors([0,1,2]);assert check(wire(rows))['passed']
    rows=base();rows[2:2]=anchors([0]);rows[3][7]=0;rejected(wire(rows))
    rows=base();rows[2:2]=anchors([2,1]);rejected(wire(rows))
    rows=base();rows[2:2]=anchors([1,1]);rejected(wire(rows))
    rows=base();rows[2:2]=anchors([3]);rejected(wire(rows)) # later Track serial must exceed anchor
    rows=base();rows[2:2]=anchors([1,2])[:-1];rejected(wire(rows))
    rows=base();rows[2:2]=anchors([1])+anchors([1]);rejected(wire(rows))
    print('PASS SYNTHETIC ordered-boundary parser positive unknown-barrier and35+ negative guards')
if __name__=='__main__':main()
