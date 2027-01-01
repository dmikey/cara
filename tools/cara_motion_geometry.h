// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <simd/simd.h>
#include <cassert>
#include <cmath>
// Reference for validated post-vertex positions, never guess the meaning of
// a PICA constant register. Right-handed view, Metal depth 0..1.
namespace MotionGeometry {
using M=simd_float4x4;
using F=simd_float4;
inline M translation(float x,float y=0.f) {
    M m=matrix_identity_float4x4;
    m.columns[3]=F{x,y,0,1};return m;
}
inline M projection() {
    M m{};
    constexpr float n=.1f,f=100.f;
    const float y=1.f/std::tan(3.14159265f/6);
    m.columns[0].x=y*.6f;
    m.columns[1].y=y;
    m.columns[2]=F{0,0,f/(n-f),-1};
    m.columns[3].z=n*f/(n-f);
    return m;
}
inline simd_float3 lcd(M camera,M model,F vertex) {
    const F v=simd_mul(projection(),simd_mul(camera,simd_mul(model,vertex)));
    assert(v.w>0 && v.z>=0 && v.z<=v.w);
    return {(1+v.x/v.w)*200,(1-v.y/v.w)*120,v.z/v.w};
}
struct Pass {
    M view,model;
    simd_float3 projected;
};
inline Pass pass(int step,bool object,bool front) {
    const float distance=front?2.f:5.f;
    const float displacement=4.f*step*distance/(120*projection().columns[1].y);
    M view=translation(object?0:displacement);
    M model=translation(front?displacement:0);
    auto q=lcd(view,model,F{0,0,-distance,1});
    for(float x:{-.3f,.3f})for(float y:{-.25f,.25f}) {
        const F vertex{x,y,-distance,1};
        const auto p=lcd(view,model,vertex);
        const auto rest=lcd(matrix_identity_float4x4,matrix_identity_float4x4,vertex);
        assert(std::abs(p.x-rest.x-(q.x-200))<.0001f && std::abs(p.y-rest.y)<.0001f);
    }
    return {view,model,q};
}
}
