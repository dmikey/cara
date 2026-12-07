// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#import <Metal/Metal.h>
#include <cerrno>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include "video_core/renderer_metal/pica_metal_display_input_lifetime.h"
namespace Cara::DisplayInput {
inline thread_local Counts witness{};
inline thread_local std::uint64_t owners=0;
class Buffers {
    Lifetime lifetime{Enabled()};
    std::array<id<MTLBuffer>,Slots> buffers{};
public:
    Buffers(){if(Enabled())++owners;}
    Buffers(const Buffers&)=delete;Buffers&operator=(const Buffers&)=delete;
    ~Buffers(){if(lifetime.EverAcquired()&&!lifetime.Finalized())std::terminate();}
    Token Acquire(std::uint64_t bytes)noexcept{return lifetime.Acquire(bytes);}
    id<MTLBuffer> Borrowed(Token t)noexcept{return t&&lifetime.HasBuffer(t)?buffers[t.slot]:nil;}
    void Bind(Token t,id<MTLBuffer> buffer)noexcept{
        if(!t)return;
        const bool had_buffer=lifetime.HasBuffer(t);
        if(lifetime.Bind(t,buffer!=nil)&&!had_buffer)buffers[t.slot]=buffer;
    }
    void Returned(Token t)noexcept{lifetime.Returned(t);}
    bool Consumed(Token t)noexcept{return lifetime.Consumed(t);}
    void CpuClosed(Token t,bool success)noexcept{lifetime.CpuClosed(t,success);}
    void Discard(Token t)noexcept{lifetime.Discard(t);}
    void FinalizeAfterOriginalCleanup()noexcept{
        if(lifetime.Finalized())return;
        lifetime.FinalizeAfterOriginalCleanup();
        buffers={};
        if(Enabled())witness=lifetime.Snapshot();
    }
};
// The owner is declared before the caller's ORIGINAL ByteView, so this destructor
// runs only after that ByteView releases its CPU local reference. A passive Token
// copy on a ticket never closes a scope or releases a resource.
class Scope {
    Buffers& pool;Token token{};bool consumed=false,success=false;
public:
    explicit Scope(Buffers& p)noexcept:pool(p){}
    Scope(const Scope&)=delete;Scope&operator=(const Scope&)=delete;
    id<MTLBuffer> Borrow(std::uint64_t bytes)noexcept{
        if(token){pool.Discard(token);return nil;}
        token=pool.Acquire(bytes);return pool.Borrowed(token);
    }
    void Bind(id<MTLBuffer> buffer)noexcept{pool.Bind(token,buffer);}
    void Returned()noexcept{pool.Returned(token);}
    void Consumed()noexcept{consumed=pool.Consumed(token);}
    Token Ticket()const noexcept{return consumed?token:Token{};}
    void PublishSucceeded()noexcept{success=consumed;}
    ~Scope(){pool.CpuClosed(token,success);}
};
inline void Report(const std::string& directory){
    const PreserveErrno e{};if(!Enabled())return;
    if(owners!=1)throw std::runtime_error("Display input pool owner scope incomplete");
    const auto& c=witness;std::ofstream f(directory+"metal-display-input-pool.csv");
    f<<"schema,owners,slots,byte_budget,enabled,checkout,hits,reservations,fallback,bound,nil,returned,consumed,submitted,completed,cpu_closed,discarded,ready,invalid,finalized,nominal_bytes,max_nominal_bytes,slots_used,terminal_busy,terminal_ready,terminal_discarded\n";
    f<<1<<','<<owners<<','<<Slots<<','<<ByteBudget<<','<<c.enabled<<','<<c.checkout<<','<<c.hits<<','<<c.reservations<<','<<c.fallback<<','<<c.bound<<','<<c.nil_returns<<','<<c.returned<<','<<c.consumed<<','<<c.submitted<<','<<c.completed<<','<<c.cpu_closed<<','<<c.discarded<<','<<c.ready<<','<<c.invalid<<','<<c.finalized<<','<<c.nominal_bytes<<','<<c.max_nominal_bytes<<','<<c.slots_used<<','<<c.terminal_busy<<','<<c.terminal_ready<<','<<c.terminal_discarded<<'\n';
    f.flush();if(!f)throw std::runtime_error("Display input pool report incomplete");
}
} // namespace Cara::DisplayInput
