#include "Common/SharedCB.hlsli"
cbuffer DofPass : register(b1) { uint resolvedSceneSlot; }
SamplerState linearClamp : register(s0);

[numthreads(8, 8, 1)]
void CocCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = uint2(displayMetrics.xy);
    if (any(id.xy >= (size + 1) / 2)) return;
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    RWTexture2D<float> coc = ResourceDescriptorHeap[112];
    float2 uv = (id.xy + 0.5) / ((size + 1) / 2);
    int2 base = int2(floor(uv * screenSize - 0.5));
    float closest = 0;
    [unroll] for (uint i = 0; i < 4; ++i)
        closest = max(closest, depth.Load(int3(clamp(base + int2(i & 1, i >> 1), 0, int2(screenSize) - 1), 0)));
    coc[id.xy] = OpticalCoc(OpticalViewDepth(closest));
}

[numthreads(8, 8, 1)]
void BokehGatherCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = (uint2(displayMetrics.xy) + 1) / 2;
    if (any(id.xy >= size)) return;
    Texture2D<float> coc = ResourceDescriptorHeap[111];
    Texture2D<float4> scene = ResourceDescriptorHeap[resolvedSceneSlot];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[114];
    float2 uv = (id.xy + 0.5) / size;
    float center = coc.Load(int3(id.xy, 0));
    float3 sum = scene.SampleLevel(linearClamp, uv, 0).rgb;
    float weight = 1;
    if (abs(center) > 0.01) {
        [unroll] for (uint i = 0; i < 16; ++i) {
            float angle = i * 2.39996323;
            float2 disk = float2(cos(angle), sin(angle)) * sqrt((i + 0.5) / 16.0);
            float2 p = uv + disk * abs(center) / size;
            float sampleCoc = coc.SampleLevel(linearClamp, p, 0);
            float3 c = scene.SampleLevel(linearClamp, p, 0).rgb;
            float w = (center <= 0 || sampleCoc >= center - 0.5) ?
                      1 + 0.2 * saturate(dot(c, float3(0.2126, 0.7152, 0.0722))) : 0;
            sum += c * w;
            weight += w;
        }
    }
    dst[id.xy] = float4(sum / weight, saturate(abs(center) / 1.5));
}

[numthreads(8, 8, 1)]
void BokehTentCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = (uint2(displayMetrics.xy) + 1) / 2;
    if (any(id.xy >= size)) return;
    Texture2D<float4> src = ResourceDescriptorHeap[113];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[116];
    // Four bilinear taps exactly integrate the separable 1:2:1 tent.
    float4 sum = 0;
    [unroll] for (int y = 0; y < 2; ++y)
        [unroll] for (int x = 0; x < 2; ++x) {
            float4 tap = src.SampleLevel(linearClamp, (float2(id.xy) + float2(x,y)) / size, 0);
            sum += tap;
        }
    dst[id.xy] = sum * 0.25;
}
