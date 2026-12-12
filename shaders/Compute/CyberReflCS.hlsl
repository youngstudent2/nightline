#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"
#include "Common/Materials.hlsli"
#include "Common/DdgiSample.hlsli"
#include "Common/RtCityHit.hlsli"

cbuffer CityReflPass : register(b1) {
    uint witchMaterialSlot, witchIndexSlot, historyPrevSlot, historyWriteSlot, historyCurSlot;
}

struct WitchVertex {
    float3 position, normal;
    float2 uv;
    float4 color, material;
};

float3 GlossyDirection(float3 incident, float3 n, float roughness, uint2 tile) {
    const float phase = fmod(taaParams.w, 64.0);
    const float u = InterleavedNoise(tile + 5.588238 * phase);
    const float phi = 6.2831853 * InterleavedNoise(tile.yx + float2(17.3, 31.7) + 7.123456 * phase);
    float s, c;
    sincos(phi, s, c);
    const float3 t = HemisphereTangent(n);
    const float slope = clamp(roughness, 0.015, 0.65) * sqrt(u / max(1e-4, 1.0 - u));
    const float3 microN = normalize(n + slope * (c * t + s * cross(n, t)));
    float3 dir = reflect(incident, microN);
    const float intoSurf = dot(dir, n);
    if (intoSurf < 0.03) dir = normalize(dir + n * (0.04 - intoSurf));
    return dir;
}

float3 TraceCityGlossy(float3 p, float3 n, float3 reflDir, float roughness, out float hitDist) {
    hitDist = 1400.0;
    const float3 skyFallback = ReflectedSkyWithClouds(p, reflDir);
    const float3 groundFallback = lerp(skyFallback, float3(0.018, 0.038, 0.072), saturate(-reflDir.y * 2.4));
    const float3 fallback = lerp(skyFallback, groundFallback, step(reflDir.y, -0.02));

    RaytracingAccelerationStructure gSceneTLAS = ResourceDescriptorHeap[SceneTlasSlot];
    RayDesc ray;
    ray.Origin = p + n * 0.14;
    ray.Direction = reflDir;
    ray.TMin = 0.10;
    ray.TMax = 1600.0;
    WW_RAY_QUERY(RAY_FLAG_FORCE_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES) query;
    query.TraceRayInline(gSceneTLAS, RAY_FLAG_FORCE_OPAQUE, RtMaskAll, ray);
    query.Proceed();
    if (query.CommittedStatus() != COMMITTED_TRIANGLE_HIT) return fallback;

    const float travel = query.CommittedRayT();
    const float3 hit = ray.Origin + ray.Direction * travel;
    hitDist = travel;

    StructuredBuffer<RtLightInstanceMeta> metadata = ResourceDescriptorHeap[SceneInstanceMetaSlot];
    const RtLightInstanceMeta instance = metadata[query.CommittedInstanceID()];
    const uint kind = uint(instance.params.z);

    float3 lit = fallback;
    if (kind < RtWitchKind) {
        float3 hitN;
        float hitR;
        lit = ShadeCityRtHit(kind, query.CommittedPrimitiveIndex(), query.CommittedTriangleBarycentrics(),
                             hit, ray.Direction, (float3x4)query.CommittedWorldToObject3x4(),
                             instance.baseColor, travel, false, false, hitN, hitR);
    } else if (kind == RtWitchKind) {
        StructuredBuffer<WitchVertex> witch = ResourceDescriptorHeap[witchMaterialSlot];
        const uint first = query.CommittedPrimitiveIndex() * 3u;
        const float2 bary = query.CommittedTriangleBarycentrics();
        const float3 w = float3(1.0 - bary.x - bary.y, bary.x, bary.y);
        StructuredBuffer<uint> indices = ResourceDescriptorHeap[witchIndexSlot];
        const WitchVertex a = witch[indices[first]], b = witch[indices[first + 1u]], c = witch[indices[first + 2u]];
        const float3 wn = normalize(a.normal * w.x + b.normal * w.y + c.normal * w.z + 0.0001);
        const float3 wc = a.color.rgb * w.x + b.color.rgb * w.y + c.color.rgb * w.z;
        const float wEmit = dot(float3(a.material.y, b.material.y, c.material.y), w);
        lit = wc * (ambientSkyColor * 0.45 + 0.25) +
              float3(1.0, 0.65, 0.22) * (wEmit + (1.0 - smoothstep(0.10, 0.34, distance(hit, witchLanternPos))) * witchLanternIntensity * 0.45);
    }

    const float haze = 1.0 - exp(-travel * fogDensity * 0.45);
    return lerp(lit, fallback, haze * 0.65);
}

[numthreads(8, 8, 1)]
void TraceCS(uint3 id : SV_DispatchThreadID) {
    const uint2 size = (uint2(screenSize) + 1u) / 2u;
    if (any(id.xy >= size)) return;

    RWTexture2D<float4> result = ResourceDescriptorHeap[288];
    RWTexture2D<float4> meta   = ResourceDescriptorHeap[290];

    const uint2 px = TracePixel(id.xy);
    Texture2D<float>  depth         = ResourceDescriptorHeap[19];
    Texture2D<float4> normals       = ResourceDescriptorHeap[62];
    Texture2D<float>  witchMask     = ResourceDescriptorHeap[124];
    Texture2D<float2> cityRoughness = ResourceDescriptorHeap[285];

    const float z = depth.Load(int3(px, 0));
    const float wm = witchMask.Load(int3(px, 0));
    const float2 rr = cityRoughness.Load(int3(px, 0));
    if (z <= 0.0 || wm > 0.5 || rr.y < 0.05 || rr.x > 0.62) {
        result[id.xy] = float4(0.0, 0.0, 0.0, -1.0);
        meta[id.xy] = 0.0;
        return;
    }

    const float3 p = ReconstructWorld(px, z);
    const float3 n = normalize(normals.Load(int3(px, 0)).rgb * 2.0 - 1.0);
    const float3 v = normalize(cameraPos - p);
    const float roughness = clamp(rr.x, 0.02, 0.62);
    const float reflWeight = rr.y;

    float hitDist;
    const float3 reflDir = GlossyDirection(-v, n, roughness, id.xy);
    const float3 reflection = TraceCityGlossy(p, n, reflDir, roughness, hitDist);
    result[id.xy] = float4(min(reflection, 12.0), reflWeight);
    meta[id.xy]   = float4(hitDist, OpticalViewDepth(z), n.y, roughness);
}

bool OnScreen(float2 uv) { return all(uv >= 0.0) && all(uv < 1.0); }

bool MatchingCitySurface(float4 prevM, float4 curM, float prevDepth) {
    return prevM.y > 0.0 &&
           abs(prevM.y - prevDepth) < max(0.8, prevDepth * 0.06) &&
           abs(prevM.z - curM.z) < 0.25 &&
           abs(prevM.w - curM.w) < 0.12;
}

[numthreads(8, 8, 1)]
void TemporalCS(uint3 id : SV_DispatchThreadID) {
    const int2 tile = int2(id.xy);
    const int2 size = (int2(screenSize) + 1) / 2;
    if (any(tile >= size)) return;

    Texture2D<float4> rawTex   = ResourceDescriptorHeap[287];
    Texture2D<float4> metaTex  = ResourceDescriptorHeap[289];
    Texture2D<float4> prevMeta = ResourceDescriptorHeap[297];
    Texture2D<float4> prevTex  = ResourceDescriptorHeap[historyPrevSlot];
    RWTexture2D<float4> output = ResourceDescriptorHeap[historyWriteSlot];

    const float4 raw = rawTex.Load(int3(tile, 0));
    if (raw.a < 0.0 || taaParams.z <= 0.5) {
        output[tile] = raw;
        return;
    }

    const uint2 px = TracePixel(id.xy);
    Texture2D<float>  depth    = ResourceDescriptorHeap[19];
    Texture2D<float2> velocity = ResourceDescriptorHeap[60];
    Texture2D<float4> normals  = ResourceDescriptorHeap[62];

    const float3 p = ReconstructWorld(px, depth.Load(int3(px, 0)));
    const float4 surfacePrev = mul(float4(p, 1.0), prevViewProjNoJitter);
    const float2 currUv = (float2(px) + 0.5) * invScreenSize - taaParams.xy * float2(0.5, -0.5);
    const float2 vel = velocity.Load(int3(px, 0));
    const float2 surfaceUv = (vel.x > -50.0) ? (currUv + vel)
                                             : (surfacePrev.xy / max(1e-6, surfacePrev.w) * float2(0.5, -0.5) + 0.5);
    if (!OnScreen(surfaceUv) || surfacePrev.w <= 0.0) {
        output[tile] = raw;
        return;
    }

    const float4 meta = metaTex.Load(int3(tile, 0));
    const int2 surfaceTile = RenderPixel(surfaceUv + jitterParams.zw * invScreenSize) / 2;
    const float4 surfaceHist = prevTex.Load(int3(surfaceTile, 0));
    if (surfaceHist.a < 0.0 || !MatchingCitySurface(prevMeta.Load(int3(surfaceTile, 0)), meta, surfacePrev.w)) {
        output[tile] = raw;
        return;
    }

    const float3 n = normalize(normals.Load(int3(px, 0)).rgb * 2.0 - 1.0);
    const float3 R = reflect(normalize(p - cameraPos), n);
    const float3 virtualPos = p + R * min(meta.x, 500.0);
    const float4 hitPrev = mul(float4(virtualPos, 1.0), prevViewProjNoJitter);
    const float4 hitNow  = mul(float4(virtualPos, 1.0), viewProjNoJitter);

    float4 hist = surfaceHist;
    float confidence = 0.0;
    if (min(hitPrev.w, hitNow.w) > 1e-5) {
        const float2 prevHitUv = hitPrev.xy / hitPrev.w * float2(0.5, -0.5) + 0.5;
        const float2 currHitUv = hitNow.xy  / hitNow.w  * float2(0.5, -0.5) + 0.5;
        const float2 uv = currUv + prevHitUv - currHitUv;
        if (OnScreen(prevHitUv) && OnScreen(uv)) {
            const int2 q = RenderPixel(uv + jitterParams.zw * invScreenSize) / 2;
            const float4 m = prevMeta.Load(int3(q, 0));
            if (MatchingCitySurface(m, meta, surfacePrev.w)) {
                const float4 tap = prevTex.Load(int3(q, 0));
                if (tap.a >= 0.0) {
                    hist = tap;
                    confidence = abs(m.x - meta.x) <= max(3.0, 0.15 * meta.x) ? 1.0 : 0.0;
                }
            }
        }
    }

    float3 m1 = 0.0, m2 = 0.0;
    float count = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            const int2 q = clamp(tile + int2(x, y), 0, size - 1);
            const float4 tap = rawTex.Load(int3(q, 0));
            if (tap.a < 0.0 || !MatchingCitySurface(metaTex.Load(int3(q, 0)), meta, meta.y)) continue;
            m1 += tap.rgb;
            m2 += tap.rgb * tap.rgb;
            count += 1.0;
        }
    }
    const float3 mean = m1 / max(1.0, count);
    const float3 sigma = sqrt(max(0.0, m2 / max(1.0, count) - mean * mean));
    const float alpha = lerp(0.28, 0.14, confidence);
    output[tile] = float4(lerp(clamp(hist.rgb, mean - 1.5 * sigma, mean + 1.5 * sigma), raw.rgb, alpha),
                          raw.a);
}

[numthreads(8, 8, 1)]
void FilterCS(uint3 id : SV_DispatchThreadID) {
    const int2 tile = int2(id.xy);
    const int2 size = (int2(screenSize) + 1) / 2;
    if (any(tile >= size)) return;

    Texture2D<float4> history  = ResourceDescriptorHeap[historyCurSlot];
    Texture2D<float4> metaTex  = ResourceDescriptorHeap[289];
    RWTexture2D<float4> output = ResourceDescriptorHeap[296];
    RWTexture2D<float4> nextM  = ResourceDescriptorHeap[298];

    const float4 meta = metaTex.Load(int3(tile, 0));
    const float4 cur  = history.Load(int3(tile, 0));
    nextM[tile] = meta;
    if (cur.a < 0.0) {
        output[tile] = cur;
        return;
    }

    const float spatialScale = lerp(3.4, 0.65, saturate(meta.w / 0.45));
    float4 sum = 0.0;
    float total = 0.0;
    [unroll] for (int y = -1; y <= 1; ++y) {
        [unroll] for (int x = -1; x <= 1; ++x) {
            const int2 q = clamp(tile + int2(x, y), 0, size - 1);
            const float4 tap = history.Load(int3(q, 0));
            const float4 m   = metaTex.Load(int3(q, 0));
            if (tap.a < 0.0 || !MatchingCitySurface(m, meta, meta.y)) continue;
            const float w = exp(-spatialScale * float(x * x + y * y)
                                - abs(m.y - meta.y) / max(0.3, meta.y * 0.03)
                                - 10.0 * abs(m.z - meta.z)
                                - abs(m.x - meta.x) / max(2.0, meta.x * 0.12));
            sum += tap * w;
            total += w;
        }
    }
    output[tile] = (total > 1e-5) ? (sum / total) : cur;
}
