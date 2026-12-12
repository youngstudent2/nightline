#include "Common/SharedCB.hlsli"
cbuffer LensPass : register(b1) { uint bloomSlot; }
SamplerState linearClamp : register(s0);

[numthreads(8, 8, 1)]
void LensFlareCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = (uint2(displayMetrics.xy) + 3) / 4;
    if (any(id.xy >= size)) return;
    Texture2D<float4> bloom = ResourceDescriptorHeap[bloomSlot];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[110];
    float2 uv = (id.xy + 0.5) / size;
    float3 sum = 0;
    // Horizontal cyberpunk anamorphic streak from very bright HDR neon/skyline peaks only (no circular rainbows!)
    static const float offs[7] = {-0.14, -0.09, -0.045, 0.0, 0.045, 0.09, 0.14};
    static const float wts[7]  = {0.04,  0.08,  0.14,   0.18, 0.14,  0.08, 0.04};
    [unroll] for (uint i = 0; i < 7; ++i) {
        const float2 p = float2(uv.x + offs[i], uv.y);
        if (p.x >= 0.0 && p.x <= 1.0) {
            const float3 s = max(0.0, bloom.SampleLevel(linearClamp, p, 0).rgb - 2.4);
            sum += s * wts[i] * float3(0.42, 0.84, 1.15);
        }
    }
    // Single subtle mirrored secondary ghost at high HDR threshold
    const float2 mirrorUv = 1.0 - uv;
    const float3 ghost = max(0.0, bloom.SampleLevel(linearClamp, mirrorUv, 0).rgb - 3.5);
    const float edgeFade = pow(saturate(1.0 - length(mirrorUv - 0.5) * 1.414), 2.0);
    sum += ghost * edgeFade * 0.06;
    dst[id.xy] = float4(sum, 1);
}
