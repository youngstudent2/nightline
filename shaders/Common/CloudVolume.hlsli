#ifndef WW_CLOUD_VOLUME
#define WW_CLOUD_VOLUME
#include "Common/Noise.hlsli"
#include "Common/Atmosphere.hlsli"

static const float CloudBase = 480.0;
static const float CloudTop = 1760.0;
float CloudEnvelope3D(float3 world) {
    const float h = (world.y - CloudBase) / (CloudTop - CloudBase);
    if (h <= 0.0 || h >= 1.0) return 0.0;
    const float2 drift = windParams.w * float2(1.0, 0.42);
    const float2 shear = float2(1.0, 0.35) * (h * 140.0);
    const float coverageField = SharedCloudMacro(world.xz + drift + shear);
    const float threshold = lerp(0.66, 0.54, cloudCoverage) + starVisibility * 0.06 - weatherParamsA.w * 0.12;
    if (coverageField <= threshold - 0.02) return 0.0;
    const float heightCap = saturate((coverageField - threshold + 0.02) * 4.4);
    const float maxHBound = min(1.0, lerp(0.30, 0.90, heightCap) * 1.14 + 0.06);
    if (h >= maxHBound) return 0.0;
    const float profile = smoothstep(0.0, 0.14, h) * (1.0 - smoothstep(maxHBound * 0.44, maxHBound, h));
    return smoothstep(threshold - 0.02, threshold + 0.17, coverageField) * profile;
}


float CloudDensity3D(float3 p) {
    float envelope = CloudEnvelope3D(p);
    if (envelope <= 0) return 0;
    Texture3D<float4> shape = ResourceDescriptorHeap[208];
    Texture3D<float4> detail = ResourceDescriptorHeap[210];
    float3 wind = float3(1,0,0.42)*windParams.w;
    float3 uv = (p + wind) / float3(1480,1160,1480);
    float4 lobes = shape.SampleLevel(linearWrap,uv,0);
    float puff = dot(lobes.gba,float3(0.62,0.26,0.12));
    float erosion = dot(detail.SampleLevel(linearWrap,uv*4.1,0).rgb,float3(0.60,0.28,0.12));
    float tower = saturate((lobes.r-0.44)*2.4);
    float threshold = 1.08 - 0.65*tower - 0.63*puff + 0.46*(0.55-erosion);
    return saturate((envelope-threshold)*2.1) * lerp(0.55,1.0,puff);
}

float2 CloudInterval(float3 ray, float limit) {
    if (abs(ray.y)<1e-6)
        return cameraPos.y >= CloudBase && cameraPos.y <= CloudTop ? float2(0,limit) : float2(limit,0);
    float2 t = (float2(CloudBase,CloudTop)-cameraPos.y)/ray.y;
    return float2(max(0,min(t.x,t.y)),min(limit,max(t.x,t.y)));
}
#endif
