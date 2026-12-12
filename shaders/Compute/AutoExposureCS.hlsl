#include "Common/SharedCB.hlsli"

cbuffer ExposurePass : register(b1) { uint resolvedSceneSlot; }
groupshared uint gsHist[64];

[numthreads(64, 1, 1)]
void ClearHistogramCS(uint lane : SV_GroupIndex) {
    RWByteAddressBuffer hist = ResourceDescriptorHeap[103];
    hist.Store(lane * 4, 0);
}

[numthreads(16, 16, 1)]
void HistogramCS(uint3 id : SV_DispatchThreadID, uint lane : SV_GroupIndex) {
    if (lane < 64) gsHist[lane] = 0;
    GroupMemoryBarrierWithGroupSync();
    uint2 px = id.xy * 2;
    if (all(px < uint2(displayMetrics.xy))) {
        Texture2D<float4> scene = ResourceDescriptorHeap[resolvedSceneSlot];
        float lum = dot(scene.Load(int3(px, 0)).rgb, float3(0.2126, 0.7152, 0.0722));
        uint bin = lum < 1e-4 ? 0 : (uint)(saturate((log2(lum) + 6) / 12) * 62 + 1);
        float2 offset = (px + 0.5) * displayMetrics.zw - 0.5;
        uint w = (uint)round(lerp(1.0, 8.0, exp(-2.2 * dot(offset, offset))));
        InterlockedAdd(gsHist[bin], w);
    }
    GroupMemoryBarrierWithGroupSync();
    if (lane < 64) {
        uint count = gsHist[lane];
        if (count != 0) {
            RWByteAddressBuffer hist = ResourceDescriptorHeap[103];
            hist.InterlockedAdd(lane * 4, count);
        }
    }
}

[numthreads(64, 1, 1)]
void AdaptCS(uint lane : SV_GroupIndex) {
    RWByteAddressBuffer hist = ResourceDescriptorHeap[103];
    gsHist[lane] = hist.Load(4 * lane);
    GroupMemoryBarrierWithGroupSync();
    if (lane != 0) return;
    uint total = 0;
    for (uint i = 0; i < 64; ++i) total += gsHist[i];
    float low = total * 0.10, high = total * 0.85;
    uint prefix = 0;
    float sum = 0;
    for (uint j = 0; j < 64; ++j) {
        uint end = prefix + gsHist[j];
        float kept = max(0.0, min(float(end), high) - max(float(prefix), low));
        float logLum = clamp(-6.0 + (float(j) - 0.5) * (12.0 / 62.0), -6.0, 6.0);
        sum += logLum * kept;
        prefix = end;
    }
    float avgLum = exp2(sum / max(high - low, 1.0));
    float target = clamp(0.20 / max(avgLum, 0.005), 0.78, 1.30);
    RWTexture2D<float2> exposure = ResourceDescriptorHeap[105];
    float previous = exposure[uint2(0, 0)].x;
    float rate = target > previous ? 2.2 : 1.4;
    float adapted = taaParams.z < 0.5 || dt <= 0 || previous <= 0 ? target :
                    lerp(previous, target, 1.0 - exp(-dt * rate));
    exposure[uint2(0, 0)] = float2(adapted, avgLum);
}
