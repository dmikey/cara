// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#if defined(__ANDROID__)
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <ostream>
#include <tuple>
namespace OpenGL::RemapLayoutTrace {
inline bool Enabled() {
    static const bool value = [] {
        const char* text = std::getenv("CARA_REMAP_LAYOUT_TRACE");
        return text && std::strcmp(text, "1") == 0;
    }();
    return value;
}
// Diagnostic identities are process-local creation serials, never pointers or
// cross-process GL identities. No owned surfaces/lifetimes are retained here.
inline thread_local std::uint64_t creation = 0, sequence = 0;
inline std::uint64_t NewID() { return Enabled() ? ++creation : 0; }
using Layout = std::array<std::uint64_t, 13>;
template <typename Params>
Layout ParamsOf(const Params& p, std::uint64_t id = 0, std::uint64_t handle = 0) {
    return {id, p.addr, p.end, p.size, p.width, p.height, p.stride,
            p.res_scale, unsigned(p.pixel_format), unsigned(p.type),
            std::uint64_t(p.is_tiled), handle, 0};
}
template <typename Surface> Layout SurfaceOf(const Surface& s) {
    auto value = ParamsOf(s, s.remap_trace_id, s.texture.handle);
    value[12] = s.registered;
    return value;
}
using Key = std::tuple<Layout, Layout, Layout, std::array<std::uint64_t, 8>>;
struct Counts { std::uint64_t calls=0, bytes=0, first=0, last=0, first_frame=0, last_frame=0; };
inline thread_local std::map<Key, Counts> remaps, ties;
inline thread_local std::uint64_t remap_calls=0, remap_bytes=0, remap_dropped=0, ties_seen=0, ties_dropped=0;
inline void Add(std::map<Key, Counts>& rows, const Key& key, std::uint64_t bytes,
                std::uint64_t frame, std::uint64_t& dropped) {
    const auto serial = ++sequence;
    auto it = rows.find(key);
    if (it == rows.end()) {
        if (rows.size() >= 2048) { ++dropped; return; }
        it = rows.emplace(key, Counts{}).first;
        it->second.first = serial; it->second.first_frame = frame;
    }
    auto& count = it->second;
    ++count.calls; count.bytes += bytes; count.last = serial; count.last_frame = frame;
}
template <typename Surface, typename Params>
void Remap(const Surface& src, const Surface& dst, const Params& requested,
           std::uint64_t begin, std::uint64_t end, std::uint64_t frame) {
    if (!Enabled()) return;
    ++remap_calls; remap_bytes += end-begin;
    const auto& owner = src.last_remap_owner;
    Add(remaps, {SurfaceOf(src), SurfaceOf(dst), ParamsOf(requested),
        {begin, end, unsigned(owner.origin), std::uint64_t(owner.vertex_entry+1),
         owner.begin, owner.end, std::uint64_t(src.CanSubRect(requested)),
         std::uint64_t(src.IsRegionValid(requested.GetInterval()))}}, end-begin, frame, remap_dropped);
}
template <typename Params, typename Surface>
void Tie(const Params& query, const Surface& current, const Surface& candidate,
         unsigned flags, unsigned scale_mode, std::uint64_t begin, std::uint64_t end,
         bool valid, std::uint64_t frame) {
    if (!Enabled()) return;
    ++ties_seen;
    Add(ties, {ParamsOf(query), SurfaceOf(current), SurfaceOf(candidate),
        {flags, scale_mode, begin, end, std::uint64_t(valid), 0, 0, 0}}, 0, frame, ties_dropped);
}
template <typename Values>
inline void WriteArray(std::ostream& out, const Values& values) {
    out << '['; bool first=true;
    for (auto value: values) { if (!first) out << ','; first=false; out << value; }
    out << ']';
}
inline bool Write(std::ostream& out) {
    out << "{\"schema\":1,\"creation_count\":" << creation
        << ",\"remap_calls\":" << remap_calls << ",\"remap_bytes\":" << remap_bytes
        << ",\"remap_dropped\":" << remap_dropped << ",\"ties_seen\":" << ties_seen
        << ",\"ties_dropped\":" << ties_dropped;
    const auto write_rows = [&](const char* name, const auto& rows) {
        out << ",\"" << name << "\":["; bool first=true;
        for (const auto& [key,c]:rows) {
            if (!first) out << ','; first=false;
            out << "{\"a\":"; WriteArray(out,std::get<0>(key));
            out << ",\"b\":"; WriteArray(out,std::get<1>(key));
            out << ",\"query\":"; WriteArray(out,std::get<2>(key));
            out << ",\"extra\":"; WriteArray(out,std::get<3>(key));
            out << ",\"calls\":" << c.calls << ",\"bytes\":" << c.bytes
                << ",\"first\":" << c.first << ",\"last\":" << c.last
                << ",\"first_frame\":" << c.first_frame << ",\"last_frame\":" << c.last_frame << '}';
        }
        out << ']';
    };
    write_rows("remaps",remaps); write_rows("ties",ties); out << "}\n";
    return out.good();
}
} // namespace OpenGL::RemapLayoutTrace
#endif
