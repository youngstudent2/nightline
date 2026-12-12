#include "Common/RayScreen.hlsli"

cbuffer SvgfPass : register(b1) {
    uint srcLightSlot, dstLightSlot, momentsSlot, stepSize;
}
SamplerState linearClamp : register(s0);
groupshared float4 lightTile[10][10];

float2 PreviousLatticeUv(uint2 px, uint2 halfSize, out bool valid) {
    Texture2D<float2> velocity = ResourceDescriptorHeap[60];
    const float2 vel = velocity.Load(int3(px, 0));
    float2 prevUv = (float2(px) + 0.5) * invScreenSize - taaParams.xy * float2(0.5, -0.5) + vel;
    valid = true;
    if (vel.x <= -50.0) {
        Texture2D<float> depth = ResourceDescriptorHeap[19];
        float3 p = ReconstructWorld(px, depth.Load(int3(px, 0)));
        float4 prev = mul(float4(p, 1), prevViewProjNoJitter);
        valid = prev.w > 0.0;
        prevUv = prev.xy / max(1e-6, prev.w) * float2(0.5, -0.5) + 0.5;
    }
    valid = valid && all(prevUv >= 0) && all(prevUv <= 1);
    uint2 offset = kOffset[(uint(taaParams.w) - 1u) & 3u];
    return RenderTextureUv((prevUv * screenSize + jitterParams.zw - offset + 0.5) / (2.0 * halfSize), 2);
}

[numthreads(8, 8, 1)]
void TemporalCS(uint3 id : SV_DispatchThreadID, uint3 tid : SV_GroupThreadID, uint lane : SV_GroupIndex) {
    uint2 size = (uint2(screenSize) + 1u) / 2u;
    Texture2D<float4> source = ResourceDescriptorHeap[63];
    int2 origin = int2(id.xy) - int2(tid.xy) - 1;
    for (uint i = lane; i < 100; i += 64) {
        int2 cell = int2(i % 10, i / 10);
        lightTile[cell.y][cell.x] = source.Load(int3(clamp(origin + cell, 0, int2(size) - 1), 0));
    }
    GroupMemoryBarrierWithGroupSync();
    if (any(id.xy >= size)) return;
    // Temporal uses the four root constants as previous/current light and previous/current moments.
    RWTexture2D<float4> history = ResourceDescriptorHeap[dstLightSlot];
    RWTexture2D<float4> moments = ResourceDescriptorHeap[stepSize];
    int2 center = int2(tid.xy) + 1;
    float4 raw = lightTile[center.y][center.x];
    if (raw.b >= SkyDepth) {
        history[id.xy] = float4(1, 1, SkyDepth, 1);
        moments[id.xy] = float4(1, 1, 0, 1);
        return;
    }
    uint2 px = TracePixel(id.xy);
    Texture2D<float> witchMask = ResourceDescriptorHeap[124];
    bool isWitch = witchMask.Load(int3(px, 0)) > 0.5;
    float2 sampleMoments = float2(raw.x, raw.x * raw.x);
    float4 hist = raw, prevMoments = float4(sampleMoments, 0, 0);
    bool valid = false;
    if (taaParams.z > 0.5) {
        float2 uv = PreviousLatticeUv(px, size, valid);
        if (valid) {
            Texture2D<float4> previous = ResourceDescriptorHeap[srcLightSlot];
            Texture2D<float4> previousMoments = ResourceDescriptorHeap[momentsSlot];
            hist = previous.SampleLevel(linearClamp, uv, 0);
            valid = abs(hist.b - raw.b) <= max(2.2, raw.b * 0.08) && abs(hist.a - raw.a) < 0.28;
            if (valid) prevMoments = previousMoments.SampleLevel(linearClamp, uv, 0);
        }
    }
    float historyLen = valid ? min(prevMoments.w + 1.0, isWitch ? 8.0 : 16.0) : 1.0;
    float2 lo = raw.rg, hi = raw.rg, spatial = 0;
    float count = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            float4 tap = lightTile[center.y+y][center.x+x];
            if (abs(tap.b - raw.b) > max(2.2, raw.b * 0.08) || abs(tap.a - raw.a) >= 0.28) continue;
            lo = min(lo, tap.rg);
            hi = max(hi, tap.rg);
            spatial += float2(tap.x, tap.x*tap.x);
            count++;
        }
    }
    spatial /= max(1.0, count);
    float margin = (historyLen > 4.0 ? 0.09 : 0.035) * (isWitch ? 0.5 : 1.0);
    float alpha = max(isWitch ? 0.22 : 0.10, rcp(historyLen));
    float2 accumulated = valid ? lerp(clamp(hist.rg, lo-margin, hi+margin), raw.rg, alpha) : raw.rg;
    float2 m = lerp(prevMoments.xy, sampleMoments, max(0.20, rcp(historyLen)));
    float variance = max(0.0, m.y - m.x*m.x);
    float spatialVar = max(0.0, spatial.y - spatial.x*spatial.x);
    variance = lerp(variance, max(variance, spatialVar), saturate((4.0-historyLen)/3.0));
    history[id.xy] = float4(accumulated, raw.ba);
    moments[id.xy] = float4(m, variance, historyLen);
}

float Gaussian(int x, int y) {
    return (x == 0 ? 1.0 : 0.5) * (y == 0 ? 1.0 : 0.5);
}

[numthreads(8, 8, 1)]
void AtrousCS(uint3 id : SV_DispatchThreadID) {
    int2 size = (int2(screenSize) + 1) / 2;
    int2 p = int2(id.xy);
    if (any(p >= size)) return;
    Texture2D<float4> source = ResourceDescriptorHeap[srcLightSlot];
    Texture2D<float4> moments = ResourceDescriptorHeap[momentsSlot];
    RWTexture2D<float4> result = ResourceDescriptorHeap[dstLightSlot];
    float4 cur = source.Load(int3(p, 0));
    if (cur.b >= SkyDepth) { result[p] = cur; return; }
    float filteredVar = 0, varWeight = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            int2 q = clamp(p + int2(x,y), 0, size-1);
            float w = source.Load(int3(q,0)).b < SkyDepth ? Gaussian(x,y) : 0.0;
            filteredVar += moments.Load(int3(q,0)).z * w;
            varWeight += w;
        }
    }
    float sigma = sqrt(max(filteredVar / varWeight, 1e-4));
    float depthScale = rcp(max(1.5, cur.b * 0.08));
    float2 sum = 0;
    float total = 0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            int2 q = clamp(p + int2(x,y)*int(stepSize), 0, size-1);
            float4 tap = source.Load(int3(q,0));
            if (tap.b >= SkyDepth) continue;
            float w = Gaussian(x,y) * exp(-abs(tap.b-cur.b)*depthScale - abs(tap.a-cur.a)*8.0
                                          - abs(tap.x-cur.x)/(4.0*sigma+0.02));
            sum += w * tap.rg;
            total += w;
        }
    }
    result[p] = float4(sum/total, cur.ba);
}

[numthreads(8, 8, 1)]
void ContactShadowCS(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= uint2(screenSize))) return;
    Texture2D<float> depth = ResourceDescriptorHeap[19];
    Texture2D<float4> normals = ResourceDescriptorHeap[62];
    RWTexture2D<float> output = ResourceDescriptorHeap[157];
    float z = depth.Load(int3(id.xy, 0));
    float linearDepth = OpticalViewDepth(z);
    if (rtPhase3Params.y <= 0.5 || z <= 0 || linearDepth > 46 || max(sunDir.y, moonDir.y) < 0.02) {
        output[id.xy] = 1;
        return;
    }
    float3 n = normalize(normals.Load(int3(id.xy, 0)).rgb * 2.0 - 1.0);
    float3 light = sunIntensity >= moonIntensity * 0.44 ? sunDir : moonDir;
    float ndl = dot(n, light);
    if (ndl < -0.08) { output[id.xy] = 1; return; }
    float3 p = ReconstructWorld(id.xy, z);
    float bias = 0.025 + linearDepth*0.0025;
    float3 start = p + bias*(n + light);
    float reach = clamp(linearDepth*0.032, 0.22, 1.25);
    float thickness = clamp(linearDepth*0.026, 0.07, 0.45);
    float jitter = InterleavedNoise(id.xy + 5.588238*fmod(taaParams.w, 64.0));
    float occlusion = 0;
    [loop] for (int i = 0; i < 8; ++i) {
        float t = (float(i) + jitter) * 0.125;
        float4 clip = mul(float4(start + light*(t*reach), 1), viewProj);
        if (clip.w <= 0) break;
        float3 ndc = clip.xyz / clip.w;
        float2 uv = ndc.xy * float2(0.5,-0.5) + 0.5;
        if (any(uv <= 0) || any(uv >= 1)) break;
        float sampleZ = depth.Load(int3(RenderPixel(uv), 0));
        float deltaZ = clip.w - OpticalViewDepth(sampleZ);
        if (sampleZ > ndc.z && deltaZ > 0.015 && deltaZ < thickness) {
            float2 edge = min(uv, 1.0-uv);
            occlusion = max(occlusion, (1.0 - 0.45*t) * smoothstep(0, 0.025, min(edge.x,edge.y)));
        }
    }
    float vis = 1 - occlusion * (1-smoothstep(30,46,linearDepth)) * smoothstep(-0.08,0.25,ndl);
    output[id.xy] = lerp(0.28, 1.0, vis);
}
