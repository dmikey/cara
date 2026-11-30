// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
namespace Cara::OrderedBoundary {
using Word=std::uint64_t;
using Event=std::array<Word,16>;
inline constexpr Word StartFrame=2704,EndFrame=2709;
inline constexpr Word Magic=0x434152414f424f31ULL,FooterMagic=0x434152414f424631ULL;
enum class Kind:Word { Begin=1,End,OperationBegin,OperationEnd,CommandBirth,CommandCommit,CommandTrack,
 UntrackedCommit,SourcePiece,ReadInterval,WriteInterval,InvalidateInterval,MaterializedInterval,
 ExportBarrier,PresentBarrier,QueueReserve,QueueRetire,Predecessor,UnknownBarrier,PlanSource,PlanDestination,
 PendingBoundary,FaultBarrier,CommandCancel,DisplayRegisters,QueueAnchor };
enum Invalid:Word { CapacityExceeded=1,IdOverflow=2,DuplicateBirth=4,MissingBirth=8,
 DuplicateCommit=16,UncommittedTrack=32,UnclosedBirth=64,MultipleQueues=128,BadIdentity=256,WrongThread=512 };
enum Flags:Word { Followup=1,BeforeWindow=2,GenericProducer=4,PhysicalAliasUnknown=8,CallbackUnknown=16,OpaqueGeometry=32 };
template<std::size_t Capacity=131072,std::size_t PendingCapacity=64> class Recorder {
 struct Pending {std::uintptr_t key=0;Word id=0;bool committed=false,captured=false;};
public:
 std::array<Event,Capacity> records{}; // Explicit words; no serialized C++ padding.
 std::size_t used=0;Word frame_mask=0;Word invalid=0,next_id=0,op=0,next_op=0,births=0,tracks=0,untracked=0,unknown=0,missing=0;
 bool entered=false,left=false;
 std::array<Pending,PendingCapacity> pending{};
 void Bad(Word reason) noexcept {invalid|=reason;}
 void Bump(Word& value)noexcept{if(value==std::numeric_limits<Word>::max())Bad(IdOverflow);else ++value;}
 void ObserveFrame(Word f) noexcept {
  if(f>=StartFrame && !entered){entered=true;Event e{};e[2]=Word(Kind::Begin);Raw(e,f);
   for(auto& p:pending)if(p.key){p.captured=true;Bump(births);Event a{};a[2]=Word(Kind::CommandBirth);a[4]=p.id;a[7]=BeforeWindow;a[13]=p.committed?1:0;Raw(a,f);}}
  if(f>=EndFrame && entered && !left){left=true;Event e{};e[2]=Word(Kind::End);Raw(e,f);}
 }
 bool InWindow(Word f)const noexcept{return f>=StartFrame&&f<EndFrame;}
 void Emit(Event e,Word f) noexcept {ObserveFrame(f);if(InWindow(f)){e[3]=op;if(e[2]==Word(Kind::UnknownBarrier))Bump(unknown);Raw(e,f);}}
 Word BeginOperation(Word f,Word site,Word type) noexcept {
  const auto old=op;ObserveFrame(f);if(next_op==std::numeric_limits<Word>::max()){Bad(IdOverflow);return old;}
  op=++next_op;Event e{};e[2]=Word(Kind::OperationBegin);e[6]=site;e[13]=type;Emit(e,f);return old;
 }
 void EndOperation(Word f,Word old) noexcept {Event e{};e[2]=Word(Kind::OperationEnd);Emit(e,f);op=old;}
 Word Birth(std::uintptr_t key,Word f,Word site) noexcept {
  ObserveFrame(f);if(!key)return 0;
  for(auto& p:pending)if(p.key==key){Bad(DuplicateBirth);return 0;}
  if(next_id==std::numeric_limits<Word>::max()){Bad(IdOverflow);return 0;}
  for(auto& p:pending)if(!p.key){p={key,++next_id,false,InWindow(f)};
   if(p.captured){Bump(births);Event e{};e[2]=Word(Kind::CommandBirth);e[4]=p.id;e[6]=site;Emit(e,f);}return p.id;}
  Bad(CapacityExceeded);return 0;
 }
 void Commit(std::uintptr_t key,Word f,Word site,bool external=false) noexcept {
  ObserveFrame(f);auto* p=Find(key);if(!p){Missing(f);return;}
  if(p->committed){Bad(DuplicateCommit);return;}p->committed=true;
  Event e{};e[2]=Word(external?Kind::UntrackedCommit:Kind::CommandCommit);e[4]=p->id;e[6]=site;
  if(p->captured){e[7]=InWindow(f)?0:Followup;RawWithOperation(e,f);}
  if(external){if(p->captured)Bump(untracked);*p={};}
 }
 void CancelUncommitted(std::uintptr_t key,Word f,Word site) noexcept {
  ObserveFrame(f);auto* p=Find(key);if(!p||p->committed)return;
  if(p->captured){Event e{};e[2]=Word(Kind::CommandCancel);e[4]=p->id;e[6]=site;e[7]=InWindow(f)?0:Followup;RawWithOperation(e,f);}*p={};
 }
 void Track(std::uintptr_t key,Word serial,Word f,Word site,Word count,Word has_validation) noexcept {
  ObserveFrame(f);auto* p=Find(key);if(!p){Missing(f);return;}if(!p->committed)Bad(UncommittedTrack);
  if(p->captured){Event e{};e[2]=Word(Kind::CommandTrack);e[4]=p->id;e[5]=serial;e[6]=site;e[13]=count;e[14]=has_validation;
   e[7]=InWindow(f)?0:Followup;RawWithOperation(e,f);Bump(tracks);}*p={};
 }
 Word Id(std::uintptr_t key)const noexcept {for(const auto& p:pending)if(p.key==key)return p.id;return 0;}
 Word OpenCaptured()const noexcept {Word n=0;for(const auto& p:pending)n+=p.key&&p.captured;return n;}
 void Finish() noexcept {if(OpenCaptured())Bad(UnclosedBirth);}
private:
 Pending* Find(std::uintptr_t key)noexcept{if(!key)return nullptr;for(auto& p:pending)if(p.key==key)return &p;return nullptr;}
 void Missing(Word f)noexcept{if((entered&&!left)||InWindow(f)){Bad(MissingBirth);Bump(missing);}}
 void RawWithOperation(Event e,Word f)noexcept{e[3]=op;Raw(e,f);}
 void Raw(Event e,Word f) noexcept {
  if(used==Capacity){Bad(CapacityExceeded);return;}
  if(InWindow(f))frame_mask|=Word{1}<<(f-StartFrame);
  e[0]=used+1;e[1]=f;records[used++]=e;
 }
};
} // namespace Cara::OrderedBoundary
