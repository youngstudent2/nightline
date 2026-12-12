#ifndef WW_WATER_REFRACTION
#define WW_WATER_REFRACTION
#include "Common/CloudResolve.hlsli"

struct UnderwaterSample {
    float thickness;
    float3 color;
    bool valid;
    float4 cloudLayer;
};

UnderwaterSample SampleUnderwater(float4 pixel, float3 n, float dist, float fallbackDepth, SamplerState linearSampler) {
    Texture2D<float> depth = ResourceDescriptorHeap[231];
    Texture2D<float4> scene = ResourceDescriptorHeap[230];
    const float2 screenUv = pixel.xy * invScreenSize;
    const float waterZ = OpticalViewDepth(pixel.z);
    const float raw = depth.Load(int3(pixel.xy,0));
    UnderwaterSample bed = (UnderwaterSample)0;
    bed.valid = raw > 0;
    bed.thickness = fallbackDepth;
    bed.cloudLayer = float4(0,0,0,1);
    if (cameraPos.y > CloudBase && atmosPhase4Params.w > .5) {
        // Both the surface and its bed lie below the low cloud deck. Reuse the exact
        // pre-water layer for a camera looking down through clouds.
        bool odd = (uint(taaParams.w)&1) != 0;
        bed.cloudLayer = ResolveCloudLayer(pixel.xy,raw,odd ? 74u : 72u,odd ? 197u : 195u);
    }
    if (!bed.valid) return bed;

    bed.thickness = max(0, OpticalViewDepth(raw)-waterZ);
    float2 offset = n.xz * lerp(.008,.032,saturate(bed.thickness/5)) * (1-smoothstep(40,220,dist));
    float2 refractUv = clamp(screenUv+offset,invScreenSize,1-invScreenSize);
    float2 texUv = RenderTextureUv(refractUv,1);
    // Bilinear color can include a foreground post even if the interpolated depth is behind the water.
    float4 taps = depth.GatherRed(linearSampler,texUv);
    float nearest = max(max(taps.x,taps.y),max(taps.z,taps.w));
    float testZ = OpticalViewDepth(depth.SampleLevel(linearSampler,texUv,0));
    if (testZ <= waterZ+.03 || OpticalViewDepth(nearest) <= waterZ+.03 || any(taps <= 0)) {
        bed.color = scene.Load(int3(pixel.xy,0)).rgb;
    } else {
        bed.thickness = testZ-waterZ;
        bed.color = scene.SampleLevel(linearSampler,texUv,0).rgb;
    }
    bed.color = max(0,(bed.color-bed.cloudLayer.rgb)/max(.001,bed.cloudLayer.a));
    return bed;
}
#endif
