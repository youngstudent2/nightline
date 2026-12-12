#define WW_RAY_LIGHTING_ONLY
#include "Compute/GodRaysCS.hlsl"

float ShadowVisibility(float3 p, float3 n, uint cls, float distToCam, float2 jitter) {
    const bool day = sunIntensity >= moonIntensity * 0.44;
    const float3 light = day ? sunDir : moonDir;
    if (light.y < -0.025 || distToCam >= 2100.0) return 1.0;
    const float reach = clamp((420.0 - p.y) / max(0.06, light.y), 140.0, 900.0);
    float vis;
    if (cls == 3u) {
        vis = RayVisibility(p + float3(0, 0.42, 0), light, reach, RtMaskAll, 0.25);
    } else {
        const float sunRadius = 0.0082 * (1.0 - smoothstep(85.0, 185.0, distToCam));
        const float3 tangent = HemisphereTangent(light);
        float s, c;
        sincos(jitter.y * 6.2831853, s, c);
        const float3 shadowDir = normalize(light + (tangent * c + cross(light, tangent) * s) * (sunRadius * sqrt(jitter.x)));
        const float bias = (cls == 2u) ? 0.14 : 0.16;
        const float tMin = (cls == 2u) ? 0.04 : 0.06;
        const uint mask = (cls == 2u) ? RtMaskProps : RtMaskAll;
        vis = RayVisibility(p + n * bias, shadowDir, reach, mask, tMin);
    }
    return lerp(vis, 1.0, smoothstep(1600.0, 2100.0, distToCam));
}

[numthreads(8, 8, 1)]
void TraceCS(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= (uint2(screenSize) + 1u) / 2u)) return;
    Texture2D<float> sceneDepth = ResourceDescriptorHeap[19];
    Texture2D<float4> sceneNormal = ResourceDescriptorHeap[62];
    RWTexture2D<float4> raw = ResourceDescriptorHeap[64];
    const uint2 px = TracePixel(id.xy);
    const float z = sceneDepth.Load(int3(px, 0));
    if (z <= 0.0) {
        raw[id.xy] = float4(1.0, 1.0, SkyDepth, 1.0);
        return;
    }
    const float3 p = ReconstructWorld(px, z);
    const float4 gn = sceneNormal.Load(int3(px, 0));
    const float3 n = normalize(gn.rgb * 2.0 - 1.0);
    if (p.y < -3.8 && cameraPos.y > 0.5) {
        raw[id.xy] = float4(1.0, 1.0, OpticalViewDepth(z), n.y);
        return;
    }
    const uint cls = uint(round(gn.a * 3.0));
    const float distToCam = length(p - cameraPos);
    const float phase = fmod(taaParams.w, 64.0);
    const float2 jitter = float2(InterleavedNoise(float2(id.xy) + 5.588238 * phase),
        InterleavedNoise(float2(id.xy) + float2(17.3, 31.7) + 7.123456 * phase));
    const float vis = ShadowVisibility(p, n, cls, distToCam, jitter);
    float ao = 1.0;
    if (cls == 1u && distToCam < 260.0) {
        const float fade = 1.0 - smoothstep(110.0, 260.0, distToCam);
        const float bias = 0.18;
        const float3 dir = HemisphereSample(n, HemisphereTangent(n), jitter.y * 6.2831853, lerp(0.32, 0.85, jitter.x));
        const float open = RayVisibility(p + n * bias, dir, 28.0, RtMaskProps, 0.08);
        ao = lerp(1.0, lerp(0.52, 1.0, open), fade);
    }
    raw[id.xy] = float4(vis, ao, OpticalViewDepth(z), n.y);
}
