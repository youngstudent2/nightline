#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"
#include "Common/ClusterLights.hlsli"

struct DiReservoir {
    uint  lightIdx;
    float weightSum;
    float targetPdf;
    float M;
};

cbuffer RestirPass : register(b1) {
    uint resPrevSlot, resWriteSlot, histPrevSlot, histWriteSlot, resCurSlot;
}

float3 ComputeLightSampleTarget(SceneLight light, float3 p, float2 rand2) {
    const int kind = (int)round(light.params.w);
    if (kind == 2) {
        const float3 ln = normalize(light.direction);
        const float3 t = HemisphereTangent(ln);
        const float3 b = cross(ln, t);
        const float r = max(1.0, light.sizeParam) * 0.65;
        return light.position + (t * (rand2.x - 0.5) + b * (rand2.y - 0.5)) * r;
    }
    if (kind == 3) {
        return light.position + light.direction * ((rand2.x - 0.5) * 1.8);
    }
    return light.position;
}

float EvalRestirDiffuse(SceneLight light, float3 p, float3 n, out float3 outDiff) {
    outDiff = 0.0;
    const float tw = SceneLightTimeWeight(light.params.x);
    if (tw <= 0.005) return 0.0;

    const float flicker = 1.0 + sin(time * 5.2 + light.params.z) * light.params.y;
    const float baseGain = light.intensity * tw * flicker;
    const int kind = (int)round(light.params.w);

    float3 diffPos = light.position;
    float shapeMask = 1.0;

    if (kind == 1) {
        const float3 spotDir = normalize(light.direction);
        const float3 toP = normalize(p - light.position + float3(0, 1e-5, 0));
        const float cosOuter = clamp(light.sizeParam, -0.5, 0.96);
        shapeMask = smoothstep(cosOuter, lerp(cosOuter, 1.0, 0.42), dot(toP, spotDir));
        if (shapeMask <= 0.001) return 0.0;
    } else if (kind == 2) {
        const float3 areaN = normalize(light.direction);
        shapeMask = smoothstep(-0.25, 0.35, dot(p - light.position, areaN));
        if (shapeMask <= 0.001) return 0.0;
        const float areaR = max(1.5, light.sizeParam);
        const float3 proj = p - light.position;
        const float3 inPlane = proj - areaN * dot(proj, areaN);
        const float inLen = length(inPlane);
        diffPos = light.position + (inLen > 1e-4 ? inPlane * min(inLen, areaR) / inLen : 0.0);
    } else if (kind == 3) {
        const float3 A = light.position - light.direction;
        const float3 AB = 2.0 * light.direction;
        const float abLen2 = max(1e-4, dot(AB, AB));
        diffPos = A + AB * saturate(dot(p - A, AB) / abLen2);
    }

    const float3 delta = diffPos - p;
    const float d2 = dot(delta, delta);
    const float rSafe = max(1.0, light.radius);
    const float q = d2 / (rSafe * rSafe);
    if (q >= 1.0) return 0.0;
    const float fade = saturate(1.0 - q * q);
    const float atten = fade * fade / (d2 + 1.8) * shapeMask;
    const float3 l = delta * rsqrt(max(1e-4, d2));
    const float wrap = saturate((dot(n, l) + 0.35) / 1.35);
    outDiff = light.color * (baseGain * atten * wrap);
    return dot(outDiff, float3(0.2126, 0.7152, 0.0722));
}

void UpdateReservoir(inout DiReservoir r, uint lightIdx, float weight, float pHat, float randVal) {
    r.weightSum += weight;
    r.M += 1.0;
    if (randVal * max(1e-8, r.weightSum) < weight) {
        r.lightIdx = lightIdx;
        r.targetPdf = pHat;
    }
}

[numthreads(8, 8, 1)]
void InitialAndTemporalCS(uint3 id : SV_DispatchThreadID) {
    const uint2 halfSize = (uint2(screenSize) + 1u) / 2u;
    if (any(id.xy >= halfSize)) return;

    const uint flatIdx = id.y * halfSize.x + id.x;
    RWStructuredBuffer<DiReservoir> resOut = ResourceDescriptorHeap[resWriteSlot];
    RWTexture2D<float4> rawOut             = ResourceDescriptorHeap[300];

    DiReservoir emptyRes = {0u, 0.0, 0.0, 0.0};
    const uint2 px = TracePixel(id.xy);
    Texture2D<float> depth      = ResourceDescriptorHeap[19];
    Texture2D<float4> normals   = ResourceDescriptorHeap[62];
    Texture2D<float> witchMask  = ResourceDescriptorHeap[124];

    const float z = depth.Load(int3(px, 0));
    const float wm = witchMask.Load(int3(px, 0));
    if (z <= 0.0 || wm > 0.5 || rtPhase3Params.z < 1.0) {
        resOut[flatIdx] = emptyRes;
        rawOut[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    const float3 p = ReconstructWorld(px, z);
    const float3 n = normalize(normals.Load(int3(px, 0)).rgb * 2.0 - 1.0);
    const float viewZ = dot(p - cameraPos, cameraForward);
    if (viewZ < clusterParams.x || viewZ > clusterParams.y) {
        resOut[flatIdx] = emptyRes;
        rawOut[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    const float4 clip = mul(float4(p, 1.0), viewProjNoJitter);
    const float2 clUv = clip.xy / max(1e-5, clip.w) * float2(0.5, -0.5) + 0.5;
    const uint2 clXY = min(uint2(saturate(clUv) * float2(16.0, 9.0)), uint2(15u, 8u));
    const uint slice = uint(clamp(log(viewZ) * clusterParams.z + clusterParams.w, 0.0, 23.0));

    StructuredBuffer<uint2> grid   = ResourceDescriptorHeap[189];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[191];
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    const uint2 list = grid[clXY.x + 16u * (clXY.y + 9u * slice)];
    if (list.y == 0u) {
        resOut[flatIdx] = emptyRes;
        rawOut[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    const float phase = fmod(taaParams.w, 64.0);
    float rngState = InterleavedNoise(float2(id.xy) + 5.588238 * phase);

    DiReservoir r = emptyRes;
    const uint candCount = min(list.y, 16u);
    const float invSourcePdf = float(list.y);
    const uint startStride = uint(rngState * float(list.y)) % list.y;

    for (uint i = 0u; i < candCount; ++i) {
        const uint k = (candCount == list.y) ? i : ((startStride + i * 7u) % list.y);
        const uint lIdx = indices[list.x + k];
        float3 dummyDiff;
        const float pHat = EvalRestirDiffuse(lights[lIdx], p, n, dummyDiff);
        const float rnd = frac(rngState + float(i + 1u) * 0.61803399);
        UpdateReservoir(r, lIdx, pHat * invSourcePdf, pHat, rnd);
    }

    // Temporal reservoir reuse
    if (taaParams.z > 0.5) {
        Texture2D<float2> velocity = ResourceDescriptorHeap[60];
        const float2 vel = velocity.Load(int3(px, 0));
        const float2 currUv = (float2(px) + 0.5) * invScreenSize - taaParams.xy * float2(0.5, -0.5);
        const float4 prevClip = mul(float4(p, 1.0), prevViewProjNoJitter);
        const float2 prevUv = (vel.x > -50.0) ? (currUv + vel)
                                              : (prevClip.xy / max(1e-5, prevClip.w) * float2(0.5, -0.5) + 0.5);
        if (all(prevUv >= 0.0) && all(prevUv < 1.0) && prevClip.w > 0.0) {
            const int2 prevHalf = clamp(int2(prevUv * float2(halfSize)), int2(0, 0), int2(halfSize) - 1);
            const uint2 prevPx = TracePixel(uint2(prevHalf));
            const float prevZRaw = depth.Load(int3(prevPx, 0));
            const float3 prevN = normalize(normals.Load(int3(prevPx, 0)).rgb * 2.0 - 1.0);
            const float prevZLin = OpticalViewDepth(prevZRaw);
            const float curZLin  = OpticalViewDepth(z);
            if (prevZRaw > 0.0 && abs(prevZLin - curZLin) < max(1.8, curZLin * 0.08) && dot(prevN, n) > 0.85) {
                StructuredBuffer<DiReservoir> resPrev = ResourceDescriptorHeap[resPrevSlot];
                DiReservoir prevR = resPrev[uint(prevHalf.y) * halfSize.x + uint(prevHalf.x)];
                if (prevR.M > 0.0 && prevR.lightIdx < uint(rtPhase3Params.z)) {
                    const float clampM = min(prevR.M, 8.0);
                    float3 prevDiff;
                    const float newPdf = EvalRestirDiffuse(lights[prevR.lightIdx], p, n, prevDiff);
                    const float prevW = (prevR.targetPdf > 1e-5) ? min(prevR.weightSum / (prevR.M * prevR.targetPdf), 10.0) : 0.0;
                    const float temporalWeight = newPdf * prevW * clampM;
                    const float rndT = InterleavedNoise(float2(id.xy) + float2(13.7, 29.1) + 7.123 * phase);
                    const float targetM = r.M + clampM;
                    UpdateReservoir(r, prevR.lightIdx, temporalWeight, newPdf, rndT);
                    r.M = targetM;
                }
            }
        }
    }

    if (r.targetPdf <= 1e-5 || r.M <= 0.0) {
        resOut[flatIdx] = emptyRes;
        rawOut[id.xy] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // Trace 1 hardware DXR visibility ray toward selected emitter (jittered on area/tube emitters for soft shadows)
    const SceneLight chosen = lights[r.lightIdx];
    const float2 rndArea = float2(
        InterleavedNoise(float2(id.xy) + float2(3.1, 9.7) + 4.19 * phase),
        InterleavedNoise(float2(id.xy) + float2(11.3, 5.2) + 8.31 * phase)
    );
    const float3 targetPos = ComputeLightSampleTarget(chosen, p, rndArea);
    const float3 toLight = targetPos - p;
    const float dist = length(toLight);
    float vis = 1.0;
    if (dist > 0.65) {
        vis = RayVisibility(p + n * 0.18, toLight / dist, dist - 0.55, RtMaskAll, 0.08);
    }

    if (vis < 0.5) {
        r.weightSum = 0.0;
        r.targetPdf = 0.0;
        resOut[flatIdx] = r;
        rawOut[id.xy] = float4(0.0, 0.0, 0.0, 0.0);
        return;
    }

    float3 winDiff;
    EvalRestirDiffuse(chosen, p, n, winDiff);
    const float W = min(r.weightSum / max(1e-5, r.M * r.targetPdf), 10.0);
    resOut[flatIdx] = r;
    rawOut[id.xy] = float4(min(winDiff * W, 16.0), 1.0);
}

[numthreads(8, 8, 1)]
void SpatialReuseAndFilterCS(uint3 id : SV_DispatchThreadID) {
    const int2 halfSize = (int2(screenSize) + 1) / 2;
    const int2 tile = int2(id.xy);
    if (any(tile >= halfSize)) return;

    Texture2D<float4> rawTex    = ResourceDescriptorHeap[299];
    Texture2D<float4> histPrev  = ResourceDescriptorHeap[histPrevSlot];
    RWTexture2D<float4> histOut = ResourceDescriptorHeap[histWriteSlot];
    RWTexture2D<float4> filtOut = ResourceDescriptorHeap[306];

    const float4 raw = rawTex.Load(int3(tile, 0));
    const uint2 px = TracePixel(id.xy);
    Texture2D<float>  depth     = ResourceDescriptorHeap[19];
    Texture2D<float4> normals   = ResourceDescriptorHeap[62];
    Texture2D<float>  witchMask = ResourceDescriptorHeap[124];

    const float z = depth.Load(int3(px, 0));
    if (z <= 0.0 || witchMask.Load(int3(px, 0)) > 0.5) {
        histOut[tile] = float4(0.0, 0.0, 0.0, 1.0);
        filtOut[tile] = float4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    const float curZ = OpticalViewDepth(z);
    const float3 n = normalize(normals.Load(int3(px, 0)).rgb * 2.0 - 1.0);

    // Bilateral spatial filter over 3x3 + wide 4-tap Poisson reuse to smooth 1-ray ReSTIR into rich area shadows
    static const int2 kOffsets[13] = {
        int2(0, 0),
        int2(-1, 0), int2(1, 0), int2(0, -1), int2(0, 1),
        int2(-1, -1), int2(1, -1), int2(-1, 1), int2(1, 1),
        int2(-3, -1), int2(3, 1), int2(-1, 3), int2(1, -3)
    };
    static const float kWeights[13] = {
        1.0,
        0.75, 0.75, 0.75, 0.75,
        0.55, 0.55, 0.55, 0.55,
        0.35, 0.35, 0.35, 0.35
    };

    float4 sum = 0.0;
    float wSum = 0.0;
    float3 m1 = 0.0, m2 = 0.0;
    float boxCount = 0.0;

    [unroll] for (int i = 0; i < 13; ++i) {
        const int2 q = clamp(tile + kOffsets[i], 0, halfSize - 1);
        const uint2 qpx = TracePixel(uint2(q));
        const float qz = depth.Load(int3(qpx, 0));
        if (qz <= 0.0) continue;
        const float qLin = OpticalViewDepth(qz);
        const float3 qn = normalize(normals.Load(int3(qpx, 0)).rgb * 2.0 - 1.0);
        const float nd = dot(n, qn);
        if (nd < 0.80 || abs(qLin - curZ) > max(1.8, curZ * 0.08)) continue;

        const float4 tap = rawTex.Load(int3(q, 0));
        const float w = kWeights[i] * pow(saturate(nd), 4.0) * exp(-abs(qLin - curZ) / max(1.2, curZ * 0.05));
        sum += tap * w;
        wSum += w;
        if (i < 9) {
            m1 += tap.rgb;
            m2 += tap.rgb * tap.rgb;
            boxCount += 1.0;
        }
    }

    float4 spatial = (wSum > 1e-5) ? (sum / wSum) : raw;
    if (boxCount > 0.0) {
        const float3 mean = m1 / boxCount;
        const float3 sigma = sqrt(max(0.0, m2 / boxCount - mean * mean));
        spatial.rgb = clamp(spatial.rgb, max(0.0, mean - 1.8 * sigma), mean + 1.8 * sigma);
    }

    float4 outColor = spatial;
    if (taaParams.z > 0.5) {
        Texture2D<float2> velocity = ResourceDescriptorHeap[60];
        const float3 p = ReconstructWorld(px, z);
        const float2 vel = velocity.Load(int3(px, 0));
        const float2 currUv = (float2(px) + 0.5) * invScreenSize - taaParams.xy * float2(0.5, -0.5);
        const float4 prevClip = mul(float4(p, 1.0), prevViewProjNoJitter);
        const float2 prevUv = (vel.x > -50.0) ? (currUv + vel)
                                              : (prevClip.xy / max(1e-5, prevClip.w) * float2(0.5, -0.5) + 0.5);
        if (all(prevUv >= 0.0) && all(prevUv < 1.0) && prevClip.w > 0.0) {
            const float4 hist = histPrev.SampleLevel(linearClamp, RenderTextureUv(prevUv, 2), 0.0);
            const float3 clampHist = clamp(hist.rgb, spatial.rgb * 0.45, max(spatial.rgb * 1.85, 0.25));
            outColor = float4(lerp(clampHist, spatial.rgb, 0.18), lerp(hist.a, spatial.a, 0.20));
        }
    }

    histOut[tile] = outColor;
    filtOut[tile] = outColor;
}
