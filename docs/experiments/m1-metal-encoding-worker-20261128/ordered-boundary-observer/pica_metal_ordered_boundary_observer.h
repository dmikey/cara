// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "pica_metal_ordered_boundary_recorder.h"
#include "common/common_types.h"
#include "video_core/video_core.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <atomic>
#include <mutex>
namespace Cara::OrderedBoundary {
struct Session {
 bool initialized=false,enabled=false,queue_anchored=false;std::unique_ptr<Recorder<>> recorder;
 std::uintptr_t queue_key=0;Word pid=0,thread=0,metadata_thread=0,identity_invalid=0;
 std::array<Word,4> source{},replay{};std::array<char,4096> path{};
};
inline Session session;
inline std::atomic<Recorder<>*> live_recorder{nullptr};
inline std::atomic<Word> foreign_invalid{0};
inline Word ThreadIdentity()noexcept{thread_local Word id=[] {Word value=0;if(pthread_threadid_np(nullptr,&value)!=0)return Word{0};return value;}();return id;}
inline Recorder<>* Active()noexcept {
 auto* r=live_recorder.load(std::memory_order_acquire);if(!r)return nullptr;
 const auto id=ThreadIdentity();if(!id||!session.metadata_thread){foreign_invalid.fetch_or(BadIdentity,std::memory_order_relaxed);return nullptr;}
 if(id!=session.metadata_thread){foreign_invalid.fetch_or(WrongThread,std::memory_order_relaxed);return nullptr;}return r;
}
inline bool Hex(const char* s,std::array<Word,4>& out)noexcept {
 if(!s||std::strlen(s)!=64)return false;
 for(unsigned i=0;i<64;++i){const char c=s[i];unsigned n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:16;
  if(n==16)return false;out[i/16]=(out[i/16]<<4)|n;}return true;
}
inline void Initialize(std::uintptr_t native_queue_identity)noexcept {
 auto& s=session;static std::once_flag once;
 try {std::call_once(once,[&] {
  s.initialized=true;const auto* f=std::getenv("CARA_METAL_ORDERED_BOUNDARY_OBSERVER");
  const auto* d=std::getenv("CARA_NATIVE_DIAGNOSTICS");s.enabled=f&&d&&!std::strcmp(f,"1")&&!std::strcmp(d,"1");
  if(!s.enabled)return;s.pid=::getpid();s.metadata_thread=ThreadIdentity();if(!s.metadata_thread)s.identity_invalid|=BadIdentity;s.queue_key=native_queue_identity;if(!native_queue_identity)s.identity_invalid|=BadIdentity;
  const auto* path=std::getenv("CARA_METAL_ORDERED_BOUNDARY_PATH");
  if(!path||path[0]!='/'||std::strlen(path)>=s.path.size())s.identity_invalid|=BadIdentity;
  else std::memcpy(s.path.data(),path,std::strlen(path)+1);
  if(!Hex(std::getenv("CARA_METAL_ORDERED_BOUNDARY_SOURCE_SHA256"),s.source)||
     !Hex(std::getenv("CARA_METAL_ORDERED_BOUNDARY_REPLAY_SHA256"),s.replay))s.identity_invalid|=BadIdentity;
  s.recorder.reset(new(std::nothrow) Recorder<>());if(!s.recorder)return;
  s.recorder->Bad(s.identity_invalid);live_recorder.store(s.recorder.get(),std::memory_order_release);
 });}catch(...){foreign_invalid.fetch_or(BadIdentity,std::memory_order_relaxed);return;}
 if(auto* r=Active())if(s.queue_key!=native_queue_identity)r->Bad(MultipleQueues);
}

inline Word Frame()noexcept{const Word frame=VideoCore::GetCurrentFrame();if(frame>=StartFrame&&frame<EndFrame&&Active())session.thread=ThreadIdentity();return frame;}
inline bool Recording()noexcept{auto* r=Active();if(!r)return false;const auto frame=Frame();r->ObserveFrame(frame);return r->InWindow(frame);}
inline void Birth(std::uintptr_t c,Word site)noexcept{if(auto* r=Active())r->Birth(c,Frame(),site);}
struct BirthScope {
 std::uintptr_t key=0;Word site=0;bool keep=false;
 BirthScope(std::uintptr_t c,Word where,bool fresh=true)noexcept: key(fresh?c:0),site(where){if(key)Birth(key,site);}
 void Keep()noexcept{keep=true;}
 ~BirthScope(){if(auto* r=Active();key&&!keep&&r)r->CancelUncommitted(key,Frame(),site);}
};
inline void Commit(std::uintptr_t c,Word site,bool external=false)noexcept{if(auto* r=Active())r->Commit(c,Frame(),site,external);}
inline void Track(std::uintptr_t c,Word serial,Word site,Word count,Word validation)noexcept{
 if(auto* r=Active())r->Track(c,serial,Frame(),site,count,validation);
}
inline void Record(Kind k,Word site=0,Word b=0,Word e=0,Word width=0,Word stride=0,Word rows=0,
                   Word serial=0,Word flags=0,Word aux0=0,Word aux1=0,Word command_id=0)noexcept {
 auto* r=Active();if(!r)return;Event v{};v[2]=Word(k);v[5]=serial;v[6]=site;v[7]=flags;
 v[4]=command_id;v[8]=b;v[9]=e;v[10]=width;v[11]=stride;v[12]=rows;v[13]=aux0;v[14]=aux1;r->Emit(v,Frame());
}
inline void Source(Word site,Word b,Word e,std::uintptr_t queue_identity,Word serial,std::uintptr_t consumer_key)noexcept {
 auto* r=Active();if(!r)return;const Word frame=Frame();
 const auto consumer=r->Id(consumer_key);
 if(!consumer&&r->InWindow(frame))r->Bad(MissingBirth);
 const bool known=queue_identity&&queue_identity==session.queue_key&&serial;
 Record(known?Kind::SourcePiece:Kind::UnknownBarrier,site,b,e,0,0,0,known?serial:0,
        PhysicalAliasUnknown|(known?0:GenericProducer),0,0,consumer);
}
inline void Published(Word site,Word b,Word e,std::uintptr_t queue_identity,Word serial)noexcept {
 auto* r=Active();if(!r)return;
 const bool known=queue_identity&&queue_identity==session.queue_key&&serial;
 if(!known)Record(Kind::UnknownBarrier,site,b,e,0,0,0,0,GenericProducer|PhysicalAliasUnknown);
 Record(Kind::WriteInterval,site,b,e,0,0,0,known?serial:0,PhysicalAliasUnknown|(known?0:GenericProducer));
}
template<class Serial> inline void AnchorQueue(std::size_t count,Word site,Serial serial)noexcept {
 auto* r=Active();if(!r)return;const auto frame=Frame();
 if(!r->InWindow(frame)||session.queue_anchored)return;session.queue_anchored=true;
 if(count>32){r->Bad(CapacityExceeded);return;}
 Record(Kind::QueueAnchor,site,0,0,0,0,0,0,0,count);
 for(std::size_t i=0;i<count;++i){const auto value=serial(i);Record(Kind::QueueAnchor,site,0,0,0,0,0,value,value?0:GenericProducer,i+1,count);}
}
struct Operation {
 Word old=0;bool enabled=false;
 Operation(Word site,Word type)noexcept{if(auto* r=Active()){enabled=true;old=r->BeginOperation(Frame(),site,type);}}
 ~Operation(){if(auto* r=Active();enabled&&r)r->EndOperation(Frame(),old);}
};
struct WordWriter {
 int fd;std::array<unsigned char,4096> bytes{};std::size_t used=0;bool ok=true;
 bool Flush()noexcept{std::size_t n=0;while(n<used&&ok){const auto wrote=::write(fd,bytes.data()+n,used-n);if(wrote<=0){ok=false;break;}n+=wrote;}used=0;return ok;}
 void WordValue(Word w)noexcept{if(!ok)return;for(unsigned i=0;i<8;++i)bytes[used++]=static_cast<unsigned char>(w>>(8*i));if(used==bytes.size())Flush();}
};
// Private executable calls this ONLY after its existing normal core.Shutdown().
// Failure affects diagnostic qualification, never game exit or GPU work.
inline void ExportAfterNormalShutdown()noexcept {
 auto& s=session;if(!s.enabled)return;
 auto* r=s.recorder.get();if(!r||!s.path[0]){std::fputs("Metal ordered boundary observer export_failed=1\n",stderr);return;}
 r->Bad(foreign_invalid.load(std::memory_order_acquire));r->Finish();std::array<Word,32> header{};header[0]=Magic;header[1]=1;header[2]=16;header[3]=131072;
 header[4]=s.pid;header[5]=s.thread;header[6]=StartFrame;header[7]=EndFrame;header[8]=r->used;header[9]=r->invalid;
 header[10]=r->births;header[11]=r->tracks;header[12]=r->untracked;header[13]=r->entered;header[14]=r->left;
 header[15]=r->OpenCaptured();for(unsigned i=0;i<4;++i){header[16+i]=s.source[i];header[20+i]=s.replay[i];}
 header[24]=256;header[25]=64;header[26]=256+r->used*128+64;header[27]=r->unknown;header[28]=r->missing;header[29]=1;header[30]=s.metadata_thread;header[31]=1;
 const int fd=::open(s.path.data(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);if(fd<0){std::fputs("Metal ordered boundary observer export_failed=1\n",stderr);return;}
 WordWriter writer{fd};for(auto w:header)writer.WordValue(w);
 for(std::size_t i=0;i<r->used&&writer.ok;++i)for(auto w:r->records[i])writer.WordValue(w);
 const std::array<Word,8> footer{FooterMagic,r->used,r->invalid,r->OpenCaptured(),1,r->frame_mask,0,0};
 for(auto w:footer)writer.WordValue(w);writer.Flush();bool ok=writer.ok;if(::close(fd))ok=false;
 if(!ok)std::fputs("Metal ordered boundary observer export_failed=1\n",stderr);
}
} // namespace Cara::OrderedBoundary
