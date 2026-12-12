#ifndef WW_RT_CITY_HIT
#define WW_RT_CITY_HIT
#include "Common/Atmosphere.hlsli"
#include "Common/WindowBays.hlsli"

// Shared hit evaluator for DXR reflections (water & city) and DDGI probes.
// Requires GodRaysCS.hlsl (RayVisibility, RtLightPrimitive), Noise.hlsli, Atmosphere.hlsli, and DdgiSample.hlsli.

struct RtPrimitiveUv {
    float2 uv0, uv1, uv2;
};

float3 EvalRtInteriorWindow(float3 worldPos, float3 n, float3 v, float3 baseTint, float nightGlow, uint meshIdx, float travel) {
    if (abs(n.y) > 0.92) return baseTint * 0.03;

    const float3 roomRight = normalize(cross(n, float3(0.0, 1.0, 0.0)));
    const float3 roomUp    = normalize(cross(roomRight, n));

    const WindowBay bay=Bays(worldPos,n,roomRight,baseTint);
    const float wx=bay.grid.x,wy=bay.grid.y;
    const float2 local = frac(float2(wx, wy));

    const float distFilter = smoothstep(55.0, 210.0, travel);
    const float edgeX = min(local.x, 1.0 - local.x);
    const float edgeY = min(local.y, 1.0 - local.y);
    if (edgeX < bay.border.x || edgeY < bay.border.y) {
        return lerp(float3(0.012, 0.016, 0.024), baseTint * 0.12, distFilter * 0.55);
    }

    const float2 glassUv=bay.uv;
    float3 p = float3(glassUv.x * 2.0 - 1.0, glassUv.y * 2.0 - 1.0, -1.0);
    float3 r = float3(dot(-v, roomRight), dot(-v, roomUp), dot(-v, -n));
    r.z = max(0.08, r.z * 1.35);

    const float tx = (r.x >  1e-4) ? ( 1.0 - p.x) / r.x : ((r.x < -1e-4) ? (-1.0 - p.x) / r.x : 1e6);
    const float ty = (r.y >  1e-4) ? ( 1.0 - p.y) / r.y : ((r.y < -1e-4) ? (-1.0 - p.y) / r.y : 1e6);
    const float tz = 2.0 / r.z;
    const float hitT = min(tz, min(tx, ty));
    const float3 hit = p + r * hitT;

    const float2 roomUv = saturate(float2(
        0.5 + hit.x / (3.0 + hit.z),
        0.5 - hit.y / (3.0 + hit.z)
    ));

    const float3 rnd=bay.suiteLight;
    const float litProb=lerp(.14,.39,nightGlow)*lerp(.51,1.43,bay.floorLight.x);
    const bool isLit=rnd.x<litProb;
    const bool warmTower=bay.warm;
    static const uint kWarmSlices[5] = {0, 1, 2, 6, 7};
    static const uint kCoolSlices[5] = {3, 4, 5, 8, 9};
    uint slice = 10u + (rnd.y > 0.5 ? 1u : 0u);
    if (isLit) {
        const uint idx = min(4u, (uint)floor(rnd.y * 5.0));
        slice = warmTower ? kWarmSlices[idx] : kCoolSlices[idx];
    }

    Texture2DArray<float4> interiorArr = ResourceDescriptorHeap[284];
    const float3 roomCol = interiorArr.SampleLevel(linearClamp, float3(roomUv, float(slice)), 0.0).rgb;
    const float gain=isLit ? BayGain(bay,nightGlow,travel):.19;
    const float3 nearCol=roomCol*gain+baseTint*.02;
    const float3 avgFacade = (warmTower ? float3(0.42, 0.32, 0.26) : float3(0.20, 0.36, 0.52)) * lerp(0.20, 0.62, nightGlow);
    return lerp(nearCol, avgFacade, distFilter * 0.82);
}

float3 ShadeCityRtHit(uint kind, uint primIdx, float2 bary, float3 hitPos, float3 rayDir,
                      float3x4 worldToObj, float4 instBaseColor, float travel,
                      bool useDdgiBounce, bool shadowSun, out float3 outNormal, out float outRoughness) {
    StructuredBuffer<uint> offsets = ResourceDescriptorHeap[RtPrimitiveOffsetsSlot];
    StructuredBuffer<RtLightPrimitive> primitives = ResourceDescriptorHeap[RtPrimitiveSlot];
    const uint globalPrim = offsets[kind] + primIdx;
    const RtLightPrimitive surface = primitives[globalPrim];

    outNormal = normalize(mul(surface.normal, (float3x3)worldToObj) + 0.0001);
    float3 albedo = surface.albedo * instBaseColor.rgb;
    outRoughness = surface.roughness;

    const float nightGlow = saturate(lighthouseBeamDirAndNightGlow.w * 1.15 + starVisibility * 0.85);
    const int tag = (int)round(surface.materialTag);
    float3 emissive = surface.emissiveColor * lerp(0.50, 1.65, nightGlow);

    if (tag == 7 || tag == 8 || tag == 28) {
        StructuredBuffer<RtPrimitiveUv> uvs = ResourceDescriptorHeap[286];
        const RtPrimitiveUv triUv = uvs[globalPrim];
        const float w0 = 1.0 - bary.x - bary.y;
        const float2 hitUv = triUv.uv0 * w0 + triUv.uv1 * bary.x + triUv.uv2 * bary.y;
        Texture2D<float4> billboardAtlas = ResourceDescriptorHeap[NonUniformResourceIndex(tag==28 ? 316u:61u)];
        const float mipBias = clamp(log2(max(1.0, travel * 0.025)), 0.0, 4.0);
        const float3 bbCol = billboardAtlas.SampleLevel(linearClamp, hitUv, mipBias).rgb;
        const float3 tinted = bbCol * lerp(float3(1.0, 1.0, 1.0), surface.albedo, 0.30);
        const float boost = (tag == 28 ? 1.85 : tag == 8 ? 3.2 : 2.8) * lerp(0.55, 1.35, nightGlow);
        albedo = tinted * 0.25;
        emissive = tinted * boost;
    } else if (tag == 9) {
        StructuredBuffer<RtPrimitiveUv> uvs = ResourceDescriptorHeap[286];
        const RtPrimitiveUv triUv = uvs[globalPrim];
        const float w0 = 1.0 - bary.x - bary.y;
        const float2 hitUv = triUv.uv0 * w0 + triUv.uv1 * bary.x + triUv.uv2 * bary.y;
        Texture2D<float4> sakuraTex = ResourceDescriptorHeap[311];
        const float4 leaf = sakuraTex.SampleLevel(linearClamp, hitUv, 0.0);
        const float petal = smoothstep(0.20, 0.75, leaf.a);
        albedo = leaf.rgb * petal;
        emissive = leaf.rgb * petal * (0.28 + 0.85 * nightGlow);
    } else if (tag >= 10 && tag <= 12) {
        StructuredBuffer<RtPrimitiveUv> uvs = ResourceDescriptorHeap[286];
        const RtPrimitiveUv triUv = uvs[globalPrim];
        const float w0 = 1.0 - bary.x - bary.y;
        const float2 hitUv = saturate(triUv.uv0 * w0 + triUv.uv1 * bary.x + triUv.uv2 * bary.y);
        Texture2D<float4> ledTex = ResourceDescriptorHeap[312u + uint(tag - 10)];
        const float3 vidCol = pow(max(0.0, ledTex.SampleLevel(linearClamp, hitUv, 0.0).rgb), 1.08) * 1.15;
        albedo = vidCol * 0.14;
        emissive = vidCol * lerp(1.35, 2.55, nightGlow);
        outRoughness = 0.08;
    } else if (tag==29) {
        emissive=albedo*lerp(.064,.186,nightGlow);
        albedo*=.08;
        outRoughness=.14;
    } else if (tag == 3) {
        emissive = EvalRtInteriorWindow(hitPos, outNormal, -rayDir, albedo, nightGlow, kind, travel);
        albedo *= 0.25;
        outRoughness = 0.06;
    }

    const float sunFacing = saturate(dot(outNormal, sunDir));
    float reflShadow = 1.0;
    if (shadowSun && sunIntensity > 0.05 && sunFacing > 0.005 && travel < 340.0) {
        reflShadow = RayVisibility(hitPos + outNormal * 0.25, sunDir, 380.0, RtMaskProps, 0.15);
        reflShadow = lerp(0.28, 1.0, reflShadow);
    }

    const float moonFacing = saturate(dot(outNormal, moonDir));
    const float3 shine = sunColor * sunIntensity * (0.08 + 0.82 * sunFacing) * (1.05 - outRoughness * 0.28) * reflShadow;
    const float3 moon = float3(0.20, 0.35, 0.72) * moonIntensity * (0.14 + 0.56 * moonFacing);
    float3 fill = ambientSkyColor * 0.40 + ambientGroundColor * 0.22;
    if (useDdgiBounce && rtPhase3Params.x > 0.5) {
        const float4 bounce = SampleClipmapDdgi(hitPos, outNormal, -rayDir);
        fill = lerp(fill, bounce.rgb * rtPhase3Params.w, bounce.a * 0.36);
    }

    return min(albedo * (fill + shine + moon) +
           emissive +
           WitchLanternLight(hitPos, outNormal) * albedo * 0.55 +
           LighthouseBeaconLight(hitPos, outNormal) * albedo * 0.65, 5.5);
}

#endif
