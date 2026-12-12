#ifndef WW_CLUSTER_LIGHTS
#define WW_CLUSTER_LIGHTS
#include "Common/SharedCB.hlsli"

struct SceneLight {
    float3 position;  float radius;
    float3 color;     float intensity;
    float3 direction; float sizeParam;
    float4 params;    // x=nightWeight, y=flickerAmp, z=phase, w=kind (0=Point,1=Spot,2=RectArea,3=Tube)
};

float SceneLightTimeWeight(float nightWeight) {
    float dusk = saturate(lighthouseBeamDirAndNightGlow.w * 1.15 + starVisibility * 0.85);
    return lerp(1, dusk, nightWeight);
}

float CyberGGX(float ndh, float a) {
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(1e-5, 3.14159265 * d * d);
}

void EvalCyberLight(SceneLight light, float3 p, float3 n, float3 v, float roughness, float fresnel, bool water,
                    out float3 outDiff, out float3 outSpec) {
    outDiff = 0.0;
    outSpec = 0.0;
    const float tw = SceneLightTimeWeight(light.params.x);
    if (tw <= 0.005) return;

    const int kind = (int)round(light.params.w);
    const float3 roughDelta = light.position - p;
    const float maxReach = max(1.0, light.radius) + (kind >= 2 ? max(length(light.direction), light.sizeParam) : 0.0);
    if (dot(roughDelta, roughDelta) >= maxReach * maxReach) return;

    const float flicker = 1.0 + sin(time * 5.2 + light.params.z) * light.params.y;
    const float baseGain = light.intensity * tw * flicker;
    const float3 R = reflect(-v, n);
    const float aBase = max(0.04, roughness * roughness);

    float3 diffPos = light.position;
    float3 specPos = light.position;
    float shapeMask = 1.0;
    float areaRadius = 0.25;

    if (kind == 1) {
        // Spot light cone
        const float3 spotDir = normalize(light.direction);
        const float3 toP = normalize(p - light.position + float3(0, 1e-5, 0));
        const float cosTheta = dot(toP, spotDir);
        const float cosOuter = clamp(light.sizeParam, -0.5, 0.96);
        const float cosInner = lerp(cosOuter, 1.0, 0.42);
        shapeMask = smoothstep(cosOuter, cosInner, cosTheta);
        if (shapeMask <= 0.001) return;
    } else if (kind == 2) {
        // RectArea billboard / signage emitter with Karis representative-point specular
        const float3 areaN = normalize(light.direction);
        const float frontDist = dot(p - light.position, areaN);
        shapeMask = smoothstep(-0.25, 0.35, frontDist);
        if (shapeMask <= 0.001) return;
        areaRadius = max(1.5, light.sizeParam);

        const float3 proj = p - light.position;
        const float3 inPlane = proj - areaN * dot(proj, areaN);
        const float inLen = length(inPlane);
        diffPos = light.position + (inLen > 1e-4 ? inPlane * min(inLen, areaRadius) / inLen : 0.0);

        const float denom = dot(R, areaN);
        float3 hitOffset = 0.0;
        if (denom < -1e-4) {
            const float tPlane = dot(light.position - p, areaN) / denom;
            if (tPlane > 0.0) {
                hitOffset = (p + R * tPlane) - light.position;
            }
        } else {
            const float tProj = max(0.0, dot(light.position - p, R));
            hitOffset = (p + R * tProj) - light.position;
        }
        const float hLen = length(hitOffset);
        specPos = light.position + (hLen > 1e-4 ? hitOffset * min(hLen, areaRadius) / hLen : 0.0);
    } else if (kind == 3) {
        // Linear Tube light along segment [A, B] = position +- direction
        const float3 A = light.position - light.direction;
        const float3 B = light.position + light.direction;
        const float3 AB = B - A;
        const float abLen2 = max(1e-4, dot(AB, AB));
        const float tDiff = saturate(dot(p - A, AB) / abLen2);
        diffPos = A + AB * tDiff;

        const float3 L0 = A - p;
        const float rDotLd = dot(R, AB);
        const float tNum = rDotLd * dot(R, L0) - dot(L0, AB);
        const float tDen = abLen2 - rDotLd * rDotLd;
        const float tSpec = saturate(tNum / max(1e-4, tDen));
        specPos = A + AB * tSpec;
        areaRadius = max(0.45, light.sizeParam);
    }

    const float3 delta = diffPos - p;
    const float d2 = dot(delta, delta);
    const float rSafe = max(1.0, light.radius);
    const float q = d2 / (rSafe * rSafe);
    if (q >= 1.0) return;
    const float fade = saturate(1.0 - q * q);
    const float atten = fade * fade / (d2 + 1.8) * shapeMask;
    const float3 l = delta * rsqrt(max(1e-4, d2));
    const float wrap = saturate((dot(n, l) + 0.35) / 1.35);

    const float3 deltaS = specPos - p;
    const float dSpec = max(0.5, length(deltaS));
    const float3 lSpec = deltaS / dSpec;
    const float3 h = normalize(lSpec + v + float3(0, 1e-5, 0));
    const float nh = saturate(dot(n, h));

    float specTerm = 0.0;
    if (water) {
        const float aWater = saturate(0.065 + (kind >= 2 ? min(0.18, areaRadius / (2.5 * dSpec)) : 0.0));
        specTerm = min(6.0, CyberGGX(nh, aWater) * 0.08) * (0.14 + 0.78 * fresnel);
    } else {
        const float aPrime = saturate(aBase + areaRadius / (2.5 * dSpec));
        const float energyNorm = (aBase / aPrime);
        specTerm = min(8.0, CyberGGX(nh, aPrime) * energyNorm * 0.22);
    }

    const float3 radiance = light.color * (baseGain * atten);
    outDiff = radiance * (water ? wrap * 0.12 : wrap);
    outSpec = radiance * specTerm;
}

void EvaluateClusteredLightsSplit(float3 p, float3 n, float3 v, float roughness,
                                  out float3 outDiff, out float3 outSpec) {
    outDiff = 0.0;
    outSpec = 0.0;
    float z = dot(p - cameraPos, cameraForward);
    if (rtPhase3Params.z < 1 || z < clusterParams.x || z > clusterParams.y) return;
    float4 clip = mul(float4(p, 1), viewProjNoJitter);
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    uint2 xy = min(uint2(saturate(uv) * float2(16, 9)), uint2(15, 8));
    uint slice = uint(clamp(log(z) * clusterParams.z + clusterParams.w, 0, 23));
    StructuredBuffer<uint2> grid = ResourceDescriptorHeap[189];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[191];
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    uint2 list = grid[xy.x + 16 * (xy.y + 9 * slice)];
    const uint maxLights = 24u;
    const uint stride = max(1u, (list.y + maxLights - 1u) / maxLights);
    const float weight = float(stride);
    [loop] for (uint i = 0; i < list.y; i += stride) {
        SceneLight light = lights[indices[list.x + i]];
        float3 dCol, sCol;
        EvalCyberLight(light, p, n, v, roughness, 0.0, false, dCol, sCol);
        outDiff += dCol * weight;
        outSpec += sCol * weight;
    }
}

float3 EvaluateClusteredLightsWorld(float3 p, float3 n, float3 v, float roughness) {
    float3 d, s;
    EvaluateClusteredLightsSplit(p, n, v, roughness, d, s);
    return d + s;
}

float3 EvaluateClusteredLightsWater(float3 p, float3 n, float3 v, float fresnel) {
    float z = dot(p - cameraPos, cameraForward);
    if (rtPhase3Params.z < 1 || z < clusterParams.x || z > clusterParams.y) return 0;
    float4 clip = mul(float4(p, 1), viewProjNoJitter);
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    uint2 xy = min(uint2(saturate(uv) * float2(16, 9)), uint2(15, 8));
    uint slice = uint(clamp(log(z) * clusterParams.z + clusterParams.w, 0, 23));
    StructuredBuffer<uint2> grid = ResourceDescriptorHeap[189];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[191];
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    uint2 list = grid[xy.x + 16 * (xy.y + 9 * slice)];
    float3 result = 0;
    [loop] for (uint i = 0; i < list.y; ++i) {
        SceneLight light = lights[indices[list.x + i]];
        float3 dCol, sCol;
        EvalCyberLight(light, p, n, v, 0.24, fresnel, true, dCol, sCol);
        result += dCol + min(sCol, 1.8);
    }
    return result;
}

float3 EvaluateWitchNeonRim(float3 p, float3 n, float3 v) {
    float z = dot(p - cameraPos, cameraForward);
    if (rtPhase3Params.z < 1 || z < clusterParams.x || z > clusterParams.y) return 0;
    float4 clip = mul(float4(p, 1), viewProjNoJitter);
    float2 uv = clip.xy / clip.w * float2(0.5, -0.5) + 0.5;
    uint2 xy = min(uint2(saturate(uv) * float2(16, 9)), uint2(15, 8));
    uint slice = uint(clamp(log(z) * clusterParams.z + clusterParams.w, 0, 23));
    StructuredBuffer<uint2> grid = ResourceDescriptorHeap[189];
    StructuredBuffer<uint> indices = ResourceDescriptorHeap[191];
    StructuredBuffer<SceneLight> lights = ResourceDescriptorHeap[188];
    uint2 list = grid[xy.x + 16 * (xy.y + 9 * slice)];
    const float fresnelRim = pow(1.0 - saturate(dot(n, v)), 3.2);
    float3 rim = 0.0;
    [loop] for (uint i = 0; i < list.y; ++i) {
        SceneLight light = lights[indices[list.x + i]];
        const float tw = SceneLightTimeWeight(light.params.x);
        const float3 delta = light.position - p;
        const float d2 = dot(delta, delta);
        const float r = max(1.0, light.radius);
        const float q = d2 / (r * r);
        if (q >= 1.0) continue;
        const float fade = saturate(1.0 - q * q);
        const float3 l = delta * rsqrt(max(1e-4, d2));
        const float sideTerm = smoothstep(-0.35, 0.65, dot(n, l));
        rim += light.color * (light.intensity * tw * fade * fade / (d2 + 8.0) * sideTerm);
    }
    return clamp(rim * fresnelRim * 0.55, 0.0, 0.55);
}
#endif
