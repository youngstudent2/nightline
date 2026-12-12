#include "Common/SharedCB.hlsli"

cbuffer BloomPass : register(b1) {
    uint inputSlot, outputSlot, currentSlot, level;
    uint flags;
    float filterRadius;
}
SamplerState linearClamp : register(s0);

float Karis(float3 c) { return rcp(1.0 + dot(c, float3(0.2126, 0.7152, 0.0722))); }
float3 BrightPass(float3 c) {
    c = clamp(c, 0.0, 10.0);
    float brightness = max(c.r, max(c.g, c.b));
    float soft = clamp(brightness - 1.55 + 0.65, 0.0, 1.30);
    return c * (max(brightness - 1.55, soft * soft / 2.60) / max(brightness, 1e-5));
}

[numthreads(8, 8, 1)]
void PrefilterCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = uint2(displayMetrics.xy);
    if (any(id.xy >= (size + 1) / 2)) return;
    Texture2D<float4> src = ResourceDescriptorHeap[inputSlot];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[outputSlot];
    float3 sum = 0;
    float weights = 0;
    [unroll] for (uint i = 0; i < 4; ++i) {
        uint2 px = min(id.xy * 2 + uint2(i & 1, i >> 1), size - 1);
        float3 c = BrightPass(src.Load(int3(px, 0)).rgb);
        float w = Karis(c);
        sum += c * w;
        weights += w;
    }
    dst[id.xy] = float4(sum / weights, 1);
}

[numthreads(8, 8, 1)]
void DownsampleCS(uint3 id : SV_DispatchThreadID) {
    Texture2D<float4> src = ResourceDescriptorHeap[inputSlot];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[outputSlot];
    uint2 size, sourceSize;
    dst.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    src.GetDimensions(sourceSize.x, sourceSize.y);
    float2 uv = (id.xy + 0.5) / size;
    float2 texel = rcp(float2(sourceSize));
#define TAP(x,y) src.SampleLevel(linearClamp, uv + float2(x,y) * texel, 0).rgb
    float3 a = TAP(-2,-2), b = TAP(0,-2), c = TAP(2,-2);
    float3 d = TAP(-2, 0), e = TAP(0, 0), f = TAP(2, 0);
    float3 g = TAP(-2, 2), h = TAP(0, 2), i = TAP(2, 2);
    float3 groups[5] = {
        (TAP(-1,-1) + TAP(1,-1) + TAP(-1,1) + TAP(1,1)) * 0.25,
        (a+b+d+e)*0.25, (b+c+e+f)*0.25, (d+e+g+h)*0.25, (e+f+h+i)*0.25
    };
#undef TAP
    float3 sum = 0;
    float weights = 0;
    [unroll] for (uint j = 0; j < 5; ++j) {
        float w = (j == 0 ? 0.5 : 0.125) * ((flags & 1u) ? Karis(groups[j]) : 1);
        sum += groups[j] * w;
        weights += w;
    }
    dst[id.xy] = float4(sum / weights, 1);
}

[numthreads(8, 8, 1)]
void UpsampleCS(uint3 id : SV_DispatchThreadID) {
    Texture2D<float4> src = ResourceDescriptorHeap[inputSlot];
    Texture2D<float4> cur = ResourceDescriptorHeap[currentSlot];
    RWTexture2D<float4> dst = ResourceDescriptorHeap[outputSlot];
    uint2 size, sourceSize;
    dst.GetDimensions(size.x, size.y);
    if (any(id.xy >= size)) return;
    src.GetDimensions(sourceSize.x, sourceSize.y);
    float2 uv = (id.xy + 0.5) / size;
    float2 stepUv = filterRadius / float2(sourceSize);
    float3 tent = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
            tent += src.SampleLevel(linearClamp, uv + float2(x,y) * stepUv, 0).rgb *
                    ((2 - abs(x)) * (2 - abs(y)) / 16.0);
    float t = saturate(level / 4.0);
    float3 tint = lerp(1.0, float3(1.10, 0.95, 0.84), postOpticalA.w * t);
    dst[id.xy] = float4(lerp(cur.Load(int3(id.xy, 0)).rgb, tent * tint, lerp(0.68, 0.52, t)), 1);
}
