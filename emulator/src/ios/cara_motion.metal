// SPDX-License-Identifier: GPL-2.0-or-later
#include <metal_stdlib>
using namespace metal;
// Atlas coordinates follow the GLES framebuffer (bottom first). Motion is
// always local to the top LCD. No sample can reach the touch screen.
using Image = texture2d<float, access::read>;
// Limits belong to the output pixel, never to a displaced sample. Stereo
// splits the 50-column field into two exact sets of 25 eight-pixel tiles.
struct Eye {
    int left, right;
    int2 bound(int2 p) const { return int2(clamp(p.x,left,right),p.y); }
};
Eye eyeAt(int x,int width) {
    int left=x>=width ? width : 0;
    return {left,left+width-1};
}
float3 color(Image t, int2 p, Eye eye) {
    p=eye.bound(p);
    int h=int(t.get_width()/400)*240;
    int2 q=clamp(p,int2(0),int2(int(t.get_width())-1,h-1));
    return t.read(uint2(q)+uint2(0,t.get_height()-h)).rgb;
}
float diff(float3 x,float3 y) { return dot(abs(x-y),float3(.28,.51,.21)); }
float cost(Image a, Image b, int2 p, int2 v, Eye eye) {
    float error=0;
    for (int i=-3;i<=3;i+=2)
        for (int j=-3;j<=3;j+=2) {
            int2 q=p+int2(i,j);
            // Search in guest pixels and sample the full-resolution inputs.
            int scale=int(a.get_width()/400);
            error+=diff(color(a,q*scale+scale/2,eye),color(b,(q+v)*scale+scale/2,eye));
        }
    return error/16;
}
// Two directions. Confidence requires a good fit and improvement over holding.
kernel void estimate(Image a [[texture(0)]],Image b [[texture(1)]],
                     texture2d<float,access::write> field [[texture(2)]],
                     constant uint& eyeWidth [[buffer(0)]],
                     uint2 id [[thread_position_in_grid]]) {
    int2 p=int2(id)*8+4;
    int scale=int(a.get_width()/400);
    Eye eye=eyeAt(p.x*scale,int(eyeWidth)*scale);
    float initial=cost(a,b,p,0,eye);
    float best=initial;
    int2 v=0;
    if(initial>.012) {
        for(int y=-8;y<=8;y+=2) for(int x=-8;x<=8;x+=2) {
            int2 d=int2(x,y);
            float score=cost(a,b,p,d,eye)+.00035f*float(abs(x)+abs(y));
            if(score<best) {best=score; v=d;}
        }
        int2 coarse=v;
        for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++) {
            int2 d=coarse+int2(x,y);
            float score=cost(a,b,p,d,eye)+.00035f*float(abs(d.x)+abs(d.y));
            if(score<best) {best=score; v=d;}
        }
    }
    float confidence=saturate((initial-best)/max(initial,.015f))*(1-smoothstep(.03f,.13f,best));
    field.write(float4(float2(v),confidence,initial),id);
}
float4 flow(Image f,int2 p,Eye eye) { return f.read(uint2(clamp(eye.bound(p),int2(0),int2(399,239)))/8); }
float3 sampleAt(Image t,float2 p,Eye eye) {
    int2 q=int2(floor(p));
    float2 r=fract(p);
    return mix(mix(color(t,q,eye),color(t,q+int2(1,0),eye),r.x),
               mix(color(t,q+int2(0,1),eye),color(t,q+1,eye),r.x),r.y);
}
// Reject inconsistent correspondences, edges outside the LCD, cuts, and
// revealed content. Preserve stationary glyphs. Never blend unmatched pixels.
kernel void midpoint(Image a [[texture(0)]], Image b [[texture(1)]],
                     Image forward [[texture(2)]], Image backward [[texture(3)]],
                     texture2d<float,access::write> out [[texture(4)]],
                     constant uint& eyeWidth [[buffer(0)]],
                     uint2 id [[thread_position_in_grid]]) {
    int2 p=int2(id);
    int scale=int(a.get_width()/400);
    Eye eye=eyeAt(p.x,int(eyeWidth)*scale);
    Eye fieldEye=eyeAt(p.x/scale,int(eyeWidth));
    float2 lower=float2(eye.left,0),limit=float2(eye.right,240*scale-1);
    float3 old=color(a,p,eye), now=color(b,p,eye);
    float3 result=now;
    if (diff(old,now)>.003f || diff(color(a,p+int2(1,0),eye),color(b,p+int2(1,0),eye))>.012f || diff(color(a,p-int2(1,0),eye),color(b,p-int2(1,0),eye))>.012f) {
        float best=.105f;
        const int2 offsets[5]={int2(0),int2(-8,0),int2(8,0),int2(0,-8),int2(0,8)};
        // At a silhouette the tile center may belong to the other surface.
        // Consider nearby displacement only when the center is uncertain.
        for(int k=0;k<5 && best>.012f;k++) {
            for(int i=0;i<2;i++) {
                float4 proposal=i==0?flow(forward,p/scale+offsets[k],fieldEye):flow(backward,p/scale+offsets[k],fieldEye);
                if(proposal.z<.4f)continue;
                float2 guest=i==0?proposal.xy:-proposal.xy;
                float2 d=guest*float(scale);
                float2 l=float2(p)-.5f*d, r=float2(p)+.5f*d;
                if(all(l>=lower)&&all(r>=lower)&&all(l<=limit)&&all(r<=limit)) {
                    float4 f=flow(forward,int2(round(l))/scale,fieldEye), g=flow(backward,int2(round(r))/scale,fieldEye);
                    float4 counterpart=i==0?g:f;
                    if (diff(old,now)<.003f && (k>0 || min(f.z,g.z)<.65f))continue;
                    if(counterpart.z<.35f || length(counterpart.xy+(i==0?guest:-guest))>1.1f)continue;
                    float3 x=sampleAt(a,l,eye),y=sampleAt(b,r,eye);
                    float local=diff(x,y);
                    for(int j=1;j<=4;j++){
                        float2 delta=float2(offsets[j])*.125f;
                        local+=.35f*diff(sampleAt(a,l+delta,eye),sampleAt(b,r+delta,eye));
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
// Emulate the nearest-neighbor GLES staging blit without allocating an atlas.
// Clamp each tap to its LCD before mapping staged pixel centers to render pixels.
float3 panelTap(Image atlas, uint4 rect, uint2 scales, Eye eye, int2 pixel) {
    pixel=eye.bound(pixel);
    uint2 p=uint2(clamp(pixel,int2(0),int2(rect.zw)-1));
    uint2 src=scales.x==scales.y ? p : ((2*p+1)*scales.x)/(2*scales.y);
    return atlas.read(rect.xy+src).rgb;
}
fragment float4 lcd(Vertex in [[stage_in]], Image atlas [[texture(0)]],
                    constant uint4* panel [[buffer(0)]]) {
    uint4 rect=panel[0], mode=panel[1], viewport=panel[2];
    uint2 p=uint2(int2(in.pos.xy)-as_type<int2>(viewport.xy));
    p.y=viewport.w-1-p.y;
    uint2 numer=(2*p+1)*rect.zw, denom=2*viewport.zw;
    // At an exact center tie the right eye owns the pixel, matching nearest.
    Eye eye=eyeAt(int(numer.x/denom.x),int(rect.z)/(mode.w?2:1));
    if (!mode.z)
        return float4(panelTap(atlas,rect,mode.xy,eye,int2(numer/denom)),1);
    float2 pos=float2(numer)/float2(denom)-0.5f;
    int2 i=int2(floor(pos));
    float2 f=pos-float2(i);
    float3 a=mix(panelTap(atlas,rect,mode.xy,eye,i),
                 panelTap(atlas,rect,mode.xy,eye,i+int2(1,0)),f.x);
    float3 b=mix(panelTap(atlas,rect,mode.xy,eye,i+int2(0,1)),
                 panelTap(atlas,rect,mode.xy,eye,i+int2(1,1)),f.x);
    return float4(mix(a,b,f.y),1);
}
