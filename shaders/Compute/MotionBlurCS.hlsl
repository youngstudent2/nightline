#include "../Common/SharedCB.hlsli"
cbuffer BlurPass : register(b1) { uint sourceSlot; }
SamplerState linearClamp : register(s0);

float2 DisplayVelocity(float2 uv) {
    Texture2D<float2> velocity = ResourceDescriptorHeap[60];
    float2 v = -velocity.Load(int3(RenderPixel(uv), 0)) * displayMetrics.xy * upscaleParams.y;
    float radius = 24 * (displayMetrics.y / 1080);
    return v * min(1, radius / max(length(v), 1e-5));
}
uint2 TileCount() { return (uint2(displayMetrics.xy) + 15) / 16; }

[numthreads(8, 8, 1)]
void TileMaxCS(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= TileCount())) return;
    RWTexture2D<float2> tiles = ResourceDescriptorHeap[129];
    float2 longest = 0;
    [unroll] for (uint y = 2; y < 16; y += 4)
        [unroll] for (uint x = 2; x < 16; x += 4) {
            float2 uv = (id.xy * 16 + uint2(x,y) + 0.5) * displayMetrics.zw;
            float2 v = DisplayVelocity(uv);
            if (dot(v,v) > dot(longest,longest)) longest = v;
        }
    tiles[id.xy] = longest;
}

[numthreads(8, 8, 1)]
void NeighborMaxCS(uint3 id : SV_DispatchThreadID) {
    uint2 size = TileCount();
    if (any(id.xy >= size)) return;
    Texture2D<float2> tiles = ResourceDescriptorHeap[128];
    RWTexture2D<float2> neighbors = ResourceDescriptorHeap[131];
    float2 longest = 0;
    [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x) {
            float2 v = tiles.Load(int3(clamp(int2(id.xy) + int2(x,y), 0, int2(size)-1), 0));
            if (dot(v,v) > dot(longest,longest)) longest = v;
        }
    neighbors[id.xy] = longest;
}

[numthreads(8, 8, 1)]
void GatherCS(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(displayMetrics.xy))) return;
    Texture2D<float4> source = ResourceDescriptorHeap[sourceSlot];
    Texture2D<float2> neighbors = ResourceDescriptorHeap[130];
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    RWTexture2D<float4> output = ResourceDescriptorHeap[133];
    float2 dominant = neighbors.Load(int3(id.xy / 16, 0));
    float4 center = source.Load(int3(id.xy, 0));
    if (dot(dominant, dominant) < 0.25) { output[id.xy] = center; return; }
    float2 uv = (id.xy + 0.5) * displayMetrics.zw;
    float centerZ = OpticalViewDepth(depth.Load(int3(RenderPixel(uv), 0)));
    float extent = max(0.5, centerZ * 0.08);
    float2 v = DisplayVelocity(uv);
    float centerRadius = max(0.5, length(v));
    float total = 1 / centerRadius;
    float3 sum = center.rgb * total;
    float noise = frac(52.9829189 * frac(dot(id.xy, float2(0.06711056, 0.00583715)))) - 0.5;
    // Eight stratified samples and the exact center. Cone and cylinder terms estimate
    // foreground scatter, background reveal, and overlapping point spread functions.
    [unroll] for (int i = 0; i < 8; ++i) {
        float t = ((i + 0.5 + noise) / 8) * 2 - 1;
        float2 offset = t * (((i & 1) && centerRadius > 1) ? v : dominant);
        float2 tap = uv + offset * displayMetrics.zw;
        float tapZ = OpticalViewDepth(depth.Load(int3(RenderPixel(tap), 0)));
        float tapRadius = max(0.5, length(DisplayVelocity(tap)));
        float d = length(offset);
        float foreground = saturate(1 + (centerZ - tapZ) / extent);
        float background = saturate(1 + (tapZ - centerZ) / extent);
        float overlap = (1 - smoothstep(0.95*centerRadius, 1.05*centerRadius, d))
                      * (1 - smoothstep(0.95*tapRadius, 1.05*tapRadius, d));
        float weight = foreground * saturate(1 - d/tapRadius)
                     + background * saturate(1 - d/centerRadius) + 2 * overlap;
        sum += weight * source.SampleLevel(linearClamp, tap, 0).rgb;
        total += weight;
    }
    output[id.xy] = float4(sum / total, 1);
}
