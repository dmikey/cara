// NEW portable recorder fixture. No Metal, engine, OS observation or GPU work.
#ifdef NDEBUG
#error Assertions required
#endif
#include <cassert>
#include <cstdio>
#include "pica_metal_ordered_boundary_recorder.h"
using namespace Cara::OrderedBoundary;
int main(){
 {Recorder<64,4> r;r.Birth(0x1234,2703,11);assert(r.used==0);r.ObserveFrame(2704);
  assert(r.entered&&r.births==1&&r.records[1][7]==BeforeWindow);
  r.Commit(0x1234,2704,12);r.Track(0x1234,101,2704,13,0,0);r.ObserveFrame(2709);r.Finish();
  assert(!r.invalid&&r.left&&r.tracks==1&&!r.OpenCaptured());
  for(std::size_t i=0;i<r.used;++i)assert(r.records[i][0]==i+1&&r.records[i][15]==0);
 }
 {Recorder<64,4> r;auto a=r.Birth(77,2704,1);r.Commit(77,2704,2);r.Track(77,100,2704,3,4,0);
  auto b=r.Birth(77,2704,1);assert(b>a);r.Commit(77,2709,2);r.Track(77,101,2709,3,0,1);r.Finish();
  assert(!r.invalid&&r.left&&r.births==2&&r.tracks==2);assert(r.records[r.used-1][7]==Followup);
 }
 {Recorder<64,4> r;auto old=r.BeginOperation(2704,1,2);auto outer=r.op;auto nested=r.BeginOperation(2704,2,5);
  Event barrier{};barrier[2]=Word(Kind::UnknownBarrier);barrier[7]=GenericProducer;r.Emit(barrier,2704);
  r.EndOperation(2704,nested);assert(r.op==outer);r.EndOperation(2704,old);assert(!r.op&&!r.invalid&&r.unknown==1);
 }
 {Recorder<32,4> r;r.Birth(1,2704,1);r.CancelUncommitted(1,2704,2);r.Finish();assert(!r.invalid&&!r.OpenCaptured());}
 {Recorder<32,4> r;r.Commit(1,2704,1);assert(r.invalid&MissingBirth);}
 {Recorder<32,4> r;r.Birth(1,2704,1);r.Birth(1,2704,2);assert(r.invalid&DuplicateBirth);}
 {Recorder<32,4> r;r.Birth(1,2704,1);r.Commit(1,2704,2);r.Commit(1,2704,3);assert(r.invalid&DuplicateCommit);}
 {Recorder<32,4> r;r.Birth(1,2704,1);r.Track(1,1,2704,2,0,0);assert(r.invalid&UncommittedTrack);}
 {Recorder<32,4> r;r.Birth(1,2704,1);r.Finish();assert(r.invalid&UnclosedBirth);}
 {Recorder<32,1> r;r.Birth(1,2704,1);r.Birth(2,2704,2);assert(r.invalid&CapacityExceeded);}
 {Recorder<2,4> r;r.Birth(1,2704,1);r.Commit(1,2704,2);assert(r.invalid&CapacityExceeded);}
 {Recorder<32,4> r;r.next_id=std::numeric_limits<Word>::max();r.Birth(1,2704,1);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.next_op=std::numeric_limits<Word>::max();r.BeginOperation(2704,1,1);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.Bad(WrongThread);assert(r.invalid&WrongThread);}
 {Recorder<32,4> r;r.Birth(1,2703,1);r.Commit(1,2703,2);r.ObserveFrame(2704);
  assert(r.records[1][13]==1);r.Track(1,1,2704,3,0,0);r.Finish();assert(!r.invalid);}
 {Recorder<32,4> r;r.Birth(1,2704,1);r.Commit(1,2704,2,true);r.Finish();assert(!r.invalid&&r.untracked==1&&!r.OpenCaptured());}
 {Recorder<32,4> r;r.births=std::numeric_limits<Word>::max();r.Birth(1,2704,1);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.tracks=std::numeric_limits<Word>::max();r.Birth(1,2704,1);r.Commit(1,2704,2);r.Track(1,1,2704,3,0,0);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.untracked=std::numeric_limits<Word>::max();r.Birth(1,2704,1);r.Commit(1,2704,2,true);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.unknown=std::numeric_limits<Word>::max();Event e{};e[2]=Word(Kind::UnknownBarrier);r.Emit(e,2704);assert(r.invalid&IdOverflow);}
 {Recorder<32,4> r;r.missing=std::numeric_limits<Word>::max();r.Commit(1,2704,1);assert((r.invalid&(IdOverflow|MissingBirth))==(IdOverflow|MissingBirth));}
 std::puts("PASS portable ordered-boundary recorder lifecycle/window/capacity/ABA/negative guards");
}
