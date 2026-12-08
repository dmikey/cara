// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstdint>
#include <limits>
namespace OpenGL::CopyImageAdmission {
struct Image {
    bool registered{}, custom{}, rgba8{}, color{};
    std::uint32_t name{}, width{}, height{}, scale{}, max_level{};
    std::uint64_t address{}, bytes{}, host{}, host_available{}, last_host{};
};
struct Rect {std::uint32_t left{}, bottom{}, right{}, top{};};
enum class Reject : unsigned { None, ImageKind, Storage, RectBounds, Size, GuestAlias, HostAlias };
inline bool Disjoint(std::uint64_t a,std::uint64_t n,std::uint64_t b,std::uint64_t m) {
    constexpr auto max=std::numeric_limits<std::uint64_t>::max();
    return n && m && a<=max-n && b<=max-m && (a+n<=b || b+m<=a);
}
inline bool Bounds(Rect r,Image i) {
    return r.left<r.right && r.bottom<r.top && r.right<=i.width && r.top<=i.height &&
        i.width<=std::uint32_t(std::numeric_limits<std::int32_t>::max()) &&
        i.height<=std::uint32_t(std::numeric_limits<std::int32_t>::max());
}
inline Reject Check(Image s,Rect a,Image d,Rect b) {
    if(!s.registered || !d.registered || s.custom || d.custom || !s.rgba8 || !d.rgba8 ||
       !s.color || !d.color)return Reject::ImageKind;
    if(!s.name || !d.name || s.name==d.name || s.scale!=1 || d.scale!=1 ||
       s.max_level || d.max_level)return Reject::Storage;
    if(!Bounds(a,s) || !Bounds(b,d))return Reject::RectBounds;
    if(a.right-a.left!=b.right-b.left || a.top-a.bottom!=b.top-b.bottom)return Reject::Size;
    if(!Disjoint(s.address,s.bytes,d.address,d.bytes))return Reject::GuestAlias;
    if(!s.host || !d.host || s.host_available<s.bytes || d.host_available<d.bytes ||
       !Disjoint(s.host,s.bytes,d.host,d.bytes) ||
       s.last_host!=s.host+s.bytes-1 || d.last_host!=d.host+d.bytes-1)return Reject::HostAlias;
    return Reject::None;
}
} // namespace OpenGL::CopyImageAdmission
