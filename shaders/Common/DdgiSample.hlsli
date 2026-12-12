#ifndef WW_DDGI_SAMPLE
#define WW_DDGI_SAMPLE
#include "Common/SharedCB.hlsli"

// Gutters keep all bilinear taps inside the atlas, including its outermost tiles.
#include "Common/Noise.hlsli"
float2 OctEncode(float3 n) {
    n /= max(dot(abs(n), 1.0.xxx), 1e-10);
    return n.z >= 0 ? n.xy : (1 - abs(n.yx)) * select(n.xy < 0, -1.0, 1.0);
}
float3 OctDecode(float2 uv) {
    float3 n = float3(uv, 1 - abs(uv.x) - abs(uv.y));
    n.xy += select(uv < 0, 1.0, -1.0) * saturate(-n.z);
    return normalize(n);
}
float4 DdgiOrigin(uint i) { return i == 0 ? ddgiOrigin0 : i == 1 ? ddgiOrigin1 : ddgiOrigin2; }
float4 DdgiScroll(uint i) { return i == 0 ? ddgiScroll0 : i == 1 ? ddgiScroll1 : ddgiScroll2; }

uint2 DdgiTile(int3 logical, int3 originCell) {
    uint3 p = uint3(logical + originCell) & uint3(15, 7, 15);
    return uint2(p.x + (p.y & 3u) * 16, p.z + (p.y >> 2) * 16);
}

float4 SampleDdgiCascade(uint i, float3 worldPos, float3 normal, float3 viewDir) {
    float4 origin = DdgiOrigin(i);
    float3 biasPos = worldPos + (normal * 0.22 + viewDir * 0.78) * (origin.w * 0.14);
    float3 grid = (biasPos - origin.xyz) / origin.w;
    float3 edge = min(grid, float3(15,7,15) - grid);
    float coverage = smoothstep(0, 1, min(edge.x, min(edge.y, edge.z)));
    if (coverage <= 0) return 0;

    Texture2D<float4> irradiance = ResourceDescriptorHeap[172 + 2*i];
    Texture2D<float2> moments = ResourceDescriptorHeap[178 + 2*i];
    int3 base = int3(floor(grid));
    float3 blend = frac(grid);
    float2 irrOffset = 1 + (OctEncode(normal) * 0.5 + 0.5) * 8;
    float3 color = 0;
    float weightSum = 0;
    [unroll] for (uint corner = 0; corner < 8; ++corner) {
        int3 offset = int3(corner & 1, (corner >> 1) & 1, corner >> 2);
        float3 delta = (offset - blend) * origin.w; // biased surface to probe
        float dist = length(delta);
        float3 dir = delta / max(1e-5, dist);
        uint2 tile = DdgiTile(base + offset, int3(DdgiScroll(i).xyz));
        float2 distOffset = 1 + (OctEncode(-dir) * 0.5 + 0.5) * 14;
        float2 m = moments.SampleLevel(linearWrap, (tile * 16 + distOffset) / float2(1024,512), 0);
        float variance = max(origin.w * origin.w * 1e-4, m.y - m.x*m.x);
        float excess = max(0, dist - m.x);
        float visibility = variance / (variance + excess * excess);
        float4 tap = irradiance.SampleLevel(linearWrap, (tile * 10 + irrOffset) / float2(640,320), 0);
        float back = max(0.0001, dot(dir,normal) * 0.5 + 0.5);
        float3 tri = lerp(1 - blend, blend, float3(offset));
        float w = tri.x * tri.y * tri.z * (back*back + 0.05) * visibility*visibility*visibility * tap.a;
        color += pow(max(0, tap.rgb), 2.2) * w;
        weightSum += w;
    }
    return float4(color / max(weightSum, 1e-8), coverage * smoothstep(0.0001, 0.025, weightSum));
}

float4 SampleClipmapDdgi(float3 worldPos, float3 normal, float3 viewDir) {
    if (rtPhase3Params.x <= 0.5) return 0;
    float4 sum = 0;
    [loop] for (uint i = 0; i < 3; ++i) {
        float4 probe = SampleDdgiCascade(i, worldPos, normal, viewDir);
        float weight = (1 - sum.a) * probe.a;
        sum += float4(probe.rgb, 1) * weight;
        if (sum.a >= 0.9999) break;
    }
    return float4(sum.rgb / max(sum.a, 1e-8), sum.a);
}
#endif
