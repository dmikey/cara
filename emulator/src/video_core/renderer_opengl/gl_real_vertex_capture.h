// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// Private capture only: no renderer references, GL calls, guest lookups, clocks,
// allocation, or file I/O in the draw hook. Never a reuse/validation authority.
#include <array>
#include <cstring>
#include <initializer_list>
#include <sys/stat.h>
#include "video_core/renderer_opengl/gl_owner_chain_trace.h"

namespace OpenGL::RealVertexCapture {
using U = OwnerChainTrace::U;
inline constexpr U MaxInput=1024*1024, MaxIndex=256*1024, MaxState=8192;
inline constexpr unsigned MaxDraws=2, MaxFields=96, MaxBlocks=8;
struct Piece { U tag; const void* data; U bytes; };
struct Packet {
    U field_count{}, block_count{}, state_bytes{}, input_bytes{}, index_bytes{}, issued{};
    std::array<U,MaxFields> fields{};
    // tag, state offset, exact bytes; each piece copied without ABI framing.
    std::array<std::array<U,3>,MaxBlocks> blocks{};
    std::array<unsigned char,MaxInput> input{};
    std::array<unsigned char,MaxIndex> index{};
    std::array<unsigned char,MaxState> state{};
};
struct Storage {
    U pid{}, tid{}, count{}, eligible{}, rejected{};
    bool enabled{}, sealed{}, invalid{}, normal{};
    std::array<Packet,MaxDraws> packets{};
};
inline constinit Storage storage;
inline std::atomic<bool> ready{false};
inline void Configure(bool requested,U pid,U tid) {
    // Called only immediately after the one successful owner-chain arm.
    if(!requested)return;
    storage.pid=pid;storage.tid=tid;storage.enabled=true;
    ready.store(true,std::memory_order_release);
}
inline bool Enabled() { return OwnerChainTrace::Enabled() && ready.load(std::memory_order_acquire); }
inline void Copy(U frame,U pid,U tid,const void* input,U input_bytes,
                 const void* index,U index_bytes,std::initializer_list<U> fields,
                 std::initializer_list<Piece> pieces) {
    if(!Enabled() || !OwnerChainTrace::Owner(pid,tid) || frame!=120)return;
    ++storage.eligible;
    if(storage.count==MaxDraws)return; // Explicit first-two policy, total eligible exported.
    if(!input || !index || !input_bytes || !index_bytes || input_bytes>MaxInput ||
       index_bytes>MaxIndex || fields.size()>MaxFields || pieces.size()>MaxBlocks) {
        ++storage.rejected;storage.invalid=true;return;
    }
    U bytes=0;
    for(const auto& p:pieces) {
        if((!p.data && p.bytes) || p.bytes>MaxState-bytes){storage.invalid=true;++storage.rejected;return;}
        bytes+=p.bytes;
    }
    auto& p=storage.packets[storage.count++];
    p.input_bytes=input_bytes;p.index_bytes=index_bytes;
    for(auto field:fields)p.fields[p.field_count++]=field;
    for(const auto& piece:pieces) {
        p.blocks[p.block_count++]={piece.tag,p.state_bytes,piece.bytes};
        if(piece.bytes)std::memcpy(p.state.data()+p.state_bytes,piece.data,piece.bytes);
        p.state_bytes+=piece.bytes;
    }
    std::memcpy(p.input.data(),input,input_bytes);
    std::memcpy(p.index.data(),index,index_bytes);
}
inline void Submitted(U frame,U pid,U tid,U large_id) {
    if(!Enabled() || !OwnerChainTrace::Owner(pid,tid) || frame!=120)return;
    for(U i=0;i<storage.count;++i) {
        auto& p=storage.packets[i];
        if(p.fields[0]==large_id) {if(p.issued)storage.invalid=true;p.issued=1;return;}
    }
}
inline void Seal(U pid,U tid,bool normal) {
    if(!storage.enabled)return;
    if(!OwnerChainTrace::Owner(pid,tid) || pid!=storage.pid || tid!=storage.tid){storage.invalid=true;return;}
    storage.normal=normal;storage.sealed=true;
    if(storage.count!=MaxDraws)storage.invalid=true;
    for(U i=0;i<storage.count;++i)if(!storage.packets[i].issued)storage.invalid=true;
}
// Owner calls after RunLoop and owner-chain Seal, before CoreShutdown. The
// immutable bytes are private; host pulls only after the actual native return.
// Portable explicit little-endian u64 framing, no native struct dump/padding.
inline bool Export(const char* path,U pid,U tid) {
    if(!storage.enabled)return true;
    if(!storage.sealed || pid!=storage.pid || tid!=storage.tid)return false;
    auto* f=std::fopen(path,"wx");if(!f)return false;
    // A partial owner trace cannot certify complete surface coverage; that is
    // unrelated to these copied bytes. Structural/owner failures do invalidate.
    const bool invalid=storage.invalid || OwnerChainTrace::capture.overflow ||
        OwnerChainTrace::capture.malformed || OwnerChainTrace::capture.foreign_at_seal ||
        !OwnerChainTrace::capture.normal_exit;
    bool ok=fchmod(fileno(f),S_IRUSR|S_IWUSR)==0;
    const auto word=[&](U n){unsigned char b[8];for(unsigned j=0;j<8;++j)b[j]=n>>(8*j);if(ok)ok=std::fwrite(b,1,8,f)==8;};
    const auto raw=[&](const void* data,U bytes){if(ok)ok=std::fwrite(data,1,bytes,f)==bytes;};
    raw("CARAVTX1",8);word(1);word(pid);word(tid);word(120);word(storage.count);
    word(storage.eligible);word(storage.rejected);word(invalid);word(storage.normal);
    for(U i=0;i<storage.count;++i) {
        const auto& p=storage.packets[i];
        word(p.field_count);word(p.block_count);word(p.state_bytes);word(p.input_bytes);word(p.index_bytes);word(p.issued);
        for(U j=0;j<p.field_count;++j)word(p.fields[j]);
        for(U j=0;j<p.block_count;++j)for(auto v:p.blocks[j])word(v);
        raw(p.state.data(),p.state_bytes);raw(p.input.data(),p.input_bytes);raw(p.index.data(),p.index_bytes);
    }
    if(std::fflush(f)!=0)ok=false;if(std::fclose(f)!=0)ok=false;
    return ok && storage.normal && !invalid;
}
} // namespace OpenGL::RealVertexCapture
