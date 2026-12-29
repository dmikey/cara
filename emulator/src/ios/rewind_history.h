// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <zstd.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <deque>
#include <istream>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <vector>

namespace Cara::iOS {
// Session-local, emulation thread only. Stream directly between the existing
// binary archive and zstd. No raw guest-memory copies, files or queued work.
class RewindHistory {
    static constexpr size_t block = 65536;
    static constexpr size_t maxRaw = 768ull * 1024 * 1024;
    struct Snapshot {
        std::vector<std::unique_ptr<char[]>> chunks;
        size_t size{}, raw{};
    };
    std::deque<Snapshot> history;
    size_t limit{}, used{};
    uint64_t generation{};
    using Clock = std::chrono::steady_clock;
    Clock::time_point next{};

    void Evict() {
        used -= history.front().chunks.size();
        history.pop_front();
    }

    struct Writer final : std::streambuf {
        RewindHistory& owner;
        Snapshot state;
        std::unique_ptr<ZSTD_CCtx, decltype(&ZSTD_freeCCtx)> ctx{ZSTD_createCCtx(), ZSTD_freeCCtx};
        explicit Writer(RewindHistory& value) : owner(value) {
            if (!ctx || ZSTD_isError(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_compressionLevel, 1)) ||
                ZSTD_isError(ZSTD_CCtx_setParameter(ctx.get(), ZSTD_c_checksumFlag, 1)))
                throw std::runtime_error("Cannot initialize rewind compression");
        }
        void Write(const char* data, size_t n, bool finish) {
            if (n > maxRaw - state.raw) throw std::runtime_error("Rewind archive too large");
            state.raw += n;
            ZSTD_inBuffer in{data,n,0};
            size_t remaining;
            do {
                if (state.size % block == 0) {
                    while (owner.used + state.chunks.size() >= owner.limit) {
                        // Protect the newest snapshot during capture and rollback.
                        if (owner.history.size() <= 1)
                            throw std::runtime_error("Increase rewind memory for this game");
                        owner.Evict();
                    }
                    state.chunks.push_back(std::unique_ptr<char[]>(new char[block]));
                }
                ZSTD_outBuffer out{state.chunks.back().get(),block,state.size % block};
                remaining = ZSTD_compressStream2(ctx.get(), &out, &in, finish ? ZSTD_e_end : ZSTD_e_continue);
                if (ZSTD_isError(remaining)) throw std::runtime_error("Rewind compression failed");
                state.size = (state.chunks.size()-1)*block + out.pos;
            } while (in.pos < n || (finish && remaining));
        }
        std::streamsize xsputn(const char* data, std::streamsize n) override {
            Write(data,n,false);
            return n;
        }
        int_type overflow(int_type ch) override {
            if (ch != traits_type::eof()) {
                const char c = traits_type::to_char_type(ch);
                Write(&c,1,false);
            }
            return traits_type::not_eof(ch);
        }
    };

    struct Reader final : std::streambuf {
        const Snapshot& state;
        std::unique_ptr<ZSTD_DCtx, decltype(&ZSTD_freeDCtx)> ctx{ZSTD_createDCtx(), ZSTD_freeDCtx};
        std::unique_ptr<char[]> buffer{new char[block]};
        size_t pos{}, raw{};
        bool done{};
        explicit Reader(const Snapshot& snapshot) : state(snapshot) {
            if (!ctx || ZSTD_isError(ZSTD_DCtx_setParameter(ctx.get(), ZSTD_d_windowLogMax, 23)))
                throw std::runtime_error("Cannot initialize rewind decompression");
        }
        int_type underflow() override {
            while (!done) {
                const auto count = std::min(block - pos%block, state.size-pos);
                ZSTD_inBuffer in{count ? state.chunks[pos/block].get()+pos%block : nullptr,count,0};
                ZSTD_outBuffer out{buffer.get(),block,0};
                const auto remaining = ZSTD_decompressStream(ctx.get(),&out,&in);
                pos += in.pos;
                raw += out.pos;
                done = remaining == 0;
                if (ZSTD_isError(remaining) || raw > state.raw || (!done && !in.pos && !out.pos) ||
                    (done && (pos != state.size || raw != state.raw)))
                    throw std::runtime_error("Invalid rewind snapshot");
                if (out.pos) {
                    setg(buffer.get(),buffer.get(),buffer.get()+out.pos);
                    return traits_type::to_int_type(*gptr());
                }
            }
            return traits_type::eof();
        }
    };

    template<class Save> Snapshot Encode(Save& save) {
        Writer writer(*this);
        std::ostream stream(&writer);
        stream.exceptions(std::ios::badbit | std::ios::failbit);
        save(stream);
        writer.Write(nullptr,0,true);
        return std::move(writer.state);
    }
    template<class Load> static void Decode(const Snapshot& snapshot, Load& load) {
        Reader reader(snapshot);
        std::istream stream(&reader);
        stream.exceptions(std::ios::badbit);
        load(stream);
        if (stream.fail() || stream.peek() != std::char_traits<char>::eof() || !reader.done)
            throw std::runtime_error("Incomplete rewind restore");
    }
public:
    void Clear() {
        history.clear();
        used = 0;
        next = {};
    }
    void Configure(unsigned mib, uint64_t saves) {
        limit = std::min(mib,512u)*(1024*1024/block);
        if (generation != saves || (!limit && (used || next != Clock::time_point{}))) Clear();
        generation = saves;
        while (used > limit) Evict();
    }
    bool Due(Clock::time_point now) {
        if (!limit) return false;
        if (next == Clock::time_point{}) next = now + std::chrono::seconds(5);
        if (now < next) return false;
        next = now + std::chrono::seconds(5);
        return true;
    }
    size_t Bytes() const { return used*block; }
    size_t Count() const { return history.size(); }
    template<class Save> void Capture(Save save) {
        auto state = Encode(save);
        if (state.chunks.size() > limit/2)
            throw std::runtime_error("Increase rewind memory for this game");
        history.push_back(std::move(state));
        used += history.back().chunks.size();
    }
    template<class Save, class Load, class Fatal>
    void Step(Save save, Load load, Fatal fatal) {
        if (history.empty()) throw std::runtime_error("No earlier rewind point yet");
        auto rollback = Encode(save);
        try {
            Decode(history.back(),load);
        } catch (...) {
            try { Decode(rollback,load); }
            catch (...) {
                Clear();
                fatal();
                throw std::runtime_error("Reopen the game to continue");
            }
            throw;
        }
        used -= history.back().chunks.size();
        history.pop_back();
        next = {};
    }
};
} // namespace Cara::iOS
