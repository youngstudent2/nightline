#include "Common/SharedCB.hlsli"
#include "Common/Noise.hlsli"
#include "Common/Atmosphere.hlsli"

#include "Common/Rainbow.hlsli"
#include "Common/HarborAir.hlsli"

[earlydepthstencil]
float4 SkyPS(float4 position : SV_Position) : SV_Target0 {
    const float2 ndc = position.xy * invScreenSize * float2(2.0, -2.0) + float2(-1.0, 1.0);
    const float4 world = mul(float4(ndc, 0.01, 1.0), invViewProj);
    const float3 ray = normalize(world.xyz / world.w - cameraPos);
    const float3 air = Atmosphere(ray);
    float3 color = air + NightSky(ray) + CelestialDiscs(ray);

    float band=exp(-pow(abs(ray.y+.02)*4.2,1.6));
    color=lerp(color,HarborSkyglow(ray),starVisibility*band*.90);
    color += RainbowRadiance(ray);
    if (atmosPhase4Params.y > 0.5) {
        float4 fog = SampleFroxelFogSky(position.xy*invScreenSize);
        return float4(color*fog.a+fog.rgb,1);
    }
    return float4(ForestSkyVeil(color,ray),1);
}
