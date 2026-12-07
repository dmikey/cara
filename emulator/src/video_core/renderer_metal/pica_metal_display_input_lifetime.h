// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cerrno>
#include <cstdlib>
#include <string_view>
namespace Cara::DisplayInput {
struct PreserveErrno {int value=errno;~PreserveErrno(){errno=value;}};
inline bool Enabled()noexcept{const PreserveErrno e{};static const bool on=[]{const auto* p=std::getenv("CARA_METAL_DISPLAY_CROP_INPUT_POOL");return p&&std::string_view(p)=="1";}();return on;}
inline constexpr std::size_t QueueMaxSlots=32, Slots=QueueMaxSlots+1;
inline constexpr std::uint64_t ByteBudget=16*1024*1024;
class Lifetime;
// Passive scalar copy/move only. Never owns a resource or changes state on destruction.
struct Token {Lifetime* owner=nullptr;std::uint64_t generation=0;std::uint32_t slot=0;explicit operator bool()const noexcept{return owner!=nullptr;}};
enum class Phase:std::uint8_t {Empty,Busy,Ready,Discarded};
struct Slot {
    Phase phase=Phase::Empty;std::uint64_t bytes=0,generation=0;
    bool bound=false,returned=false,consumed=false,submitted=false,gpu=false,cpu=false;
};
struct Counts {
    std::uint64_t enabled=0,checkout=0,hits=0,reservations=0,fallback=0,bound=0,nil_returns=0;
    std::uint64_t returned=0,consumed=0,submitted=0,completed=0,cpu_closed=0,discarded=0;
    std::uint64_t ready=0,invalid=0,finalized=0,nominal_bytes=0,max_nominal_bytes=0;
    std::uint64_t slots_used=0,terminal_busy=0,terminal_ready=0,terminal_discarded=0;
};
class Lifetime {
    std::array<Slot,Slots> slots{};
    Counts counts{};
    bool finished=false;
    Slot* get(Token token) noexcept {
        if(finished||token.owner!=this||token.slot>=Slots||!token.generation){counts.invalid=1;return nullptr;}
        auto& s=slots[token.slot];
        if(s.phase==Phase::Empty||s.generation!=token.generation){counts.invalid=1;return nullptr;}
        return &s;
    }
    void discard(Slot& s) noexcept {if(s.phase!=Phase::Discarded){s.phase=Phase::Discarded;++counts.discarded;}}
    void ready(Slot& s) noexcept {
        if(s.phase==Phase::Busy&&s.returned&&s.consumed&&s.submitted&&s.gpu&&s.cpu){s.phase=Phase::Ready;++counts.ready;}
    }
public:
    explicit Lifetime(bool enabled=false)noexcept{counts.enabled=enabled;}
    Lifetime(const Lifetime&)=delete;Lifetime&operator=(const Lifetime&)=delete;
    Token Acquire(std::uint64_t bytes)noexcept{
        if(!counts.enabled)return {};
        ++counts.checkout;
        if(finished||counts.invalid||!bytes||bytes>ByteBudget){++counts.fallback;return {};}
        std::size_t selected=Slots;
        for(std::size_t i=0;i<Slots;++i)if(slots[i].phase==Phase::Ready&&slots[i].bytes==bytes){selected=i;break;}
        bool hit=selected!=Slots;
        if(!hit&&bytes<=ByteBudget-counts.nominal_bytes)
            for(std::size_t i=0;i<Slots;++i)if(slots[i].phase==Phase::Empty){selected=i;break;}
        if(selected==Slots){++counts.fallback;return {};}
        auto& s=slots[selected];
        if(s.generation==UINT64_MAX){counts.invalid=1;discard(s);++counts.fallback;return {};}
        const auto generation=s.generation+1;
        if(hit)++counts.hits;
        else{++counts.reservations;++counts.slots_used;counts.nominal_bytes+=bytes;counts.max_nominal_bytes=counts.nominal_bytes;}
        const bool bound=hit&&s.bound;
        s=Slot{Phase::Busy,bytes,generation,bound,false,false,false,false,false};
        return {this,generation,static_cast<std::uint32_t>(selected)};
    }
    bool HasBuffer(Token token)noexcept{if(!token)return false;auto* s=get(token);return s&&s->bound;}
    bool Bind(Token token,bool nonnull)noexcept{
        if(!token)return false;auto* s=get(token);if(!s)return false;
        if(s->phase!=Phase::Busy||s->returned||s->submitted){counts.invalid=1;discard(*s);return false;}
        if(!nonnull){++counts.nil_returns;discard(*s);return false;}
        if(!s->bound){s->bound=true;++counts.bound;}
        return true;
    }
    void Returned(Token token)noexcept{
        if(!token)return;auto* s=get(token);if(!s)return;
        if(s->phase!=Phase::Busy||!s->bound||s->returned){counts.invalid=1;discard(*s);return;}
        s->returned=true;++counts.returned;
    }
    bool Consumed(Token token)noexcept{
        if(!token)return false;auto* s=get(token);if(!s)return false;
        // A failed Resolve may fall back on the SAME command. It did NOT consume
        // the abandoned pooled input, even if that command later commits.
        if(!s->returned||s->phase==Phase::Discarded)return false;
        if(s->phase!=Phase::Busy||s->consumed){counts.invalid=1;discard(*s);return false;}
        s->consumed=true;++counts.consumed;return true;
    }
    void Submitted(Token token)noexcept{
        if(!token)return;auto* s=get(token);if(!s)return;
        if(s->phase!=Phase::Busy||!s->bound||!s->returned||!s->consumed||s->submitted){counts.invalid=1;discard(*s);return;}
        s->submitted=true;++counts.submitted;
    }
    void Completed(Token token)noexcept{
        if(!token)return;auto* s=get(token);if(!s)return;
        if(!s->submitted||s->gpu){counts.invalid=1;discard(*s);return;}
        s->gpu=true;++counts.completed;ready(*s);
    }
    void CpuClosed(Token token,bool normal_published_success)noexcept{
        if(!token)return;auto* s=get(token);if(!s)return;
        if(!normal_published_success||!s->returned||!s->consumed||!s->submitted){discard(*s);return;}
        if(s->cpu){counts.invalid=1;discard(*s);return;}
        s->cpu=true;++counts.cpu_closed;ready(*s);
    }
    void Discard(Token token)noexcept{if(!token)return;if(auto* s=get(token))discard(*s);}
    // Called ONLY after the original lane Abort has completed all original
    // group/pending/queue cleanup. Never called to obtain a reusable slot.
    void FinalizeAfterOriginalCleanup()noexcept{if(finished)return;finished=true;counts.finalized=counts.enabled;counts.nominal_bytes=0;}
    bool Finalized()const noexcept{return finished;}
    bool EverAcquired()const noexcept{return counts.slots_used!=0;}
    Counts Snapshot()const noexcept{
        auto out=counts;for(const auto& s:slots){out.terminal_busy+=s.phase==Phase::Busy;out.terminal_ready+=s.phase==Phase::Ready;out.terminal_discarded+=s.phase==Phase::Discarded;}return out;
    }
};
inline void Submitted(Token t)noexcept{if(t)t.owner->Submitted(t);}
inline void Completed(Token t)noexcept{if(t)t.owner->Completed(t);}
inline void Discard(Token t)noexcept{if(t)t.owner->Discard(t);}
} // namespace Cara::DisplayInput
