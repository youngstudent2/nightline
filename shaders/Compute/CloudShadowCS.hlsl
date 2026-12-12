#include "Common/SharedCB.hlsli"
#include "Common/CloudVolume.hlsli"

[numthreads(8,8,1)]
void CloudShadowCS(uint3 id : SV_DispatchThreadID) {
    float2 xz = cloudShadowOrigin.xz + ((id.xy+0.5)/512*2-1)*cloudShadowOrigin.w;
    float3 base = float3(xz.x,CloudBase,xz.y);
    float ds = (CloudTop-CloudBase)/(6*max(sunDir.y,0.035));
    float depth = 0;
    if (sunDir.y > 0) {
        [unroll] for (uint i=0; i<6; ++i)
            depth += CloudDensity3D(base+sunDir*((i+0.5)*ds)) * ds * 0.0022;
    }
    RWTexture2D<float2> result = ResourceDescriptorHeap[213];
    result[id.xy] = float2(exp(-depth*1.15),depth);
}
