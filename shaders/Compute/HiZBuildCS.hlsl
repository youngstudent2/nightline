#include "Common/SharedCB.hlsli"
cbuffer Pyramid : register(b1) { uint mip; uint width; uint height; }

[numthreads(8,8,1)]
void Mip0CS(uint2 p : SV_DispatchThreadID) {
    if (p.x >= width || p.y >= height) return;
    uint2 size = uint2(width,height), render = uint2(screenSize);
    uint2 lo = p*render/size, end = ((p+1)*render+size-1)/size;
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    RWTexture2D<float> dst = ResourceDescriptorHeap[251];
    float z=1;
    for (uint y=lo.y; y<end.y; ++y)
        for (uint x=lo.x; x<end.x; ++x) z=min(z,depth.Load(int3(x,y,0)));
    dst[p]=z;
}
[numthreads(8,8,1)]
void DownsampleCS(uint2 p : SV_DispatchThreadID) {
    if (p.x >= width || p.y >= height) return;
    RWTexture2D<float> src = ResourceDescriptorHeap[250+mip];
    RWTexture2D<float> dst = ResourceDescriptorHeap[251+mip];
    uint2 last = max(1u,uint2(hizParams.xy)>>(mip-1))-1;
    uint2 a=min(2*p,last), b=min(2*p+1,last);
    dst[p]=min(min(src[a],src[b]),min(src[uint2(a.x,b.y)],src[uint2(b.x,a.y)]));
}
