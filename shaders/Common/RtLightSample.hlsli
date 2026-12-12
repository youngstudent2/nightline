#ifndef WW_RT_LIGHT_SAMPLE
#define WW_RT_LIGHT_SAMPLE

#include "Common/SharedCB.hlsli"

float SampleContactShadow(float2 clipXY) {
    if (rtPhase3Params.y <= 0.5) return 1.0;
    Texture2D<float> contact = ResourceDescriptorHeap[156];
    return contact.Load(int3(int2(clipXY), 0));
}

float2 SampleScreenRtLight(float2 clipXY, float3 worldPos, float3 worldN) {
    Texture2D<float4> rtLight = ResourceDescriptorHeap[69];
    const float curZ = dot(worldPos - cameraPos, cameraForward);
    const int2 last = int2((uint2(screenSize) + 1u) / 2u) - 1;
    const float2 pos = clipXY * 0.5 - 0.5;
    const int2 base = int2(floor(pos));
    const float2 fraction = frac(pos);
    const float depthScale = rcp(max(1.2, curZ * 0.08));
    float2 sum = 0.0;
    float total = 0.0;
    [unroll] for (int y = 0; y < 2; ++y) {
        [unroll] for (int x = 0; x < 2; ++x) {
            const float4 tap = rtLight.Load(int3(clamp(base + int2(x, y), 0, last), 0));
            const float bilinear = (x ? fraction.x : 1.0 - fraction.x) * (y ? fraction.y : 1.0 - fraction.y);
            const float w = bilinear * exp(-abs(tap.b - curZ) * depthScale - abs(tap.a - worldN.y) * 4.5);
            sum += tap.rg * w;
            total += w;
        }
    }
    // A subpixel foreground surface can miss all four samples at a depth discontinuity.
    float2 result = total > 1e-6 ? saturate(sum / total) : float2(1.0, 1.0);
    result.x = min(result.x, SampleContactShadow(clipXY));
    return result;
}
#endif
