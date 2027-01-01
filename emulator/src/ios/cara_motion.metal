// SPDX-License-Identifier: GPL-2.0-or-later
#include <metal_stdlib>
using namespace metal;
// Atlas coordinates follow the GLES framebuffer (bottom first). Motion is
// always local to the top LCD. No sample can reach the touch screen.
using Image = texture2d<float, access::read>;
float3 color(Image t, int2 p) {
    return t.read(uint2(clamp(p,int2(0),int2(399,239)))+uint2(0,t.get_height()-240)).rgb;
}
float diff(float3 x,float3 y) { return dot(abs(x-y),float3(.28,.51,.21)); }
float cost(Image a, Image b, int2 p, int2 v) {
    float error=0;
    for (int i=-3;i<=3;i+=2)
        for (int j=-3;j<=3;j+=2) {
            int2 q=p+int2(i,j);
            error+=diff(color(a,q),color(b,q+v));
        }
    return error/16;
}
// Two directions. Confidence requires a good fit and improvement over holding.
kernel void estimate(Image a [[texture(0)]],Image b [[texture(1)]],
                     texture2d<float,access::write> field [[texture(2)]],
                     uint2 id [[thread_position_in_grid]]) {
    int2 p=int2(id)*8+4;
    float initial=cost(a,b,p,0);
    float best=initial;
    int2 v=0;
    if(initial>.012) {
        for(int y=-8;y<=8;y+=2) for(int x=-8;x<=8;x+=2) {
            int2 d=int2(x,y);
            float score=cost(a,b,p,d)+.00035f*float(abs(x)+abs(y));
            if(score<best) {best=score; v=d;}
        }
        int2 coarse=v;
        for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
            int2 d=coarse+int2(x,y);
            float score=cost(a,b,p,d)+.00035f*float(abs(d.x)+abs(d.y));
            if(score<best) {best=score; v=d;}
        }
    }
    float confidence=saturate((initial-best)/max(initial,.015f))*(1-smoothstep(.03f,.13f,best));
    field.write(float4(float2(v),confidence,initial),id);
}
float4 flow(Image f,int2 p) { return f.read(uint2(clamp(p,int2(0),int2(399,239)))/8); }
float3 sampleAt(Image t,float2 p) {
    int2 q=int2(floor(p));
    float2 r=fract(p);
    return mix(mix(color(t,q),color(t,q+int2(1,0)),r.x),
               mix(color(t,q+int2(0,1)),color(t,q+1),r.x),r.y);
}
// Reject inconsistent correspondences, edges outside the LCD, cuts, and
// revealed content. Preserve stationary glyphs. Never blend unmatched pixels.
kernel void midpoint(Image a [[texture(0)]], Image b [[texture(1)]],
                     Image forward [[texture(2)]], Image backward [[texture(3)]],
                     texture2d<float,access::write> out [[texture(4)]],
                     uint2 id [[thread_position_in_grid]]) {
    int2 p=int2(id);
    float3 old=color(a,p), now=color(b,p);
    float3 result=now;
    if (diff(old,now)>.003f || diff(color(a,p+int2(1,0)),color(b,p+int2(1,0)))>.012f || diff(color(a,p-int2(1,0)),color(b,p-int2(1,0)))>.012f) {
        float best=.105f;
        const int2 offsets[5]={int2(0),int2(-8,0),int2(8,0),int2(0,-8),int2(0,8)};
        // At a silhouette the tile center may belong to the other surface.
        // Consider nearby displacement only when the center is uncertain.
        for(int k=0;k<5 && best>.012f;k++) {
            for(int i=0;i<2;i++) {
                float4 proposal=i==0?flow(forward,p+offsets[k]):flow(backward,p+offsets[k]);
                if(proposal.z<.4f)continue;
                float2 d=i==0?proposal.xy:-proposal.xy;
                float2 l=float2(p)-.5f*d, r=float2(p)+.5f*d;
                if(all(l>=0)&&all(r>=0)&&all(l<=float2(399,239))&&all(r<=float2(399,239))) {
                    float4 f=flow(forward,int2(round(l))), g=flow(backward,int2(round(r)));
                    float4 counterpart=i==0?g:f;
                    if (diff(old,now)<.003f && (k>0 || min(f.z,g.z)<.65f))continue;
                    if(counterpart.z<.35f || length(counterpart.xy+(i==0?d:-d))>1.1f)continue;
                    float3 x=sampleAt(a,l),y=sampleAt(b,r);
                    float local=diff(x,y);
                    for(int j=1;j<=4;j++){
                        float2 delta=float2(offsets[j])*.125f;
                        local+=.35f*diff(sampleAt(a,l+delta),sampleAt(b,r+delta));
                    }
                    float score=local+.015f*(2-proposal.z-counterpart.z);
                    if(score<best) { best=score; result=(x+y)*.5f; }
                }
            }
        }
    }
    out.write(float4(result,1),id);
}
struct Vertex {float4 pos [[position]]; float2 uv;};
vertex Vertex triangle(uint id [[vertex_id]]) {
    float2 q=float2((id<<1)&2,id&2);
    return {float4(q*2-1,0,1),q};
}
fragment float4 lcd(Vertex in [[stage_in]], Image atlas [[texture(0)]],
                    constant uint4& rect [[buffer(0)]]) {
    uint2 p=min(uint2(saturate(in.uv)*float2(rect.zw)),rect.zw-1);
    return float4(atlas.read(rect.xy+p).rgb,1);
}
